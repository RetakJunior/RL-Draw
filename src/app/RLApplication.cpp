// SPDX-License-Identifier: GPL-3.0-only
#include "RLApplication.h"
#include <KConfig>
#include <KLocalizedString>
#include <KoColorProfile.h>
#include <KoColorSpace.h>
#include <KoColorSpaceRegistry.h>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSurfaceFormat>
#include <QWidget>
#include <kis_image_config.h>
#include <xcb/xcb.h>

namespace
{
constexpr char appId[] = "org.rldraw.RLDraw";
}
void RLApplication::prepare()
{
    QSurfaceFormat fmt;
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(fmt);
    QCoreApplication::setApplicationName(QStringLiteral("rldraw"));
    QCoreApplication::setAttribute(Qt::AA_CompressTabletEvents, false);
}
RLApplication::RLApplication(int &argc, char **argv)
    : QApplication(argc, argv)
{
    setApplicationName(QStringLiteral("rldraw"));
    setApplicationDisplayName(QStringLiteral("RL Draw"));
    setDesktopFileName(QString::fromLatin1(appId));
    setApplicationVersion(QStringLiteral("0.2.0"));
    setStyle(QStringLiteral("Fusion"));
    KLocalizedString::setApplicationDomain("rldraw");
    KConfig::setMainConfigName(QStringLiteral("rldraw/engine.conf"));
}

QString RLApplication::initializationError()
{
    for (auto location : { QStandardPaths::AppConfigLocation, QStandardPaths::AppDataLocation,
             QStandardPaths::CacheLocation }) {
        const auto path = QStandardPaths::writableLocation(location);
        if (path.isEmpty() || !QDir().mkpath(path) || !QFileInfo(path).isWritable())
            return QStringLiteral("RL Draw kullanıcı dizinine yazılamıyor.");
    }
    KisImageConfig(false).setSwapDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
    auto *registry = KoColorSpaceRegistry::instance();
    const auto *srgb = registry->p709SRGBProfile();
    const auto *cs = registry->rgb8();
    if (!cs || !cs->profile() || cs->profile()->rawData().isEmpty() || !srgb
        || cs->profile()->name() != srgb->name())
        return QStringLiteral("RL Draw renk motoru yüklenemedi. Uygulamayı yeniden derleyin.");
    return { };
}

void RLApplication::applyWindowIdentity(QWidget *window)
{
#if QT_CONFIG(xcb)
    if (auto *native = qApp->nativeInterface<QNativeInterface::QX11Application>()) {
        auto *connection = native->connection();
        const QByteArray pair = QByteArray(appId) + '\0' + appId + '\0';
        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, window->winId(), XCB_ATOM_WM_CLASS,
            XCB_ATOM_STRING, 8, pair.size(), pair.constData());
        xcb_flush(connection);
    }
#else
    Q_UNUSED(window);
#endif
}
