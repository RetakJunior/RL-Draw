// SPDX-License-Identifier: GPL-3.0-only
#include "Canvas.h"
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QQuickWindow>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTabletEvent>
#include <QTemporaryDir>
#include <QTest>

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

int smoke(QQuickWindow *window)
{
    QTemporaryDir dir;
    auto *canvas = window->findChild<Canvas *>("canvas");
    verify(canvas && canvas->presets().size() == 48);
    const auto click = [&](QString name) {
        auto *item = findItem(window->contentItem(), name);
        if (!item || !item->isVisible())
            return false;
        const QPoint at = item->mapToScene(item->boundingRect().center()).toPoint();
        QTest::mouseClick(window, Qt::LeftButton, {}, at);
        QTest::qWait(45);
        return true;
    };
    const auto screenshot = [&](QString name) {
        QTest::qWait(90);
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
    verify(click("customCreate"));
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
    verify(canvas->closeDocument());
    verify(canvas->create(384, 384));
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
    verify(!canvas->drawing() && canvas->canUndo());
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
    emit qGuiApp->applicationStateChanged(Qt::ApplicationInactive);
    const auto saved = projected();
    {
        Canvas reopened;
        for (const auto &entry : canvas->gallery()) {
            auto data = entry.toMap();
            if (data.value("title") == "Çizim 2")
                verify(reopened.open(data["id"].toString()));
        }
        verify(reopened.layerCount() == 2);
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
    window->resize(320, 640);
    for (const auto &panel : { "brush", "color", "layers", "settings", "menu", "about" }) {
        window->setProperty("panel", panel);
        verify(screenshot(panel));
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
    Canvas restored;
    verify(!restored.mixing());
    verify(!canvas->create(9000, 9000));
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).removeRecursively();
    QSettings().clear();
    return 0;
}
