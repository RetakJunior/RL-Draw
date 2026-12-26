// SPDX-License-Identifier: GPL-3.0-only
#include "ClipImport.h"
#include <KisMainWindow.h>
#include <QCoreApplication>
#include <QFileDialog>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QProgressDialog>
#include <QTemporaryDir>

bool ClipImport::open(KisMainWindow *window, const QString &path, QString &details)
{
    details.clear();
    QFile source(path);
    if (!source.open(QIODevice::ReadOnly) || source.read(8) != "CSFCHUNK") {
        details = QStringLiteral("Dosya okunamadı veya geçerli bir CLIP projesi değil.");
        return false;
    }
    source.close();
    QTemporaryDir temp;
    if (!temp.isValid()) {
        details = temp.errorString();
        return false;
    }
    const QString script = QCoreApplication::applicationDirPath()
        + "/../share/rldraw/clip_to_psd/clip_to_psd.py";
    const QString output = temp.filePath("drawing.psd");
    QProgressDialog progress(QStringLiteral("Clip Studio katmanları okunuyor…"),
                             QStringLiteral("İptal"), 0, 0, window);
    progress.setMinimumDuration(0);
    progress.setWindowModality(Qt::WindowModal);
    QProcess converter;
    converter.setWorkingDirectory(temp.path());
    // The host interpreter must not load the AppImage's bundled shared libraries.
    auto env = QProcessEnvironment::systemEnvironment();
    if (env.contains("APPIMAGE")) env.remove("LD_LIBRARY_PATH");
    converter.setProcessEnvironment(env);
    QObject::connect(&converter, &QProcess::finished, &progress, &QDialog::accept);
    QObject::connect(&converter, &QProcess::errorOccurred, &progress, &QDialog::reject);
    converter.start("python3", {"-I", "-B", script, "--blank-psd-preview",
        "--text-layer-raster", "enable", "--text-layer-vector", "disable",
        "--gradient-layer-raster", "enable", "--gradient-layer-vector", "disable",
        "--log-level", "WARNING", "-o", output, QFileInfo(path).absoluteFilePath()});
    if (!converter.waitForStarted()) {
        details = QStringLiteral("Python 3 başlatılamadı. ") + converter.errorString();
        return false;
    }
    if (converter.state() != QProcess::NotRunning) progress.exec();
    if (converter.state() != QProcess::NotRunning) {
        converter.kill();
        converter.waitForFinished();
        return false;
    }
    details = QString::fromUtf8(converter.readAllStandardError()).right(4096);
    if (converter.exitStatus() != QProcess::NormalExit || converter.exitCode() ||
        !QFileInfo(output).size()) {
        details.prepend(QStringLiteral("CLIP projesi dönüştürülemedi.\n"));
        return false;
    }
    // Import creates an untitled document and never writes back to the source.
    if (!window->openDocument(output, KisMainWindow::Import)) {
        details.prepend(QStringLiteral("Katmanlar açılamadı.\n"));
        return false;
    }
    return true;
}

void ClipImport::install(KisMainWindow *window, QMenu *file)
{
    auto *action = new QAction(QStringLiteral("Clip Studio çizimini içe aktar…"), window);
    action->setObjectName("rl_import_clip");
    file->insertAction(file->actions().value(3), action);
    QObject::connect(action, &QAction::triggered, window, [window] {
        const auto path = QFileDialog::getOpenFileName(window, QStringLiteral("Clip Studio çizimi"),
                                                       {}, "Clip Studio Paint (*.clip *.CLIP)");
        if (path.isEmpty()) return;
        QString details;
        const bool ok = open(window, path, details);
        if (details.isEmpty()) return;
        QMessageBox box(QMessageBox::Warning, "RL Draw", ok
            ? QStringLiteral("Bazı katmanlar farklı görünebilir. KRA olarak kaydetmeden önce kontrol edin.")
            : QStringLiteral("Çizim içe aktarılamadı."), QMessageBox::Ok, window);
        box.setDetailedText(details);
        box.exec();
    });
}
