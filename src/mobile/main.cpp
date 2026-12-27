// SPDX-License-Identifier: GPL-3.0-only
#include "Canvas.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickImageProvider>
#include <QQuickWindow>
#include <QStandardPaths>

#ifdef RL_MOBILE_TESTS
int smoke(QQuickWindow *);
#endif

// The picker displays a real dry brush mark for each support. Qt caches
// these four small images by URL, independently of the current project.
class PaperPreview final : public QQuickImageProvider
{
public:
    PaperPreview()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }
    QImage requestImage(const QString &id, QSize *size, const QSize &) override
    {
        bool ok;
        const int index = id.toInt(&ok);
        if (!ok || !RL::validPaper(index))
            return {};
        QImage swatch(96, 52, QImage::Format_ARGB32);
        swatch.fill(qRgb(249, 247, 238));
        RL::Recipe tip;
        tip.water = true;
        tip.paper = RL::Paper(index);
        tip.liquid = 0;
        tip.diameter = 46;
        tip.aspect = .62f;
        tip.stiffness = .2f;
        RL::Surface surface;
        RL::Tool tool;
        for (int x = 4; x <= 96; x += 2)
            surface.dab(tip, tool, { double(x), 35 - x * .2 }, .88f, {}, qRgb(27, 76, 152), swatch, {}, 1,
                false, true);
        if (size)
            *size = swatch.size();
        return swatch;
    }
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("RLDraw");
    app.setApplicationName("RL Draw");
    app.setApplicationVersion("0.5.0");
#ifdef RL_MOBILE_TESTS
    const bool testing = app.arguments().contains("--smoke");
    if (testing) {
        app.setApplicationName("RLDrawSmoke-" + QString::number(app.applicationPid()));
        QStandardPaths::setTestModeEnabled(true);
    }
#endif
    if (QSettings().value("software", false).toBool())
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    qmlRegisterType<Replay>("RLDraw", 1, 0, "ReplayView");
    qmlRegisterType<Canvas>("RLDraw", 1, 0, "PaintCanvas");
    QQmlApplicationEngine engine;
    engine.addImageProvider("paper", new PaperPreview);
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
