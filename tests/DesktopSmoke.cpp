// SPDX-License-Identifier: GPL-3.0-only
#include "../src/desktop/ClipImport.h"
#include "../src/desktop/BrushImport.h"
#include <QAction>
#include <QDir>
#include <QDialog>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QStandardPaths>
#include "../src/mobile/Replay.h"
#include <KisDocument.h>
#include <kundo2stack.h>
#include <KisResourceModel.h>
#include <KisResourceTypes.h>
#include <kis_paintop_box.h>
#include <kis_annotation.h>
#include <QElapsedTimer>
#include <KisMainWindow.h>
#include <KisViewManager.h>
#include <KoToolManager.h>
#include <kis_canvas_resource_provider.h>
#include <kis_image.h>
#include <kis_node.h>
#include <kis_paint_device.h>
#include <kis_paintop_preset.h>
#include <QApplication>
#include <QFile>
#include <QDockWidget>
#include <QComboBox>
#include <QListWidget>
#include <kis_slider_spin_box.h>
#include <kis_paintop_settings.h>
#include <QMenuBar>
#include <QTest>
#include <QToolBar>
#include <QWindow>
#include <QTextStream>
#include <QTimer>

namespace {
bool exerciseHub(KisMainWindow *window)
{
    const QString folder = qEnvironmentVariable("RLDRAW_SMOKE_TEST");
    QTextStream log(stderr);
    log << window->windowTitle() << Qt::endl;
    auto *view = window->viewManager();
    auto *hub = window->findChild<QWidget *>("rl_hub");
    auto *sizes = window->findChild<QPushButton *>("rl_templates");
    auto *square = window->findChild<QPushButton *>("rl_size_4");
    auto *home = window->findChild<QAction *>("rl_show_hub");
    auto *resume = window->findChild<QPushButton *>("rl_hub_resume");
    if (!hub || !sizes || !square || !home || !resume || !hub->isVisible() || view->document())
        return false;
    if (qEnvironmentVariableIsSet("RL_TEST_MAXIMIZED")) {
        window->showMaximized();
        QTest::qWait(100);
    }
    if (!window->grab().save(folder + "/hub.png")) return false;
    sizes->click();
    if (!square->isVisible() || !window->grab().save(folder + "/templates.png")) return false;
    QTimer::singleShot(100, window, [] {
        auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dlg) return;
        for (auto *box : dlg->findChildren<QDialogButtonBox *>()) {
            auto *ok = box->button(QDialogButtonBox::Ok);
            if (ok && ok->isVisible()) {
                ok->click();
                return;
            }
        }
        dlg->reject();
    });
    square->click();
    QTest::qWait(500);
    if (!view->document() || hub->isVisible() || view->document()->image()->bounds().size() != QSize(2048,2048))
        return false;
    return true;
}

bool exercise(KisMainWindow *window)
{
    const QString folder = qEnvironmentVariable("RLDRAW_SMOKE_TEST");
    QTextStream log(stderr);
    auto *view = window->viewManager();
    auto *hub = window->findChild<QWidget *>("rl_hub");
    auto *home = window->findChild<QAction *>("rl_show_hub");
    auto *resume = window->findChild<QPushButton *>("rl_hub_resume");
    if (!hub || !home || !resume || !view->document() || !view->activeNode()) {
        log << "New document or active layer missing" << Qt::endl;
        return false;
    }
    auto *original = view->document();
    home->trigger();
    QTest::qWait(100);
    if (!hub->isVisible() || !resume->isEnabled()) return false;
    resume->click();
    QTest::qWait(150);
    if (hub->isVisible() || view->document() != original) return false;
    auto *canvas = view->canvas();
    auto *doc = view->document();
    qInfo() << window->windowTitle() << window->size() << QGuiApplication::desktopFileName();
    window->grab().save(folder + "/desktop.png");
    if (!doc || !canvas || !canvas->isVisible() || !window->menuBar()->isVisible())
        return false;

    QStringList docks;
    for (auto *dock : window->findChildren<QDockWidget *>()) {
        if (dock->isVisible()) {
            qInfo() << dock->objectName() << dock->geometry();
            docks << dock->objectName();
        }
    }
    for (auto id : {"ToolBox", "PresetDocker", "sharedtooldocker", "ColorSelectorNg", "OverviewDocker", "KisLayerBox"}) {
        if (!docks.contains(QString::fromLatin1(id))) {
            qWarning() << "Missing dock" << id;
            return false;
        }
    }
    log << "Workspace ready" << Qt::endl;
    auto *tools = view->toolManager();
    QStringList ids;
    for (auto *tool : tools->toolActionList())
        ids << tool->id();
    qInfo() << ids.size() << "tools" << ids;
    auto preset = view->canvasResourceProvider()->currentPreset();
    if (!preset || !preset->valid() || !preset->name().startsWith("RL ")) {
        qWarning() << "Invalid preset" << (preset ? preset->name() : QString());
        return false;
    }
    for (auto id : {"KritaShape/KisToolLine", "KritaShape/KisToolRectangle", "KritaShape/KisToolEllipse",
                    "KritaFill/KisToolFill", "KritaFill/KisToolGradient", "KritaSelected/KisToolColorSampler",
                    "KisToolSelectRectangular", "KisToolSelectOutline", "KisToolSelectContiguous",
                    "KritaTransform/KisToolMove", "KisToolTransform", "KisToolCrop", "KritaShape/KisToolBrush"}) {
        tools->switchToolRequested(QString::fromLatin1(id));
        QTest::qWait(40);
        if (!ids.contains(QString::fromLatin1(id)) || tools->activeToolId() != QLatin1String(id)) {
            qWarning() << "Failed to activate" << id << tools->activeToolId();
            return false;
        }
    }
    log << ids.size() << " tools, preset " << preset->name() << Qt::endl;
    if (!view->activeNode()) return false;
    auto device = view->activeNode()->paintDevice();
    if (!device || !device->exactBounds().isEmpty())
        return false;
    auto *handle = window->windowHandle();
    QApplication::setActiveWindow(window);
    canvas->setFocus();
    QTest::qWait(450);
    doc->image()->waitForDone();
    const auto center = canvas->mapTo(window, canvas->rect().center());
    QTest::mouseMove(handle, center - QPoint(80, 0), 50);
    QTest::qWait(150);
    QTest::mouseMove(handle, center - QPoint(60, 0), 20);
    QTest::mousePress(handle, Qt::LeftButton, {}, center - QPoint(60, 0), 20);
    for (int i = -55; i < 60; i += 5)
        QTest::mouseMove(handle, center + QPoint(i, i / 2), 10);
    QTest::mouseRelease(handle, Qt::LeftButton, {}, center + QPoint(60, 30), 20);
    QTest::qWait(350);
    doc->image()->waitForDone();
    qInfo() << "Painted" << device->exactBounds();
    log << "Stroke width " << device->exactBounds().width() << Qt::endl;
    if (device->exactBounds().width() < 10)
        return false;
    doc->setFileBatchMode(true);
    if (!doc->exportDocumentSync(folder + "/stroke.kra", "application/x-krita"))
        return false;
    log << "KRA saved" << Qt::endl;
    doc->image()->waitForDone();
    if (!doc->exportDocumentSync(folder + "/stroke.png", "image/png"))
        return false;
    log << "PNG saved" << Qt::endl;
    auto *saveGallery = window->findChild<QAction *>("rl_gallery_save");
    auto *showGallery = window->findChild<QAction *>("rl_gallery");
    if (!saveGallery || !showGallery || !window->findChild<QAction *>("rl_gallery_png"))
        return false;
    saveGallery->trigger();
    QDir projects(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/projects");
    const auto entries = projects.entryList({"*.kra"});
    if (entries.size()!=1) return false;
    const auto id = QFileInfo(entries.first()).completeBaseName();
    Replay player;
    if (!player.start(id)) return false;
    for (int i=0; i<150 && !player.finished(); ++i) QTest::qWait(20);
    if (!player.finished() || player.frame().isNull() ||
        QImage(projects.filePath(id+".png")).convertToFormat(QImage::Format_RGB32) !=
        player.frame().scaled(256,256,Qt::KeepAspectRatio,Qt::SmoothTransformation)) return false;
    player.stop();
    bool restored = false;
    QTimer::singleShot(220, window, [&] {
        auto *box = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!box) return;
        auto *move = box->findChild<QPushButton *>("rl_move");
        auto *trash = box->findChild<QPushButton *>("rl_trash");
        if (move && trash) {
            move->click();
            const bool hidden = projects.exists(id+".trash") && !projects.exists(id+".kra");
            trash->click();
            move->click();
            restored = hidden && projects.exists(id+".kra") && projects.exists(id+".rlt");
        }
        box->reject();
    });
    showGallery->trigger();
    if (!restored) return false;
    log << "Gallery, replay and restore passed" << Qt::endl;
    doc->setFileBatchMode(false);
    QApplication::setActiveWindow(window);
    canvas->setFocus();
    QTest::qWait(100);
    QTest::keyClick(handle, Qt::Key_Z, Qt::ControlModifier);
    QTest::qWait(600);
    doc->image()->waitForDone();
    qInfo() << "Undo" << device->exactBounds();
    if (!device->exactBounds().isEmpty()) return false;
    KisResourceModel presets(ResourceType::PaintOpPresets);
    auto *category=window->findChild<QComboBox *>("rl_brush_category");
    auto *list = window->findChild<QListWidget *>("rl_brush_list");
    auto *water = window->findChild<KisSliderSpinBox *>("rl_water");
    auto *paper = window->findChild<QComboBox *>("rl_paper");
    if (!paper || paper->count() != 4 || !paper->isEnabled())
        return false;
    paper->setCurrentIndex(3);
    if (!doc->image()->annotation("rldraw-paper"))
        return false;
    auto *mixing = window->findChild<QAction *>("rl_mixing");
    if (!category || category->count() != 9 || !list || !water || !mixing || !mixing->isCheckable())
        return false;
    for (int i = 0; i < category->count(); ++i) {
        category->setCurrentIndex(i);
        QTest::qWait(25);
        if (i == category->count() - 1) {
            if (list->isVisible())
                return false;
        } else if (list->count() < 1 || list->count() > 3)
            return false;
    }
    for (const auto &name : { QStringLiteral("RL Impasto"), QStringLiteral("RL Islak Yıkama") }) {
        auto found = presets.resourcesForName(name);
        log << name << " matches " << found.size() << Qt::endl;
        if (found.isEmpty())
            return false;
        category->setCurrentText(
            name.contains("Islak") ? QStringLiteral("Sulu Boya") : QStringLiteral("Yağlı Boya"));
        if (!list->count())
            return false;
        list->itemClicked(list->item(0));
        QTest::qWait(160);
        const auto active = view->canvasResourceProvider()->currentPreset();
        if (!active || active->name() != name)
            return false;
        if (name.contains("Islak")) {
            window->grab().save(folder + "/water.png");
            if (!water->isVisible()) {
                log << "Water control hidden" << Qt::endl;
                return false;
            }
            water->setValue(22);
            if (qAbs(active->settings()->getDouble("liquid") - .22) > .001)
                return false;
            active->settings()->setProperty("liquid", .94);
            if (water->value() != 94)
                return false;
        } else if (water->isVisible())
            return false;
        QApplication::setActiveWindow(window);
        canvas->setFocus();
        if (!mixing->isEnabled())
            return false;
        const bool previous = mixing->isChecked();
        QTest::keyClick(handle, Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier);
        if (mixing->isChecked() == previous)
            return false;
        mixing->trigger();
        if (mixing->isChecked() != previous)
            return false;
        const QPoint mid = canvas->mapTo(window, canvas->rect().center());
        const auto key = "rldraw-paint-" + view->activeNode()->uuid().toString(QUuid::WithoutBraces);
        QTest::mouseMove(handle, mid - QPoint(25,0), 50);
        QTest::qWait(120);
        QElapsedTimer time;
        time.start();
        QTest::mousePress(handle,Qt::LeftButton,{},mid-QPoint(20,0),20);
        for (int x=-16;x<20;x+=4) QTest::mouseMove(handle,mid+QPoint(x,0),10);
        QTest::mouseRelease(handle,Qt::LeftButton,{},mid+QPoint(20,0),20);
        QTest::qWait(80);
        doc->image()->waitForDone();
        const auto start = doc->image()->annotation(key);
        log << "Stroke " << time.elapsed() << " ms, width " << device->exactBounds().width()
            << ", state bytes " << (start ? start->annotation().size() : 0) << Qt::endl;
        if (!start || device->exactBounds().width()<20) return false;
        QTest::qWait(520);
        doc->image()->waitForDone();
        const auto after = doc->image()->annotation(key);
        if (!after || after->annotation()==start->annotation()) { log << "No drying update" << Qt::endl; return false; }
        if (name.contains("Islak")) {
            doc->setFileBatchMode(true);
            if (!doc->exportDocumentSync(folder+"/wet.kra","application/x-krita")) return false;
            doc->setFileBatchMode(false);
        }
        log << "Undo " << name << Qt::endl;
        doc->undoStack()->undo();
        QTest::qWait(400);
        doc->image()->waitForDone();
        if (!device->exactBounds().isEmpty() || doc->image()->annotation(key)) { log << "Remaining " << device->exactBounds().width() << Qt::endl; return false; }
    }
    if (!window->findChild<QAction *>("rl_import_brushes")) return false;
    QDir fixtures(folder + "/fixtures");
    if (fixtures.exists()) {
        QStringList paths;
        for (const auto &name : fixtures.entryList(QDir::Files))
            paths << fixtures.filePath(name);
        const auto result = BrushImport::importFiles(paths);
        log << result.imported << " imports " << result.errors.join(", ") << Qt::endl;
        if (result.imported != paths.size()) return false;
        if (BrushImport::importFiles({folder + "/invalid.sut", folder + "/drawing.clip"}).errors.size() != 2)
            return false;
    }
    const auto clip = qEnvironmentVariable("RLDRAW_TEST_CLIP");
    if (!clip.isEmpty()) {
        QString details;
        if (ClipImport::open(window, folder + "/drawing.png", details) || details.isEmpty()) return false;
        doc->setModified(false);
        const bool opened = ClipImport::open(window, clip, details);
        log << "CLIP " << opened << " " << details << Qt::endl;
        QTest::qWait(700); // Let the new MDI tab finish layout before closing the window.
        if (!opened || view->document() == doc) return false;
        auto imported = view->document()->image().toStrongRef();
        imported->waitForDone();
        log << imported->width() << "x" << imported->height() << ", top-level layers " << imported->root()->childCount() << Qt::endl;
        if (imported->projection()->exactBounds().isEmpty()) return false;
        if (!imported->root()->childCount() || !view->document()->path().isEmpty()) return false;
    }
    return true;
}
}

static void finishDesktopTest(KisMainWindow *window, bool ready)
{
    const bool reopen = qEnvironmentVariableIsSet("RL_VERIFY_WET_KRA");
    const auto verifyWet = [window] {
        auto *view = window->viewManager();
        if (!view->document() || !view->activeNode()) return false;
        auto dev = view->activeNode()->paintDevice();
        const auto key = "rldraw-paint-" + view->activeNode()->uuid().toString(QUuid::WithoutBraces);
        auto image = view->document()->image().toStrongRef();
        auto *paper = window->findChild<QComboBox *>("rl_paper");
        if (!paper || paper->currentIndex() != 3)
            return false;
        const auto initial = image->annotation(key);
        if (!initial || !dev || !dev->interstrokeData()) {
            qWarning() << "Missing wet layer" << key << bool(initial);
            return false;
        }
        const auto rect = dev->exactBounds().adjusted(-4,-4,4,4);
        const auto pixels = dev->convertToQImage(nullptr,rect);
        QTest::qWait(550);
        image->waitForDone();
        const auto later = image->annotation(key);
        return later && later->annotation() != initial->annotation()
            && pixels != dev->convertToQImage(nullptr,rect);
    };
    const bool passed = ready && (reopen ? (window->activeView() && verifyWet()) : exercise(window));
    if (auto *doc = window->viewManager()->document())
        doc->setModified(false);
    if (passed) {
        QFile marker(qEnvironmentVariable("RLDRAW_SMOKE_TEST") + (reopen ? "/resumed" : "/passed"));
        if (!marker.open(QIODevice::WriteOnly)) qWarning() << marker.errorString();
    }
    QTextStream(stderr) << (passed ? "Desktop passed" : "Desktop failed") << Qt::endl;
    qApp->setQuitOnLastWindowClosed(false);
    window->close();
    QTimer::singleShot(250, qApp, [passed] { QCoreApplication::exit(passed ? 0 : 1); });
}

void testDesktop(KisMainWindow *window)
{
    if (qEnvironmentVariableIsSet("RL_VERIFY_WET_KRA")) {
        finishDesktopTest(window, true);
        return;
    }
    const bool ready = exerciseHub(window);
    // Leave the nested dialog event loop before checking the synchronized layer activation.
    QTimer::singleShot(600, window, [window, ready] { finishDesktopTest(window, ready); });
}
