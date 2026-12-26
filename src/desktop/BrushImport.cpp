// SPDX-License-Identifier: GPL-3.0-only
#include "BrushImport.h"
#include "ClipImport.h"
#include <KisGlobalResourcesInterface.h>
#include <KisMainWindow.h>
#include <KisResourceModel.h>
#include <KisResourceTypes.h>
#include <KisStorageModel.h>
#include <QBuffer>
#include <QDomDocument>
#include <QFileDialog>
#include <QImageReader>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>
#include <kis_brush.h>
#include <kis_paintop_preset.h>
#include <memory>
#include <sqlite3.h>

#include <QCryptographicHash>
#include <QSaveFile>
#include <cmath>
namespace
{
bool stamp(const QString &name)
{
    static const QRegularExpression keep(
        "pixel|piksel|dots|nokta|damga|stamp|pattern|desen|square|kare|scatter|speckle|spray|splatter|sıçra",
        QRegularExpression::CaseInsensitiveOption);
    return name.contains(keep);
}

// A paper bitmap starts and ends abruptly at the image boundary. Turn that
// footprint into a soft mask without flattening the fibres inside the tip.
bool softenTip(QImage &image, const QString &name)
{
    if (image.isNull() || std::min(image.width(), image.height()) < 8 || stamp(name))
        return false;
    const int w = image.width(), h = image.height();
    int border = 0, covered = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (x >= qMax(1, w / 18) && x < w - qMax(1, w / 18) && y >= qMax(1, h / 18)
                && y < h - qMax(1, h / 18))
                continue;
            const auto c = image.pixel(x, y);
            ++border;
            covered += qAlpha(c) * (255 - qGray(c)) > 2000;
        }
    const bool square = border > 0 && covered > border * .23;
    static const QRegularExpression paint(
        "oil|yağ|watercolor|sulu boya|gouache", QRegularExpression::CaseInsensitiveOption);
    if (!square && !name.contains(paint))
        return false;
    image = image.convertToFormat(QImage::Format_ARGB32);
    const float inner = square ? .57f : .78f;
    for (int y = 0; y < h; ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const float u = (2 * x + 1.f) / w - 1.f, v = (2 * y + 1.f) / h - 1.f;
            const float a = qBound(0.f, (1.f - std::sqrt(u * u + v * v)) / (1.f - inner), 1.f);
            line[x] = qRgba(qRed(line[x]), qGreen(line[x]), qBlue(line[x]),
                qRound(qAlpha(line[x]) * a * a * (3 - 2 * a)));
        }
    }
    return true;
}
bool writeAtomically(const QString &path, const QByteArray &data)
{
    QSaveFile out(path);
    return !data.isEmpty() && out.open(QIODevice::WriteOnly) && out.write(data) == data.size()
        && out.commit();
}
QByteArray encodeTip(const QImage &image)
{
    QBuffer png;
    png.open(QIODevice::WriteOnly);
    return image.save(&png, "PNG") ? png.data() : QByteArray();
}
}

// Run before resource indexing. Only migrate KPPs created by our own importer.
// Source material, native Krita presets and intentional stamp brushes are untouched.
extern "C" void upgradeRLBrushes(const QDir &folder)
{
    static const QRegularExpression generated("_[0-9a-f]{12}\\.kpp$");
    static const QRegularExpression tipName("^[\\p{L}\\p{N}_-]+_[0-9a-f]{12}\\.png$");
    const QDir tips(folder.absoluteFilePath("../brushes"));
    static const QSet<QString> stock = { "RL_Lettering.kpp", "RL_Flat.kpp", "RL_Chalk.kpp" };
    for (const QFileInfo &file : folder.entryInfoList({ "*.kpp" }, QDir::Files | QDir::NoSymLinks)) {
        const bool builtIn = stock.contains(file.fileName());
        if ((!builtIn && !file.fileName().contains(generated)) || file.size() > 32 * 1024 * 1024)
            continue;
        QImageReader reader(file.filePath(), "PNG");
        QDomDocument doc;
        if (!doc.setContent(reader.text("preset")))
            continue;
        auto root = doc.documentElement();
        const QString name = root.attribute("name");
        if (root.attribute("paintopid") != "paintbrush" || root.hasAttribute("rl_smooth")
            || reader.text("preset").contains("name=\"rl_smooth\"") || stamp(name))
            continue;
        auto param = root.firstChildElement("param");
        while (!param.isNull() && param.attribute("name") != "brush_definition")
            param = param.nextSiblingElement("param");
        QDomDocument def;
        if (param.isNull() || !def.setContent(param.text()))
            continue;
        auto brush = def.documentElement();
        const double interval = brush.attribute("spacing").toDouble();
        if (interval >= .5)
            continue;
        if (builtIn) {
            auto mask = brush.firstChildElement("MaskGenerator");
            if (reader.text("version") != "2.2" || mask.attribute("type") != "rect")
                continue;
            mask.setAttribute("type", "circle");
        }
        auto thumbnail = reader.read();
        if (thumbnail.isNull())
            continue;
        if (interval > .045)
            brush.setAttribute("spacing", "0.045");
        const auto filename = brush.attribute("filename");
        if (filename.contains(tipName)) {
            for (auto res = root.firstChildElement("resources").firstChildElement("resource"); !res.isNull();
                res = res.nextSiblingElement("resource")) {
                if (res.attribute("filename") != filename || res.attribute("type") != "brushes")
                    continue;
                const auto data = QByteArray::fromBase64(res.text().toLatin1());
                const auto path = tips.filePath(filename);
                QFile original(path);
                if (QFileInfo(path).isSymLink() || !original.open(QIODevice::ReadOnly)
                    || original.size() > 32 * 1024 * 1024)
                    continue;
                auto tip = QImage::fromData(data, "PNG");
                if (!softenTip(tip, name))
                    continue;
                const auto png = encodeTip(tip);
                const auto stored = original.readAll();
                if (stored != data && stored != png)
                    continue;
                if (stored != png && !writeAtomically(path, png))
                    continue;
                const auto md5
                    = QString::fromLatin1(QCryptographicHash::hash(png, QCryptographicHash::Md5).toHex());
                brush.setAttribute("md5sum", md5);
                res.setAttribute("md5sum", md5);
                res.replaceChild(
                    doc.createCDATASection(QString::fromLatin1(png.toBase64())), res.firstChild());
            }
        }
        root.setAttribute("rl_smooth", 2);
        if (param.firstChild().isCDATASection())
            param.replaceChild(doc.createCDATASection(def.toString(-1)), param.firstChild());
        else
            param.replaceChild(doc.createTextNode(def.toString(-1)), param.firstChild());
        thumbnail.setText("preset", doc.toString(-1));
        if (!writeAtomically(file.filePath(), encodeTip(thumbnail)))
            qWarning() << "Fırça güncellenemedi" << name;
    }
}

namespace BrushImport
{
namespace {
struct Settings {
    QString name;
    double size = 0;
    double opacity = 1;
    double spacing = .1;
    int tipWidth = 0;
};

QString filename(QString name, const QString &suffix)
{
    name.replace(QRegularExpression(QStringLiteral("[^\\p{L}\\p{N}_-]")), "_");
    return name.left(64) + "_" + QUuid::createUuid().toString(QUuid::Id128).left(12) + suffix;
}

KoResourceSP smoothRaster(KisResourceModel &tips, const KoResourceSP &tip, const QString &name)
{
    auto brush = tip.dynamicCast<KisBrush>();
    if (!brush)
        return tip;
    auto image = brush->brushTipImage();
    if (!softenTip(image, name))
        return tip;
    QBuffer png;
    png.setData(encodeTip(image));
    png.open(QIODevice::ReadOnly);
    auto result = tips.importResource(filename(name, ".png"), &png, false);
    return result ? result : tip;
}

bool addPreset(KisResourceModel &presets, const Settings &settings, const KoResourceSP &tip)
{
    QDomDocument doc;
    auto root = doc.createElement("Preset");
    doc.appendChild(root);
    root.setAttribute("name", settings.name);
    root.setAttribute("paintopid", "paintbrush");
    auto param = [&](const QString &key, const QString &value) {
        auto item = doc.createElement("param");
        item.setAttribute("name", key);
        item.appendChild(doc.createTextNode(value));
        root.appendChild(item);
    };
    QDomDocument definition;
    auto brush = definition.createElement("Brush");
    definition.appendChild(brush);
    brush.setAttribute("BrushVersion", 2);
    brush.setAttribute("spacing", stamp(settings.name) || settings.spacing>=.5 ?
        settings.spacing : qMin(.045,settings.spacing));
    QImage preview(200, 200, QImage::Format_ARGB32_Premultiplied);
    preview.fill(Qt::white);
    QPainter painter(&preview);
    if (tip) {
        const auto raster=tip.dynamicCast<KisBrush>();
        const auto image = raster ? raster->brushTipImage() : tip->image();
        if (image.isNull()) return false;
        const auto ext = QFileInfo(tip->filename()).suffix().toLower();
        const auto type = tip->resourceType().second == ResourceSubType::AbrBrushes ? "abr_brush" :
                          ext == "svg" ? "svg_brush" : ext == "png" ? "png_brush" : "gbr_brush";
        brush.setAttribute("type", type);
        brush.setAttribute("md5sum", tip->md5Sum());
        brush.setAttribute("filename", tip->filename());
        brush.setAttribute("ColorAsMask", 1);
        const int width = settings.tipWidth > 0 ? settings.tipWidth : qMax(1, qMax(image.width(), image.height()));
        brush.setAttribute("scale", (settings.size > 0 ? settings.size : qMin(128., double(width))) / width);
        const auto thumb = image.scaled(184, 184, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        painter.drawImage((200 - thumb.width()) / 2, (200 - thumb.height()) / 2, thumb);
    } else {
        brush.setAttribute("type", "auto_brush");
        brush.setAttribute("density", 1);
        auto mask = definition.createElement("MaskGenerator");
        mask.setAttribute("type", "circle");
        mask.setAttribute("id", "default");
        mask.setAttribute("diameter", settings.size);
        for (auto key : {"hfade", "vfade", "ratio", "antialiasEdges"}) mask.setAttribute(key, 1);
        mask.setAttribute("spikes", 2);
        brush.appendChild(mask);
        painter.setBrush(Qt::black);
        painter.drawEllipse(35, 35, 130, 130);
    }
    painter.end();
    param("paintop", "paintbrush");
    param("rl_smooth", "2");
    param("brush_definition", definition.toString(-1));
    param("CompositeOp", "normal");
    param("ColorSource/Type", "plain");
    param("PressureSize", "true");
    param("SizeValue", "1");
    param("FlowValue", "1");
    param("OpacityVersion", "2");
    param("OpacityValue", QString::number(settings.opacity));
    KisPaintOpPresetSP preset(new KisPaintOpPreset(filename(settings.name, ".kpp")));
    preset->fromXML(root, KisGlobalResourcesInterface::instance());
    preset->setName(settings.name);
    preset->setImage(preview);
    return preset->valid() && presets.addResource(preset);
}

using Db = std::unique_ptr<sqlite3, decltype(&sqlite3_close)>;
using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;
Statement query(sqlite3 *db, const char *sql)
{
    sqlite3_stmt *stmt = nullptr;
    sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
    return Statement(stmt, sqlite3_finalize);
}

// CSP stores its subtool settings and material containers in a SQLite file.
// Keep input read-only and extract only the PNG portion of each material.
int importSut(const QString &path, KisResourceModel &tips, KisResourceModel &presets)
{
    sqlite3 *raw = nullptr;
    const int status = sqlite3_open_v2(QFile::encodeName(path), &raw, SQLITE_OPEN_READONLY, nullptr);
    Db db(raw, sqlite3_close);
    if (status != SQLITE_OK) return 0;
    sqlite3_db_config(raw, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr);
    sqlite3_limit(raw, SQLITE_LIMIT_LENGTH, 64 * 1024 * 1024);
    Settings settings{QFileInfo(path).completeBaseName()};
    auto variant = query(raw, "SELECT BrushSize FROM Variant WHERE BrushSize>0 LIMIT 1");
    if (!variant || sqlite3_step(variant.get()) != SQLITE_ROW) return 0;
    settings.size = qBound(1., sqlite3_column_double(variant.get(), 0), 1000.);
    auto name = query(raw, "SELECT NodeName FROM Node WHERE length(NodeName)>0 LIMIT 1");
    if (name && sqlite3_step(name.get()) == SQLITE_ROW)
        settings.name = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(name.get(), 0))).left(128);
    auto numeric = [raw](const char *sql, double fallback) {
        auto stmt = query(raw, sql);
        if (!stmt || sqlite3_step(stmt.get()) != SQLITE_ROW || sqlite3_column_type(stmt.get(), 0) == SQLITE_NULL)
            return fallback;
        double n = sqlite3_column_double(stmt.get(), 0);
        // CSP stores percentages, including 1 for one percent.
        return n / 100.;
    };
    settings.opacity = qBound(0., numeric("SELECT Opacity FROM Variant WHERE BrushSize>0 LIMIT 1", 1.), 1.);
    settings.spacing = qBound(.01, numeric("SELECT BrushInterval FROM Variant WHERE BrushSize>0 LIMIT 1", .1), 5.);
    // Match the UTF-16LE paths in the variant. MaterialFile also holds paper
    // textures, which must never become rectangular brush stamps.
    auto variantBlob = [raw](const char *sql) {
        auto stmt = query(raw, sql);
        if (!stmt || sqlite3_step(stmt.get()) != SQLITE_ROW) return QByteArray();
        return QByteArray(static_cast<const char *>(sqlite3_column_blob(stmt.get(), 0)),
                          sqlite3_column_bytes(stmt.get(), 0));
    };
    const auto patterns = variantBlob("SELECT BrushPatternImageArray FROM Variant WHERE BrushSize>0 LIMIT 1");
    const auto texture = variantBlob("SELECT TextureImage FROM Variant WHERE BrushSize>0 LIMIT 1");
    auto materials = query(raw, "SELECT FileData, OriginalPath FROM MaterialFile WHERE length(FileData)>0 LIMIT 128");
    if (!materials)
        materials = query(raw, "SELECT FileData, NULL FROM MaterialFile WHERE length(FileData)>0 LIMIT 128");
    int count = 0;
    bool hasData = false;
    if (materials) {
        int rc;
        while ((rc = sqlite3_step(materials.get())) == SQLITE_ROW) {
            const auto *path16 = static_cast<const char *>(sqlite3_column_text16(materials.get(), 1));
            if (path16) {
                const QByteArray ref(path16, sqlite3_column_bytes16(materials.get(), 1));
                if (!ref.isEmpty() && texture.contains(ref) && !patterns.contains(ref)) continue;
            }
            hasData = true;
            auto data = QByteArray::fromRawData(static_cast<const char *>(sqlite3_column_blob(materials.get(), 0)),
                                                 sqlite3_column_bytes(materials.get(), 0));
            const auto start = data.lastIndexOf(QByteArray::fromHex("89504e470d0a1a0a"));
            if (start < 0) continue;
            QBuffer input(&data);
            input.open(QIODevice::ReadOnly);
            input.seek(start);
            QImageReader reader(&input, "png");
            auto size = reader.size();
            if (!size.isValid() || qint64(size.width()) * size.height() > 16777216) continue;
            auto image = reader.read();
            if (image.isNull()) continue;
            if(settings.spacing<.5) softenTip(image,settings.name);
            Settings current = settings;
            current.tipWidth = qMax(image.width(), image.height());
            if (count) current.name += QString(" %1").arg(count + 1);
            QBuffer png;
            png.open(QIODevice::ReadWrite);
            if (!image.save(&png, "PNG") || !png.seek(0)) continue;
            auto tip = tips.importResource(filename(current.name, ".png"), &png, false);
            if (tip && addPreset(presets, current, tip)) ++count;
        }
        if (rc != SQLITE_DONE) return count;
    }
    return hasData ? count : int(addPreset(presets, settings, {}));
}
}

Result importFiles(const QStringList &paths)
{
    KisResourceModel presets(ResourceType::PaintOpPresets);
    KisResourceModel tips(ResourceType::Brushes);
    Result result;
    for (const auto &path : paths) {
        const QFileInfo info(path);
        const auto ext = info.suffix().toLower();
        int added = 0;
        if (ext == "clip") {
            result.errors << info.fileName() + QStringLiteral(" — Çizim projesi. Clip Studio’da alt aracı .sut olarak dışa aktarın.");
            continue;
        } else if (ext == "sut") {
            added = importSut(path, tips, presets);
        } else if (ext == "kpp") {
            added = presets.importResourceFile(path, false) ? 1 : 0;
        } else if (ext == "bundle" || ext == "abr") {
            QSet<int> previous;
            if (ext == "abr") {
                for (int i = 0; i < tips.rowCount(); ++i)
                    previous.insert(
                        tips.index(i, 0).data(Qt::UserRole + KisAbstractResourceModel::Id).toInt());
            }
            if (KisStorageModel::instance()->importStorage(path, KisStorageModel::None)) {
                added = 1;
                if (ext == "abr") {
                    QList<KoResourceSP> imported;
                    for (int i = 0; i < tips.rowCount(); ++i) {
                        const auto index = tips.index(i, 0);
                        if (previous.contains(
                                index.data(Qt::UserRole + KisAbstractResourceModel::Id).toInt()))
                            continue;
                        auto tip = tips.resourceForIndex(index);
                        if (tip)
                            imported.append(tip);
                    }
                    for (const auto &tip : imported)
                        addPreset(presets, { tip->name() }, smoothRaster(tips, tip, tip->name()));
                }
            }
        } else if (QStringList { "gbr", "gih", "png", "svg" }.contains(ext)) {
            KoResourceSP tip;
            QImage image;
            if (ext == "png")
                image.load(path);
            if (softenTip(image, info.completeBaseName())) {
                QBuffer png;
                png.setData(encodeTip(image));
                png.open(QIODevice::ReadOnly);
                tip = tips.importResource(filename(info.completeBaseName(), ".png"), &png, false);
            } else
                tip = tips.importResourceFile(path, false);
            if (tip && ext == "gbr")
                tip = smoothRaster(tips, tip, info.completeBaseName());
            if (tip && addPreset(presets, {info.completeBaseName()}, tip)) added = 1;
        }
        if (added) ++result.imported;
        else result.errors << info.fileName() + QStringLiteral(" — Okunamadı, desteklenmiyor veya zaten kayıtlı.");
    }
    return result;
}

void install(KisMainWindow *window)
{
    auto *file = window->menuBar()->findChild<QMenu *>("file");
    if (!file && !window->menuBar()->actions().isEmpty())
        file = window->menuBar()->actions().first()->menu();
    if (!file) return;
    ClipImport::install(window, file);
    auto *action = new QAction(QStringLiteral("Fırçaları içe aktar…"), window);
    action->setObjectName("rl_import_brushes");
    file->insertAction(file->actions().value(3), action);
    QObject::connect(action, &QAction::triggered, window, [window] {
        const auto paths = QFileDialog::getOpenFileNames(window, QStringLiteral("Fırçaları içe aktar"), {},
            QStringLiteral("Fırçalar (*.sut *.kpp *.bundle *.abr *.gbr *.gih *.png *.svg);;Clip Studio Paint (*.sut);;Krita (*.kpp *.bundle);;Photoshop (*.abr);;GIMP ve fırça uçları (*.gbr *.gih *.png *.svg);;Tüm dosyalar (*)"));
        if (paths.isEmpty()) return;
        const auto result = importFiles(paths);
        QMessageBox box(QMessageBox::Information, "RL Draw",
                        QStringLiteral("%1 / %2 dosya içe aktarıldı.").arg(result.imported).arg(paths.size()),
                        QMessageBox::Ok, window);
        if (!result.errors.isEmpty()) box.setInformativeText(result.errors.join('\n'));
        box.setTextFormat(Qt::PlainText);
        box.exec();
    });
}
}
