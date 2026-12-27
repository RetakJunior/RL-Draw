// SPDX-License-Identifier: GPL-3.0-only
#include "Canvas.h"
#include <QDataStream>
#include <QDir>
#include <QGuiApplication>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>
#include <QPainter>
#include <QQuickWindow>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTabletEvent>
#include <QUuid>
#include <QtConcurrentRun>
#include <cmath>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

namespace
{
constexpr int N = RL::Tile::side;
constexpr quint32 format = 0x524c4401;
QString fileName(QUrl url)
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}
QByteArray contents(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
const QJsonArray &recipes()
{
    static const QJsonArray result = QJsonDocument::fromJson(contents(":/brushes.json")).array();
    return result;
}
}

Canvas::Canvas(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/projects/";
    QDir().mkpath(dir);
    const int preferred = QSettings().value("paper", int(RL::Paper::ColdPress)).toInt();
    if (RL::validPaper(preferred))
        newPaper = RL::Paper(preferred);
    mixEnabled = QSettings().value("mixing", true).toBool();
    monitor = QSettings().value("showFps", false).toBool();
    level = QSettings().value("quality", 0).toInt();
    setAcceptTouchEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setAntialiasing(true);
    setOpaquePainting(true);
    connect(this, &QQuickItem::windowChanged, this, [this](QQuickWindow *window) {
        if (observed) {
            observed->removeEventFilter(this);
            disconnect(observed, nullptr, this, nullptr);
        }
        observed = window;
        if (!window)
            return;
        window->installEventFilter(this);
        monitorFrames();
        connect(window, &QQuickWindow::sceneGraphError, this, [this](auto, const QString &error) {
            qWarning() << error;
            // Qt selects its graphics backend before the first window is shown.
            QSettings().setValue("software", true);
            preserve();
        });
        connect(window, &QQuickWindow::sceneGraphInvalidated, this, &Canvas::preserve, Qt::QueuedConnection);
        connect(
            window, &QQuickWindow::sceneGraphInitialized, this,
            [this] {
                emit marginsChanged();
                schedule();
                update();
            },
            Qt::QueuedConnection);
        emit marginsChanged();
    });
    drying.setSingleShot(true);
    autosave.setSingleShot(true);
    connect(&drying, &QTimer::timeout, this, &Canvas::evolve);
    connect(&job, &QFutureWatcher<QList<Step>>::finished, this, &Canvas::apply);
    connect(&autosave, &QTimer::timeout, this, &Canvas::saveInBackground);
    connect(&writer, &QFutureWatcher<bool>::finished, this, &Canvas::saved);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](auto state) {
        suspended = state != Qt::ApplicationActive;
        if (suspended) {
            preserve();
        } else {
            schedule();
            update();
        }
    });
    connect(qGuiApp, &QCoreApplication::aboutToQuit, this, &Canvas::preserve);
}
void Canvas::preserve()
{
    ++generation;
    finish();
    stylus = navigating = ignoreTouches = false;
    finger = -1;
    drying.stop();
    save();
}
Canvas::~Canvas()
{
    if (observed)
        observed->removeEventFilter(this);
    job.waitForFinished();
    writer.waitForFinished();
}
QVariantMap Canvas::insets() const
{
    QMarginsF margins;
#ifdef Q_OS_IOS
    extern QMarginsF safeInsets(QQuickWindow *);
    if (window())
        margins = safeInsets(window());
#endif
    return { { "left", margins.left() }, { "right", margins.right() }, { "top", margins.top() },
        { "bottom", margins.bottom() } };
}
QString Canvas::notices() const
{
    return "RL Draw · GPL-3.0\nQt 6 · LGPL-3.0\nSpectral.js 3.0.0\n"
        + QString::fromUtf8(contents(":/third_party/spectral/LICENSE")) + "\n"
        + QString::fromUtf8(contents(":/LICENSE"));
}
QStringList Canvas::presets() const
{
    QStringList out;
    for (const auto &value : recipes())
        out << value.toObject()["name"].toString();
    return out;
}
QVariantMap Canvas::preset(int index) const
{
    return recipes().at(index).toObject().toVariantMap();
}

void Canvas::configure(int index, double width, double alpha, QColor color, bool erase, double water)
{
    if (penDown || index < 0 || index >= recipes().size())
        return;
    const auto spec = recipes()[index].toObject();
    brush.water = spec["paintop"] == "rlwater";
    brush.diameter = qBound(1., width, 300.);
    brush.liquid = brush.water ? qBound(0., water, 1.) : spec["liquid"].toDouble();
    brush.shape = spec["shape"].toInt();
    brush.angle = qDegreesToRadians(spec["angle"].toDouble());
    brush.aspect = spec["aspect"].toDouble();
    brush.viscosity = spec["viscosity"].toDouble();
    brush.grain = spec["grain"].toDouble();
    brush.load = spec["load"].toDouble();
    brush.stiffness = spec["stiffness"].toDouble();
    brush.drag = spec["drag"].toDouble();
    brush.drying = spec["drying"].toDouble();
    brush.flow = spec["flow"].toDouble();
    brush.edge = spec["edge"].toDouble();
    brush.thickness = spec["thickness"].toDouble();
    opacity = qBound(0., alpha, 1.);
    ink = color;
    eraser = erase;
}
void Canvas::setPaper(int index)
{
    if (penDown || !RL::validPaper(index) || index == paper())
        return;
    if (!layerCount()) {
        newPaper = RL::Paper(index);
        QSettings().setValue("paper", index);
        emit changed();
        return;
    }
    // The same undo snapshot covers every layer. In-flight drying results
    // from the previous support are invalidated by checkpoint().
    checkpoint();
    doc.paper = RL::Paper(index);
    commit();
}
void Canvas::setMixing(bool on)
{
    mixEnabled = on;
    QSettings().setValue("mixing", on);
    emit changed();
}
void Canvas::setShowFps(bool enabled)
{
    monitor = enabled;
    QSettings().setValue("showFps", enabled);
    monitorFrames();
    emit fpsChanged();
}
void Canvas::monitorFrames()
{
    disconnect(frameConnection);
    measuredFps = 0;
    if (!observed || !monitor)
        return;
    // Passively count Qt frame submissions during a stroke. No render loop
    // or timer is requested when the canvas is idle.
    frameConnection = connect(
        observed, &QQuickWindow::frameSwapped, this,
        [this] {
            if (!penDown || !monitor)
                return;
            if (!frameTimer.isValid()) {
                frameTimer.start();
                frames = 0;
                return;
            }
            ++frames;
            const auto ms = frameTimer.elapsed();
            if (ms >= 500) {
                measuredFps = qRound(frames * 1000. / ms);
                frames = 0;
                frameTimer.restart();
                emit fpsChanged();
            }
        },
        Qt::QueuedConnection);
}
void Canvas::setQuality(int value)
{
    level = std::clamp(value, 0, 2);
    QSettings().setValue("quality", level);
    emit changed();
    update();
}
int Canvas::budget() const
{
    static const int memory = [] {
#ifdef Q_OS_ANDROID
        QJniObject context = QNativeInterface::QAndroidApplication::context();
        auto service = context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
            QJniObject::fromString("activity").object());
        if (service.isValid())
            return std::clamp(service.callMethod<jint>("getMemoryClass") / 2, 48, 192);
#endif
        return 128;
    }();
    return memory * 1024 * 1024;
}
QString Canvas::quality() const
{
    if (level == 1
        || (!level
            && (budget() <= 96 * 1024 * 1024 || QThread::idealThreadCount() < 5
                || QQuickWindow::graphicsApi() == QSGRendererInterface::Software)))
        return "Ekonomik";
    return "Yüksek";
}
QVariantList Canvas::gallery() const
{
    QVariantList entries;
    for (const QFileInfo &file : QDir(dir).entryInfoList({ "*.rld" }, QDir::Files, QDir::Time)) {
        QFile f(file.filePath());
        if (!f.open(QIODevice::ReadOnly))
            continue;
        QDataStream in(&f);
        QString label;
        quint32 tag;
        in >> tag >> label;
        if (tag != format || in.status() != QDataStream::Ok)
            continue;
        const auto key = file.completeBaseName();
        entries.append(QVariantMap {
            { "id", key }, { "title", label }, { "thumbnail", QUrl::fromLocalFile(dir + key + ".png") } });
    }
    return entries;
}
bool Canvas::create(int w, int h, const QUrl &url)
{
    if (!id.isEmpty())
        return false;
    QImage pixels;
    if (!url.isEmpty()) {
        QImageReader reader(fileName(url));
        reader.setAutoTransform(true);
        const QSize sz = reader.size();
        if (!sz.isValid() || qint64(sz.width()) * sz.height() > 16777216) {
            emit message("Görsel okunamadı veya çok büyük.");
            return false;
        }
        if (sz.width() * sz.height() > 8388608)
            reader.setScaledSize(sz.scaled(2800, 2800, Qt::KeepAspectRatio));
        pixels = reader.read().convertToFormat(QImage::Format_ARGB32);
    } else if (w > 0 && h > 0 && w <= 8192 && h <= 8192 && qint64(w) * h <= 8388608) {
        pixels = QImage(w, h, QImage::Format_ARGB32);
        pixels.fill(Qt::transparent);
    }
    if (pixels.isNull()) {
        emit message("En fazla 8 megapiksel ve kenar başına 8192 px seçin.");
        return false;
    }
    id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    name = QString("Çizim %1").arg(QDir(dir).entryList({ "*.rld" }, QDir::Files).size() + 1);
    doc.paper = newPaper;
    doc.layers.append(Layer { pixels, {}, true });
    dirty = true;
    fit();
    emit changed();
    if (save())
        return true;
    doc = {};
    id.clear();
    emit changed();
    return false;
}
bool Canvas::open(const QString &key)
{
    if (!id.isEmpty() || QUuid(key).isNull())
        return false;
    QFile f(dir + key + ".rld");
    auto error = [this] {
        emit message("Çizim açılamadı.");
        return false;
    };
    if (!f.open(QIODevice::ReadOnly))
        return error();
    QDataStream in(&f);
    quint32 tag;
    int count;
    Document next;
    in >> tag >> name >> count >> next.current;
    if (tag != format || count < 1 || count > 24 || next.current < 0 || next.current >= count)
        return error();
    for (int i = 0; i < count; ++i) {
        Layer layer;
        QByteArray packed;
        in >> layer.visible >> layer.pixels >> packed;
        if (in.status() != QDataStream::Ok || layer.pixels.isNull()
            || (i && layer.pixels.size() != next.layers.first().pixels.size())
            || !layer.surface.restore(packed, layer.pixels.rect()))
            return error();
        layer.pixels = layer.pixels.convertToFormat(QImage::Format_ARGB32);
        next.layers.append(std::move(layer));
    }
    // 0.3.0 ended immediately after the last layer. Its original surface
    // corresponds to cold press. Old readers ignore the optional trailing ID.
    if (!in.atEnd()) {
        quint8 paper;
        in >> paper;
        if (in.status() != QDataStream::Ok || !RL::validPaper(paper) || !in.atEnd())
            return error();
        next.paper = RL::Paper(paper);
    }
    doc = std::move(next);
    id = key;
    fit();
    emit changed();
    schedule();
    return true;
}
QImage Canvas::flattened() const
{
    QImage image(sheet(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    for (const Layer &l : doc.layers)
        if (l.visible)
            painter.drawImage(0, 0, l.pixels);
    painter.end();
    return image;
}
bool Canvas::writeDocument(const Document &snapshot, const QString &path, const QString &title)
{
    QSaveFile file(path + ".rld");
    if (!file.open(QIODevice::WriteOnly))
        return false;
    QDataStream out(&file);
    out << format << title << int(snapshot.layers.size()) << snapshot.current;
    for (const Layer &layer : snapshot.layers)
        out << layer.visible << layer.pixels << layer.surface.pack();
    out << quint8(snapshot.paper);
    if (out.status() != QDataStream::Ok || !file.commit())
        return false;
    // Compose directly at thumbnail size, avoiding a second full-size canvas.
    const auto size = snapshot.layers.first().pixels.size().scaled(280, 280, Qt::KeepAspectRatio);
    QImage thumbnail(size.expandedTo(QSize(1, 1)), QImage::Format_ARGB32_Premultiplied);
    thumbnail.fill(Qt::white);
    QPainter painter(&thumbnail);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for (const auto &layer : snapshot.layers)
        if (layer.visible)
            painter.drawImage(thumbnail.rect(), layer.pixels);
    painter.end();
    thumbnail.save(path + ".png");
    return true;
}
void Canvas::saveInBackground()
{
    if (!dirty || penDown || id.isEmpty())
        return;
    if (writing) {
        autosave.start(300);
        return;
    }
    // Copy-on-write images and tile pointers keep the snapshot stable
    // while the next stroke is drawn. There is only one writer per document.
    writing = true;
    dirty = false;
    writer.setFuture(QtConcurrent::run(&Canvas::writeDocument, doc, dir + id, name));
}
void Canvas::saved()
{
    if (!writing || !writer.isFinished())
        return;
    writing = false;
    if (writer.result())
        emit galleryChanged();
    else {
        dirty = true;
        emit message("Kaydedilemedi. Depolama alanını kontrol edin.");
    }
}
bool Canvas::save()
{
    autosave.stop();
    if (writing) {
        writer.waitForFinished();
        saved();
    }
    if (!dirty || id.isEmpty())
        return true;
    if (penDown)
        return false;
    if (writeDocument(doc, dir + id, name)) {
        dirty = false;
        emit galleryChanged();
        return true;
    }
    emit message("Kaydedilemedi. Depolama alanını kontrol edin.");
    return false;
}
bool Canvas::closeDocument()
{
    finish();
    if (!save())
        return false;
    ++generation;
    drying.stop();
    doc = {};
    before = {};
    undoStack.clear();
    redoStack.clear();
    id.clear();
    name.clear();
    emit changed();
    return true;
}
void Canvas::exportPng(const QUrl &url)
{
    if (!layerCount())
        return;
    const bool ok = flattened().save(fileName(url), "PNG");
    emit message(ok ? "PNG kaydedildi." : "PNG kaydedilemedi.");
}

void Canvas::checkpoint()
{
    ++generation;
    drying.stop();
    for (auto &layer : doc.layers)
        layer.surface.snapshot();
    before = doc;
}
void Canvas::commit()
{
    redoStack.clear();
    undoStack.append(std::move(before));
    const qint64 cost = qint64(sheet().width()) * sheet().height() * 4;
    const int limit = qBound(1, int(budget() / std::max(qint64(1), cost)) - layerCount(), 32);
    while (undoStack.size() > limit)
        undoStack.removeFirst();
    dirty = true;
    autosave.start(900);
    schedule();
    emit changed();
}
void Canvas::undo()
{
    if (!canUndo() || penDown)
        return;
    ++generation;
    redoStack.append(std::move(doc));
    doc = undoStack.takeLast();
    dirty = true;
    autosave.start(500);
    schedule();
    update();
    emit changed();
}
void Canvas::redo()
{
    if (!canRedo() || penDown)
        return;
    ++generation;
    undoStack.append(std::move(doc));
    doc = redoStack.takeLast();
    dirty = true;
    autosave.start(500);
    schedule();
    update();
    emit changed();
}
void Canvas::addLayer()
{
    if (penDown || !layerCount())
        return;
    if (layerCount() >= 24 || (layerCount() + 1) * doc.layers.first().pixels.sizeInBytes() > budget()) {
        emit message("Bu tuval için katman sınırına ulaşıldı.");
        return;
    }
    QImage image(sheet(), QImage::Format_ARGB32);
    if (image.isNull())
        return;
    image.fill(Qt::transparent);
    checkpoint();
    doc.layers.insert(++doc.current, Layer { image, {}, true });
    commit();
}
void Canvas::removeLayer()
{
    if (penDown || layerCount() < 2)
        return;
    checkpoint();
    doc.layers.removeAt(doc.current);
    doc.current = std::min(doc.current, layerCount() - 1);
    commit();
    update();
}
void Canvas::selectLayer(int i)
{
    if (i < 0 || i >= layerCount() || penDown)
        return;
    doc.current = i;
    dirty = true;
    emit changed();
}
void Canvas::toggleLayer(int i)
{
    if (i < 0 || i >= layerCount() || penDown)
        return;
    checkpoint();
    doc.layers[i].visible = !doc.layers[i].visible;
    commit();
    update();
}
bool Canvas::visibleLayer(int i) const
{
    return i >= 0 && i < layerCount() && doc.layers[i].visible;
}
void Canvas::schedule()
{
    if (suspended || penDown || evolving)
        return;
    for (const auto &layer : std::as_const(doc.layers)) {
        if (!layer.surface.active.isEmpty()) {
            drying.start(quality() == "Ekonomik" ? 115 : 65);
            return;
        }
    }
}
void Canvas::evolve()
{
    if (penDown || suspended || evolving)
        return;
    runningGeneration = generation;
    // Acquire the implicit-sharing snapshot here. Border reads, scheduling
    // adjacent tiles and all the simulation work happen off the input thread.
    evolving = true;
    job.setFuture(QtConcurrent::run([snapshot = doc] {
        QList<Step> steps;
        for (int i = 0; i < snapshot.layers.size(); ++i) {
            const auto &layer = snapshot.layers.at(i);
            if (layer.surface.active.isEmpty())
                continue;
            const auto keys = layer.surface.simulationTiles();
            const auto bounds = layer.pixels.rect();
            Step step { i, {} };
            step.frames.reserve(keys.size());
            for (auto key : keys) {
                const QRect rect(key, QSize(N, N));
                if (!rect.intersects(bounds))
                    continue;
                RL::Frame frame;
                frame.origin = key;
                frame.halo = layer.pixels.copy(rect.adjusted(-1, -1, 1, 1));
                RL::evolve(frame, layer.surface.tiles, bounds, snapshot.paper);
                frame.halo = {};
                if (!frame.changed)
                    frame.result = {};
                step.frames.append(std::move(frame));
            }
            steps.append(std::move(step));
        }
        return steps;
    }));
}
void Canvas::apply()
{
    evolving = false;
    const auto steps = job.future().takeResult();
    if (runningGeneration == generation && !penDown && !suspended) {
        for (const auto &step : steps) {
            auto &layer = doc.layers[step.layer];
            auto &surface = layer.surface;
            surface.active.clear();
            QRect dirtyRect;
            QPainter painter;
            for (const auto &frame : step.frames) {
                if (frame.wet)
                    surface.active.insert(frame.origin);
                if (frame.wet || frame.relief)
                    surface.tiles.insert(frame.origin, frame.next);
                else
                    surface.tiles.remove(frame.origin);
                if (!frame.changed)
                    continue;
                if (!painter.isActive()) {
                    painter.begin(&layer.pixels);
                    painter.setCompositionMode(QPainter::CompositionMode_Source);
                }
                painter.drawImage(frame.origin, frame.result);
                dirtyRect |= QRect(frame.origin, QSize(N, N));
            }
            if (!dirtyRect.isEmpty())
                refresh(dirtyRect);
            dirty = true;
        }
    }
    schedule();
    // Save at stroke end and once more when the last wet tile dries.
    if (dirty && !penDown && !drying.isActive() && !autosave.isActive())
        autosave.start(900);
}
QTransform Canvas::view() const
{
    QTransform t;
    if (!layerCount())
        return t;
    const qreal scale = zoom * std::min(width() / sheet().width(), height() / sheet().height());
    t.translate(width() / 2 + pan.x(), height() / 2 + pan.y());
    t.rotate(rotationAngle);
    t.scale(scale, scale);
    t.translate(-sheet().width() / 2., -sheet().height() / 2.);
    return t;
}
void Canvas::fit()
{
    pan = {};
    zoom = 1;
    rotationAngle = 0;
    update();
}
void Canvas::geometryChange(const QRectF &now, const QRectF &old)
{
    QQuickPaintedItem::geometryChange(now, old);
    if (now.size() != old.size()) {
        if (penDown)
            finish();
        if (!old.size().isEmpty()) {
            pan.rx() *= now.width() / old.width();
            pan.ry() *= now.height() / old.height();
        }
        emit marginsChanged();
        update();
    }
}
void Canvas::paint(QPainter *p)
{
    p->fillRect(boundingRect(), QColor("#505054"));
    if (!layerCount())
        return;
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    p->setWorldTransform(view(), true);
    p->fillRect(QRect(QPoint(), sheet()), Qt::white);
    for (const Layer &layer : std::as_const(doc.layers))
        if (layer.visible)
            p->drawImage(0, 0, layer.pixels);
}
void Canvas::refresh(QRect rect)
{
    const auto region
        = view().mapRect(rect).adjusted(-3, -3, 3, 3).intersected(boundingRect().toAlignedRect());
    if (!region.isEmpty())
        update(region);
}
QRect Canvas::paintDab(Point point)
{
    Layer &layer = doc.layers[doc.current];
    const float radius = brush.diameter * (.12f + .88f * std::sqrt(point.force)) * .5f;
    const bool round = brush.shape == 0 || brush.shape == 4;
    const auto flex = std::max(tool.flex.manhattanLength(), point.tilt.manhattanLength() * radius * .24);
    const int half = qCeil(radius * (round ? 1.12 : 1.6) + flex + 1 / brush.aspect) + 2;
    const QRect rect = QRect(point.pos.toPoint() - QPoint(half, half), QSize(half * 2 + 1, half * 2 + 1))
                           .intersected(layer.pixels.rect());
    if (rect.isEmpty() || point.force <= 0)
        return {};
    layer.surface.dab(brush, tool, point.pos, point.force, point.tilt, ink.rgb(), layer.pixels,
        rect.topLeft(), opacity, eraser, true, rect);
    return rect;
}
void Canvas::begin(Point point)
{
    if (!layerCount() || penDown || !doc.layers.at(doc.current).visible)
        return;
    point.pos = view().inverted().map(point.pos);
    if (!QRectF(QPointF(), sheet()).contains(point.pos))
        return;
    checkpoint();
    penDown = true;
    frameTimer.invalidate();
    tool = {};
    brush.mixing = mixEnabled;
    brush.paper = doc.paper;
    last = cursor = point;
    toNext = RL::spacing(brush, point.force, 1);
    firstImprint = paintDab(point);
    refresh(firstImprint);
    emit changed();
}
QRect Canvas::strokeTo(Point end)
{
    const QPointF delta = end.pos - cursor.pos;
    const qreal length = std::hypot(delta.x(), delta.y());
    QRect changedArea;
    // Keep the spacing phase across input events and curve subdivisions.
    if (length > .0001) {
        while (toNext <= length) {
            const float t = float(toNext / length);
            const float force = std::lerp(cursor.force, end.force, t);
            changedArea |= paintDab({ cursor.pos + delta * t, force, cursor.tilt * (1 - t) + end.tilt * t });
            toNext += RL::spacing(brush, force, 1);
        }
        toNext -= length;
    }
    cursor = end;
    return changedArea;
}
void Canvas::move(Point point)
{
    if (!penDown)
        return;
    const auto transform = view();
    point.pos = transform.inverted().map(point.pos);
    const QPointF delta = point.pos - last.pos;
    const qreal length = std::hypot(delta.x(), delta.y());
    if (length < .01)
        return;
    QRect changedArea;
    if (!firstImprint.isEmpty()) {
        // A tap shows up immediately. Once motion establishes the tangent,
        // align that first contact too, avoiding the sideways shape at the cap.
        if (brush.shape != 3 && std::abs(delta.y()) > .01) {
            auto &layer = doc.layers[doc.current];
            const auto &original = before.layers.at(doc.current);
            layer.surface = original.surface;
            QPainter painter(&layer.pixels);
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            painter.drawImage(firstImprint, original.pixels, firstImprint);
            painter.end();
            tool = {};
            tool.heading = std::atan2(delta.y(), delta.x());
            tool.oriented = true;
            changedArea = firstImprint | paintDab(last);
        }
        firstImprint = {};
    }
    // Round the junction with a quadratic tangent to both input segments.
    // Leave at most two screen pixels for the next sample, and flush on lift.
    const auto lerp = [](Point a, Point b, float t) {
        return Point { a.pos + (b.pos - a.pos) * t, std::lerp(a.force, b.force, t),
            a.tilt + (b.tilt - a.tilt) * t };
    };
    const auto scale = std::hypot(transform.m11(), transform.m12());
    const float fraction = std::min(.5, 2. / std::max(.001, length * scale));
    const Point entry = cursor, exit = lerp(last, point, fraction);
    const QPointF incoming = last.pos - entry.pos;
    if (QPointF::dotProduct(incoming, delta) > 0) {
        for (float t : { .25f, .5f, .75f, 1.f })
            changedArea |= strokeTo(lerp(lerp(entry, last, t), lerp(last, exit, t), t));
    } else {
        // A sharp reversal is intentional. Don't cut across the tip.
        changedArea |= strokeTo(last);
    }
    changedArea |= strokeTo(lerp(last, point, 1 - fraction));
    if (!changedArea.isEmpty())
        refresh(changedArea);
    last = point;
}
void Canvas::finish(bool cancel)
{
    if (!penDown)
        return;
    if (!cancel) {
        QRect changedArea = strokeTo(last);
        if (tool.down && (tool.last - last.pos).manhattanLength() > .12)
            changedArea |= paintDab(last);
        if (!changedArea.isEmpty())
            refresh(changedArea);
    }
    penDown = false;
    if (cancel) {
        doc = std::move(before);
        schedule();
        update();
        if (dirty)
            autosave.start(900);
        emit changed();
    } else
        commit();
}

void Canvas::touchEvent(QTouchEvent *event)
{
    event->accept();
    if (event->type() == QEvent::TouchCancel) {
        if (!stylus)
            finish(true);
        finger = -1;
        navigating = ignoreTouches = false;
        return;
    }
    QList<QEventPoint> points;
    for (const auto &point : event->points()) {
        if (point.state() == QEventPoint::Released)
            continue;
        // Large contact ellipses are reported on devices with palm detection.
        const auto size = point.ellipseDiameters();
        if (size.isValid() && std::min(size.width(), size.height()) > 48)
            ignoreTouches = true;
        points.append(point);
    }
    if (stylus || ignoreTouches) {
        if (!stylus && finger >= 0)
            finish(true);
        finger = -1;
        ignoreTouches = !points.empty();
        navigating = false;
        return;
    }
    if (points.empty()) {
        if (finger >= 0) {
            for (const auto &p : event->points())
                if (p.id() == finger)
                    move({ p.position(), last.force, last.tilt });
            finish();
        }
        finger = -1;
        navigating = false;
        return;
    }
    if (points.size() >= 2) {
        // Even if one finger arrived a frame earlier, a gesture owns the
        // complete sequence. Roll back both pixels and fluid state.
        if (finger >= 0)
            finish(true);
        finger = -1;
        const QPointF a = points[0].position(), b = points[1].position();
        const QPointF mid = (a + b) * .5, vec = b - a;
        if (navigating && lastVector.manhattanLength() > 5 && vec.manhattanLength() > 5) {
            const QPointF anchor = view().inverted().map(lastMid);
            zoom = qBound(
                .1, zoom * std::hypot(vec.x(), vec.y()) / std::hypot(lastVector.x(), lastVector.y()), 48.);
            rotationAngle += qRadiansToDegrees(
                std::atan2(vec.y(), vec.x()) - std::atan2(lastVector.y(), lastVector.x()));
            pan += mid - view().map(anchor);
            update();
        }
        navigating = true;
        lastMid = mid;
        lastVector = vec;
    } else if (navigating) {
        ignoreTouches = true;
    } else {
        const auto &p = points.first();
        const bool pressure = event->pointingDevice()->hasCapability(QInputDevice::Capability::Pressure);
        Point sample { p.position(), pressure && p.pressure() > 0 ? float(p.pressure()) : 1.f, {} };
        if (p.state() == QEventPoint::Pressed) {
            finger = p.id();
            begin(sample);
        } else if (p.id() == finger)
            move(sample);
    }
}
void Canvas::touchUngrabEvent()
{
    if (!stylus)
        finish(true);
    finger = -1;
    navigating = ignoreTouches = false;
}
void Canvas::mousePressEvent(QMouseEvent *e)
{
    if (!stylus && finger < 0 && e->source() == Qt::MouseEventNotSynthesized)
        begin({ e->position(), 1, {} });
}
void Canvas::mouseMoveEvent(QMouseEvent *e)
{
    if (!stylus && finger < 0 && e->source() == Qt::MouseEventNotSynthesized)
        move({ e->position(), 1, {} });
}
void Canvas::mouseReleaseEvent(QMouseEvent *e)
{
    if (!stylus && finger < 0 && e->source() == Qt::MouseEventNotSynthesized) {
        move({ e->position(), 1, {} });
        finish();
    }
}
void Canvas::mouseUngrabEvent()
{
    if (!stylus && finger < 0)
        finish(true);
}
bool Canvas::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != observed || !isVisible() || !isEnabled() || !layerCount())
        return false;
    if (event->type() != QEvent::TabletPress && event->type() != QEvent::TabletMove
        && event->type() != QEvent::TabletRelease)
        return false;
    auto *e = static_cast<QTabletEvent *>(event);
    const bool pressure = e->pointingDevice()->hasCapability(QInputDevice::Capability::Pressure);
    Point sample { mapFromScene(e->position()), pressure ? float(qBound(0., e->pressure(), 1.)) : 1.f,
        QPointF(e->xTilt() / 60., e->yTilt() / 60.) };
#ifdef Q_OS_ANDROID
    if (sample.tilt.isNull()) {
        const auto axes = QJniObject::callStaticMethod<jint>(
            "org/rldraw/mobile/DrawActivity", "tiltAt", "(J)I", jlong(e->timestamp()));
        sample.tilt = QPointF(qint16(axes >> 16) / 6000., qint16(axes) / 6000.);
    }
#endif
    if (e->type() == QEvent::TabletPress) {
        if (!contains(sample.pos))
            return false;
        // Let Qt synthesize a click on the floating "show tools" button.
        const QPointF pos = mapToItem(parentItem(), sample.pos);
        auto *top = parentItem()->childAt(pos.x(), pos.y());
        if (top && top != this && top->isEnabled())
            return false;
        if (finger >= 0) {
            finish(true);
            ignoreTouches = true;
            finger = -1;
        }
        stylus = true;
        begin(sample);
    } else if (!stylus)
        return false;
    else if (e->type() == QEvent::TabletMove)
        move(sample);
    else {
        if (penDown)
            move({ sample.pos, last.force, sample.tilt });
        finish();
        stylus = false;
    }
    event->accept();
    return true;
}
