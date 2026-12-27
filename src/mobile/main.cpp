// SPDX-License-Identifier: GPL-3.0-only
#include "Canvas.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QStandardPaths>

#ifdef RL_MOBILE_TESTS
int smoke(QQuickWindow *);
#endif

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("RLDraw");
    app.setApplicationName("RL Draw");
    app.setApplicationVersion("0.3.0");
#ifdef RL_MOBILE_TESTS
    const bool testing = app.arguments().contains("--smoke");
    if (testing) {
        app.setApplicationName("RLDrawSmoke-" + QString::number(app.applicationPid()));
        QStandardPaths::setTestModeEnabled(true);
    }
#endif
    if (QSettings().value("software", false).toBool())
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    qmlRegisterType<Canvas>("RLDraw", 1, 0, "PaintCanvas");
    QQmlApplicationEngine engine;
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
#ifdef RL_MOBILE_TESTS
    if (testing)
        return smoke(window);
#endif
    return app.exec();
}
