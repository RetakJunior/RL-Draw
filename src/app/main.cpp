// SPDX-License-Identifier: GPL-3.0-only
#include "RLApplication.h"
#include "ui/RLMainWindow.h"
#include <QMessageBox>
#include <QOpenGLContext>

int main(int argc, char **argv)
{
    RLApplication::prepare();
    RLApplication app(argc, argv);
    QString error = app.initializationError();
    QOpenGLContext probe;
    if (error.isEmpty()
        && (!probe.create() || probe.isOpenGLES() || probe.format().version() < std::pair { 3, 3 })) {
        error = QStringLiteral("Tuvali açmak için OpenGL 3.3 veya üstü gerekiyor.");
    }
    if (!error.isEmpty()) {
        QMessageBox::critical(nullptr, QStringLiteral("RL Draw"), error);
        return 1;
    }
    RLMainWindow window;
    window.show();
    RLApplication::applyWindowIdentity(&window);
    return app.exec();
}
