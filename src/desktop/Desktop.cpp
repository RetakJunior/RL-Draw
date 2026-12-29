// SPDX-License-Identifier: GPL-3.0-only
#include "BrushImport.h"
#include <KisMainWindow.h>
#include <KisPart.h>
#include <KisViewManager.h>
#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QMenu>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QToolBar>
#include <xcb/xcb.h>

#ifdef RLDRAW_TESTS
void testDesktop(KisMainWindow *window);
#endif

void installBrushPanel(KisMainWindow *window);
void installGallery(KisMainWindow *window);
void installHub(KisMainWindow *window);
namespace {
bool arrange(KisMainWindow *window)
{
    // Reuse the registered dockers. Keep hidden docks in the native menu.
    auto dock = [window](const char *id) {
        return window->findChild<QDockWidget *>(QString::fromLatin1(id));
    };
    auto *tools = dock("ToolBox");
    auto *brushes = dock("PresetDocker");
    auto *options = dock("sharedtooldocker");
    auto *colors = dock("ColorSelectorNg");
    auto *navigator = dock("OverviewDocker");
    auto *layers = dock("KisLayerBox");
    if (!tools || !brushes || !options || !colors || !navigator || !layers) {
        qWarning("RL Draw: missing workspace docker");
        return false;
    }

    const auto panels = {tools, brushes, options, colors, navigator, layers};
    window->setUpdatesEnabled(false);
    for (auto *item : window->findChildren<QDockWidget *>(QString(), Qt::FindDirectChildrenOnly))
        item->hide();
    for (auto *item : panels) {
        item->setFloating(false);
        window->removeDockWidget(item);
    }
    window->setDockNestingEnabled(true);
    window->addDockWidget(Qt::LeftDockWidgetArea, tools);
    window->splitDockWidget(tools, brushes, Qt::Horizontal);
    window->splitDockWidget(brushes, options, Qt::Vertical);
    window->splitDockWidget(options, colors, Qt::Vertical);
    window->addDockWidget(Qt::RightDockWidgetArea, navigator);
    window->splitDockWidget(navigator, layers, Qt::Vertical);
    for (auto *item : panels)
        item->show();
    for (auto *bar : window->findChildren<QToolBar *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (bar->objectName() == QStringLiteral("mainToolBar") ||
            bar->objectName() == QStringLiteral("editToolBar") ||
            bar->objectName() == QStringLiteral("BrushesAndStuff")) {
            bar->setIconSize(QSize(20, 20));
            if (window->width() < 1260 && bar->objectName() == QStringLiteral("BrushesAndStuff"))
                window->insertToolBarBreak(bar);
            bar->show();
        }
    }

    const int width = window->width();
    const int height = window->height();
    window->resizeDocks({tools, brushes, layers},
                        {width < 1550 ? 64 : 40, qBound(200, width / 7, 260),
                         qBound(230, width / 5, 360)}, Qt::Horizontal);
    window->resizeDocks({brushes, options, colors}, {height * 35 / 100, height / 4, height / 3}, Qt::Vertical);
    window->resizeDocks({navigator, layers}, {height / 3, height * 2 / 3}, Qt::Vertical);
    window->setUpdatesEnabled(true);
    return true;
}

void setupWindow(KisMainWindow *window)
{
    if (window->property("rlDesktopReady").toBool())
        return;
    window->setProperty("rlDesktopReady", true);
    BrushImport::install(window);
    installGallery(window);
    installHub(window);
#if QT_CONFIG(xcb)
    if (auto *native = qApp->nativeInterface<QNativeInterface::QX11Application>()) {
        constexpr char id[] = "org.rldraw.RLDraw\0org.rldraw.RLDraw";
        xcb_change_property(native->connection(), XCB_PROP_MODE_REPLACE, window->winId(),
                            XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8, sizeof(id), id);
        xcb_flush(native->connection());
    }
#endif
    for (auto *action : window->findChildren<QAction *>()) {
        const auto id = action->objectName();
        if (id == QStringLiteral("settings_dockers_menu") && action->menu()) {
            action->menu()->addSeparator();
            action->menu()->addAction(QStringLiteral("RL Draw düzenini geri yükle"),
                                      window, [window] { arrange(window); });
        } else if (id == QStringLiteral("help_report_bug") || id == QStringLiteral("help_about_kde")
                   || id == QStringLiteral("manage_supporter_bundles")) {
            action->setVisible(false);
        } else if (id == QStringLiteral("help_contents")) {
            action->setText(QStringLiteral("Çizim kısayolları"));
        }
    }
    // Defer brush preview rendering and workspace changes until a canvas exists.
    const auto prepareEditor = [window] {
        if (!window->activeView() || window->property("rlEditorReady").toBool())
            return;
        window->setProperty("rlEditorReady", true);
        installBrushPanel(window);
        QSettings settings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                           + QStringLiteral("/workspace.ini"), QSettings::IniFormat);
        if (QCoreApplication::arguments().size() == 1 && !settings.value("configured", false).toBool()
            && arrange(window)) {
            QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [path = settings.fileName()] {
                QSettings(path, QSettings::IniFormat).setValue(QStringLiteral("configured"), true);
            });
        }
        qInfo("RL Draw: editor ready");
    };
    QObject::connect(window, &KisMainWindow::activeViewChanged, window, prepareEditor, Qt::QueuedConnection);
    prepareEditor();
#ifdef RLDRAW_TESTS
    if (qEnvironmentVariableIsSet("RLDRAW_SMOKE_TEST"))
        QTimer::singleShot(1200, window, [window] { testDesktop(window); });
#endif
}
}

extern "C" void configureRLDesktop()
{
    auto *part = KisPart::instance();
    QObject::connect(part, &KisPart::sigMainWindowIsBeingCreated, part, [](KisMainWindow *w) {
        QTimer::singleShot(0, w, [w] { setupWindow(w); });
    });
    for (const auto &window : part->mainWindows()) {
        if (window)
            QTimer::singleShot(0, window, [window] { setupWindow(window); });
    }
}
