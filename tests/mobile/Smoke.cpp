// SPDX-License-Identifier: GPL-3.0-only
#include "Canvas.h"
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QQuickWindow>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTabletEvent>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>
#include <array>
#include <cmath>

#define verify(cond)                                                                                         \
    do {                                                                                                     \
        if (!(cond)) {                                                                                       \
            qCritical("Line %d: %s", __LINE__, #cond);                                                       \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)

static QQuickItem *findItem(QQuickItem *root, const QString &name)
{
    if (root->objectName() == name)
        return root;
    for (auto *child : root->childItems())
        if (auto *found = findItem(child, name))
            return found;
    return nullptr;
}

// Measures the real input-to-layer path. No throttling or event loop sleep,
// and no display time or GPU presentation in the measurement.
static bool benchmark(QQuickWindow *window, Canvas *canvas)
{
    if (!canvas->create(2048, 2048))
        return false;
    canvas->setPaper(int(RL::Paper::ColdPress));
    for (const auto tip : { 0, 12 }) {
        for (int width : { 9, 64, 114 }) {
            for (bool mix : { false, true }) {
                canvas->setMixing(mix);
                canvas->configure(tip, width, 1, QColor("#17171d"), false, .92);
                auto send = [&](QEvent::Type type, QPointF point) {
                    QMouseEvent e(type, point, point, window->mapToGlobal(point),
                        type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                        type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, {});
                    QCoreApplication::sendEvent(window, &e);
                    // Include deferred work in throughput measurements.
                    canvas->drainForTiming();
                };
                constexpr int count = 64;
                std::array<double, count> costs;
                QPointF pos(52, 370);
                send(QEvent::MouseButtonPress, pos);
                if (!canvas->drawing())
                    return false;
                for (int i = 0; i < count; ++i) {
                    pos = { 52. + 4 * (i + 1), 370. + 35 * std::sin((i + 1) * .087) };
                    QElapsedTimer timer;
                    timer.start();
                    send(QEvent::MouseMove, pos);
                    costs[i] = timer.nsecsElapsed() / 1.e6;
                }
                send(QEvent::MouseButtonRelease, pos);
                if (!canvas->canUndo() || canvas->drawing())
                    return false;
                std::sort(costs.begin(), costs.end());
                printf("%s %3d mixing=%d CPU median %.3f ms p95 %.3f ms\n", tip ? "water" : "oil  ", width,
                    int(mix), costs[count / 2], costs[count * 95 / 100]);
                canvas->undo();
            }
        }
    }
    canvas->setMixing(true);
    return canvas->closeDocument();
}

int smoke(QQuickWindow *window)
{
    QTemporaryDir dir;
    auto *canvas = window->findChild<Canvas *>("canvas");
    verify(canvas && canvas->presets().size() == 48);
    const auto waitFor = [](auto condition) {
        for (int i = 0; i < 200 && !condition(); ++i)
            QTest::qWait(15);
        return condition();
    };
    const auto click = [&](QString name) {
        auto *item = findItem(window->contentItem(), name);
        if (!item || !item->isVisible())
            return false;
        const QPoint at = item->mapToScene(item->boundingRect().center()).toPoint();
        QTest::mouseClick(window, Qt::LeftButton, {}, at);
        QTest::qWait(190);
        return true;
    };
    const auto screenshot = [&](QString name) {
        QTest::qWait(190);
        return window->grabWindow().save(name + ".png");
    };
    const auto projected = [&] {
        const QSignalBlocker blocker(canvas);
        const QString path = dir.filePath("export.png");
        canvas->exportPng(QUrl::fromLocalFile(path));
        return QImage(path).convertToFormat(QImage::Format_ARGB32);
    };
    window->resize(390, 844);
    verify(screenshot("home"));
    verify(click("homeNew"));
    verify(window->property("panel") == "new");
    verify(screenshot("new"));
    verify(canvas->paper() == int(RL::Paper::ColdPress) && canvas->papers().size() == 4);
    verify(click("paperPicker") && screenshot("surfaces"));
    verify(click("paper2") && canvas->paper() == int(RL::Paper::Rough));
    verify(click("customCreate"));
    verify(canvas->paper() == int(RL::Paper::Rough));
    verify(canvas->sheet() == QSize(2000, 2000));
    verify(window->property("page") == "draw" && canvas->isVisible());
    verify(screenshot("editor"));
    const qreal height = canvas->height();
    verify(click("hide") && canvas->height() > height);
    verify(click("show") && canvas->height() == height);
    verify(canvas->mixing() && click("mix") && !canvas->mixing());
    verify(!QSettings().value("mixing").toBool());
    QTest::keyClick(window, Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier);
    QTest::qWait(40);
    verify(canvas->mixing());
    verify(click("drawingMenu") && click("paperPicker") && click("paper0"));
    verify(canvas->paper() == int(RL::Paper::HotPress));
    window->setProperty("panel", "");
    canvas->undo();
    verify(canvas->paper() == int(RL::Paper::Rough));
    canvas->redo();
    verify(canvas->paper() == int(RL::Paper::HotPress));
    verify(canvas->closeDocument());
    // A 0.3.0 project ends at the last layer without a surface ID.
    const QString key = canvas->gallery().first().toMap().value("id").toString();
    QFile legacy(
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/projects/" + key + ".rld");
    verify(legacy.open(QIODevice::ReadWrite));
    const auto length = legacy.size();
    verify(legacy.seek(length - 1) && legacy.write(QByteArray(1, char(99))) == 1);
    legacy.close();
    {
        const QSignalBlocker silent(canvas);
        verify(!canvas->open(key));
    }
    verify(legacy.resize(length - 1));
    verify(canvas->open(key) && canvas->paper() == int(RL::Paper::ColdPress));
    verify(canvas->closeDocument());
    verify(canvas->create(384, 384));
    verify(canvas->paper() == int(RL::Paper::Rough));
    auto *device = QTest::createTouchDevice();
    const QPoint a(140, 310), b(229, 365), c(178, 321);
    QTest::qWait(50);
    const auto fitted = window->grabWindow();
    QTest::touchEvent(window, device).press(0, a);
    QTest::touchEvent(window, device).move(0, c);
    verify(canvas->drawing());
    QTest::touchEvent(window, device).stationary(0).press(1, b);
    QTest::touchEvent(window, device).move(0, { 100, 270 }).move(1, { 255, 416 });
    QTest::touchEvent(window, device).release(0, { 100, 270 }).stationary(1);
    QTest::touchEvent(window, device).release(1, { 255, 416 });
    verify(!canvas->drawing() && !canvas->canUndo());
    QImage white(canvas->sheet(), QImage::Format_ARGB32);
    white.fill(Qt::white);
    verify(projected() == white);
    QTest::qWait(40);
    verify(window->grabWindow() != fitted);
    canvas->fit();
    canvas->configure(0, 34, 1, Qt::blue, false, 0);
    using Cap = QInputDevice::Capability;
    QPointingDevice stylus("Test stylus", 902, QInputDevice::DeviceType::Stylus,
        QPointingDevice::PointerType::Pen, Cap::Position | Cap::Pressure | Cap::XTilt | Cap::YTilt, 1, 1);
    const auto tablet = [&](QEvent::Type type, qreal pressure, float tilt) {
        QTabletEvent event(type, &stylus, a, window->mapToGlobal(a), pressure, tilt, 0, 0, 0, 0, {},
            Qt::LeftButton, type == QEvent::TabletRelease ? Qt::NoButton : Qt::LeftButton);
        QCoreApplication::sendEvent(window, &event);
    };
    tablet(QEvent::TabletPress, .12, 0);
    verify(canvas->drawing());
    QTest::touchEvent(window, device).press(0, b);
    QTest::touchEvent(window, device).release(0, b);
    verify(canvas->drawing());
    tablet(QEvent::TabletRelease, 0, 0);
    const auto light = projected();
    verify(light != white && light.pixel(225, 216) == qRgb(255, 255, 255));
    canvas->undo();
    tablet(QEvent::TabletPress, 1, 0);
    tablet(QEvent::TabletRelease, 0, 0);
    const auto heavy = projected();
    verify(heavy != light);
    canvas->undo();
    tablet(QEvent::TabletPress, 1, 50);
    tablet(QEvent::TabletRelease, 0, 50);
    verify(projected() != heavy);
    canvas->undo();
    verify(projected() == white);
    QTest::touchEvent(window, device).press(0, a);
    QTest::touchEvent(window, device).move(0, b);
    QTest::touchEvent(window, device).release(0, b);
    verify(waitFor([&] { return !canvas->drawing(); }) && canvas->canUndo());
    auto draw = projected();
    verify(draw != white);
    canvas->undo();
    verify(projected() == white && canvas->canRedo());
    canvas->redo();
    verify(projected() == draw);
    canvas->addLayer();
    verify(canvas->layerCount() == 2 && canvas->selected() == 1);
    canvas->configure(12, 55, 1, Qt::yellow, false, .92);
    QTest::mousePress(window, Qt::LeftButton, {}, a);
    QTest::mouseMove(window, { 220, 288 });
    QTest::mouseRelease(window, Qt::LeftButton, {}, b);
    verify(projected() != draw);
    canvas->toggleLayer(1);
    verify(projected() == draw);
    canvas->toggleLayer(1);
    canvas->undo();
    QTest::qWait(200);
    verify(!canvas->visibleLayer(1) && projected() == draw);
    canvas->redo();
    verify(canvas->visibleLayer(1));
    canvas->setPaper(int(RL::Paper::Linen));
    verify(canvas->paper() == int(RL::Paper::Linen));
    emit qGuiApp->applicationStateChanged(Qt::ApplicationInactive);
    const auto saved = projected();
    {
        Canvas reopened;
        for (const auto &entry : canvas->gallery()) {
            auto data = entry.toMap();
            if (data.value("title") == "Çizim 2")
                verify(reopened.open(data["id"].toString()));
        }
        verify(reopened.layerCount() == 2 && reopened.paper() == int(RL::Paper::Linen));
        const auto path = dir.filePath("background.png");
        reopened.exportPng(QUrl::fromLocalFile(path));
        verify(QImage(path).convertToFormat(saved.format()) == saved);
    }
    emit qGuiApp->applicationStateChanged(Qt::ApplicationActive);
    window->releaseResources();
    window->update();
    verify(canvas->closeDocument());
    verify(canvas->gallery().size() == 2);
    bool loaded = false;
    for (const auto &entry : canvas->gallery()) {
        const auto values = entry.toMap();
        if (values.value("title") == "Çizim 2")
            loaded = canvas->open(values.value("id").toString());
    }
    verify(loaded && canvas->layerCount() == 2 && projected() == saved);
    window->resize(844, 390);
    verify(screenshot("landscape"));
    verify(canvas->width() > 400 && canvas->height() > 200);
    verify(click("drawingMenu") && click("paperPicker") && screenshot("landscape-surfaces"));
    window->setProperty("panel", "");
    window->resize(320, 640);
    for (const auto &panel : { "brush", "color", "layers", "settings", "menu", "about" }) {
        window->setProperty("panel", panel);
        verify(screenshot(panel));
        if (window->property("panel") == "settings") {
            verify(click("fpsToggle") && canvas->showFps());
            verify(click("fpsToggle") && !canvas->showFps());
        }
    }
    window->setProperty("panel", "");
    verify(canvas->closeDocument());
    window->setProperty("page", "gallery");
    verify(screenshot("gallery"));
    verify(canvas->create(0, 0, QUrl::fromLocalFile(dir.filePath("export.png"))));
    verify(canvas->sheet() == QSize(384, 384));
    verify(canvas->closeDocument());
    window->setProperty("page", "draw");
    window->resize(390, 844);
    QTest::qWait(100);
    canvas->setPaper(int(RL::Paper::ColdPress));
    verify(canvas->create(384, 384));
    const auto stroke = [&](int preset, QColor color, QPoint from, QPoint to) {
        canvas->configure(preset, 54, 1, color, false, .92);
        QTest::mousePress(window, Qt::LeftButton, {}, from);
        QTest::mouseMove(window, to);
        QTest::mouseRelease(window, Qt::LeftButton, {}, to);
    };
    // Left crosses on a wet film, right crosses with mixing disabled.
    for (int i = 0; i < 2; ++i) {
        const int y = 288 + i * 156;
        for (int j = 0; j < 2; ++j) {
            const int x = 101 + 188 * j;
            canvas->setMixing(j == 0);
            stroke(i * 12, Qt::blue, { x - 59, y - 57 }, { x + 59, y + 57 });
            stroke(i * 12, Qt::yellow, { x - 59, y + 57 }, { x + 59, y - 57 });
        }
    }
    verify(screenshot("crossings"));
    auto result = projected();
    verify(result.save("pigments.png"));
    for (int y : { 108, 262 }) {
        const QRgb mixed = result.pixel(99, y), overlay = result.pixel(285, y);
        verify(qGreen(mixed) > std::max(qRed(mixed), qBlue(mixed)) + 20);
        verify(std::abs(qGreen(overlay) - qRed(overlay)) < 10);
    }
    verify(canvas->closeDocument());
    // Reproduce a long 9 px dark stroke with mixing off. Every column must
    // still have dark paint even after the brush has travelled many diameters.
    verify(canvas->create(640, 640));
    canvas->setMixing(false);
    const auto wave = [&](int tip, int width, QColor ink, int base) {
        canvas->configure(tip, width, 1, ink, false, .92);
        for (int j = 0; j <= 52; ++j) {
            const auto pos = QPoint(39 + 6 * j, base + qRound(24 * std::sin(j * .22)));
            if (!j)
                QTest::mousePress(window, Qt::LeftButton, {}, pos);
            else
                QTest::mouseMove(window, pos, 1);
            if (j == 52)
                QTest::mouseRelease(window, Qt::LeftButton, {}, pos);
        }
    };
    wave(0, 9, QColor("#17171d"), 228);
    wave(1, 54, QColor("#b84835"), 310);
    wave(2, 45, QColor("#125c82"), 391);
    wave(12, 65, QColor("#244dc7"), 474);
    const auto waves = projected();
    verify(waves.save("strokes.png"));
    for (int x = 70; x < 570; ++x) {
        int minimum = 255;
        for (int y = 15; y < 163; ++y)
            minimum = std::min(minimum, qGray(waves.pixel(x, y)));
        verify(minimum < 95);
    }
    // Let the asynchronous writer complete, reopen from the on-disk snapshot.
    bool written = false;
    auto connection = QObject::connect(canvas, &Canvas::galleryChanged, [&] { written = true; });
    for (int i = 0; i < 60 && !written; ++i)
        QTest::qWait(50);
    QObject::disconnect(connection);
    verify(written);
    const auto savedKey = canvas->gallery().first().toMap().value("id").toString();
    {
        Canvas copy;
        verify(copy.open(savedKey));
        const auto png = dir.filePath("autosave.png");
        copy.exportPng(QUrl::fromLocalFile(png));
        verify(QImage(png).convertToFormat(waves.format()) == waves);
    }
    canvas->configure(0, 60, 1, Qt::black, true, 0);
    QTest::mouseClick(window, Qt::LeftButton, {}, { 39, 228 });
    verify(projected() != waves);
    canvas->undo();
    verify(projected() == waves);
    verify(canvas->closeDocument());
    const auto folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/projects/";
    const auto basename = folder + savedKey;
    const int projects = canvas->gallery().size();
    verify(!canvas->moveProject("../x", true) && !canvas->eraseProject(savedKey));
    verify(canvas->gallery().first().toMap().value("replay").toBool());
    window->setProperty("page", "gallery");
    verify(screenshot("gallery05"));
    verify(click("watch0") && window->property("page") == "replay");
    auto *player = window->findChild<Replay *>("player");
    verify(player && waitFor([&] { return player->finished(); }));
    verify(player->frame() == waves.convertToFormat(QImage::Format_RGB32));
    verify(screenshot("replay"));
    verify(click("exitPlayer"));
    verify(click("projectMenu0") && screenshot("project"));
    verify(click("moveProject") && canvas->gallery().size() == projects - 1);
    verify(canvas->projects(true).first().toMap().value("id") == savedKey);
    verify(click("showTrash") && click("projectMenu0"));
    verify(click("moveProject") && canvas->projects(true).isEmpty());
    verify(click("showTrash") && canvas->gallery().size() == projects);
    const auto output = dir.filePath("gallery.png");
    canvas->exportImage(savedKey, QUrl::fromLocalFile(output));
    verify(waitFor([&] { return QFile::exists(output); }));
    verify(QImage(output).convertToFormat(waves.format()) == waves);
    verify(click("openProject0"));
    verify(waitFor([&] { return !canvas->busy(); }));
    verify(window->property("page") == "draw" && canvas->projectId() == savedKey);
    verify(projected() == waves);
    canvas->saveNow();
    canvas->leave(true);
    verify(waitFor([&] { return !canvas->busy(); }));
    verify(window->property("page") == "replay" && click("exitPlayer"));
    verify(canvas->moveProject(savedKey, true));
    verify(click("showTrash") && click("projectMenu0") && click("permanent"));
    verify(window->property("panel") == "erase" && QFile::exists(basename + ".trash"));
    verify(click("confirmErase") && canvas->projects(true).isEmpty());
    for (const auto *suffix : { ".rld", ".png", ".rlt", ".trash" })
        verify(!QFile::exists(basename + suffix));

    // Independent, known-duration recording. Cancelled gestures must leave no trace.
    const auto replayKey = QUuid::createUuid().toString(QUuid::WithoutBraces);
    Recording recording;
    QImage frame(48, 48, QImage::Format_RGB32);
    recording.open(folder + replayKey + ".rlt", frame.size());
    frame.fill(Qt::black);
    recording.append(frame.rect(), frame);
    recording.cancel();
    frame.fill(Qt::white);
    recording.append(frame.rect(), frame);
    QTest::qWait(1200);
    frame.fill(Qt::red);
    recording.append(frame.rect(), frame);
    recording.commit();
    verify(recording.flush());
    recording.close();
    Replay test;
    verify(test.start(replayKey) && test.frame().pixel(0, 0) == qRgb(255, 255, 255));
    QTest::qWait(75);
    test.toggle();
    double paused = test.progress();
    verify(!test.playing() && paused > .17 && paused < .60);
    QTest::qWait(200);
    verify(test.progress() == paused);
    test.toggle();
    QTest::qWait(210);
    verify(test.finished() && test.frame() == frame);
    test.stop();
    verify(!test.start("../invalid"));
    window->setProperty("deleted", false);
    window->setProperty("page", "draw");
    QTest::qWait(200);

    // A fast swipe fills many tiles in a single input event. A sliced
    // stroke and the same path drained immediately must be pixel-identical.
    verify(canvas->create(1536, 1536));
    canvas->setMixing(false);
    canvas->configure(0, 114, 1, QColor("#17385b"), false, 0);
    const auto swipe = [&](bool synchronous) {
        const auto send = [&](QEvent::Type type, QPointF point) {
            QMouseEvent e(type, point, point, window->mapToGlobal(point),
                type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, {});
            QCoreApplication::sendEvent(window, &e);
            if (synchronous)
                canvas->drainForTiming();
        };
        send(QEvent::MouseButtonPress, { 45, 282 });
        QElapsedTimer timer;
        timer.start();
        send(QEvent::MouseMove, { 345, 448 });
        send(QEvent::MouseButtonRelease, { 345, 448 });
        return timer.nsecsElapsed() / 1.e6;
    };
    const double sliced = swipe(false);
    verify(canvas->hasPendingDabs());
    verify(waitFor([&] { return !canvas->drawing(); }));
    const auto swiped = projected();
    canvas->undo();
    const auto blank = projected();
    verify(blank != swiped);
    canvas->redo();
    verify(projected() == swiped);
    canvas->undo();
    verify(projected() == blank);
    const double synchronous = swipe(true);
    verify(projected() == swiped);
    if (qEnvironmentVariableIsSet("RL_MOBILE_BENCH"))
        printf("Fast swipe event handler %.3f ms (sliced), %.3f ms (synchronous, including raster)\n", sliced,
            synchronous);
    verify(canvas->closeDocument());
    if (qEnvironmentVariableIsSet("RL_MOBILE_BENCH"))
        verify(benchmark(window, canvas));
    canvas->setMixing(false);
    Canvas restored;
    verify(!restored.mixing());
    verify(!canvas->create(9000, 9000));
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).removeRecursively();
    QSettings().clear();
    return 0;
}
