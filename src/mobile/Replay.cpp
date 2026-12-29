// SPDX-License-Identifier: GPL-3.0-only
#include "Replay.h"
#include <QDataStream>
#include <QGuiApplication>
#include <QPainter>
#include <QStandardPaths>
#include <QUuid>
#include <QtEndian>
#include <algorithm>
#include <cstring>
#include <utility>

namespace
{
constexpr quint32 magic = 0x524c5401;
constexpr int limit = 768;
constexpr int speed = 6;

bool readHeader(QFile &file, QSize &extent, qint64 &duration)
{
    QDataStream stream(&file);
    quint32 tag;
    stream >> tag >> extent;
    if (stream.status() != QDataStream::Ok || tag != magic || extent.isEmpty() || extent.width() > limit
        || extent.height() > limit || file.size() < 48)
        return false;
    const auto offset = file.pos();
    if (!file.seek(file.size() - 8))
        return false;
    stream >> duration;
    return stream.status() == QDataStream::Ok && duration >= 0 && duration < (1LL << 48) && file.seek(offset);
}
}

Recording::Recording()
{
    pool.setMaxThreadCount(1);
}
Recording::~Recording()
{
    close();
}
void Recording::open(const QString &target, QSize sheet)
{
    close();
    failed = false;
    path = target;
    extent = sheet;
    if (extent.width() > limit || extent.height() > limit)
        extent = extent.scaled(limit, limit, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
    QFile file(path);
    if (!file.exists())
        return;
    QSize stored;
    if (!file.open(QIODevice::ReadOnly) || !readHeader(file, stored, last) || extent != stored) {
        failed = true;
        return;
    }
    started = true;
}
void Recording::close()
{
    cancel();
    pool.waitForDone();
    started = false;
    last = 0;
    path.clear();
}
bool Recording::flush()
{
    pool.waitForDone();
    return !failed;
}
void Recording::cancel()
{
    for (const auto &patch : std::as_const(pending))
        queued -= patch.image.sizeInBytes();
    pending.clear();
    clock.invalidate();
}
void Recording::append(QRect area, QImage pixels)
{
    if (failed || path.isEmpty() || pixels.isNull())
        return;
    const qint64 delay = clock.isValid() ? std::clamp<qint64>(clock.elapsed(), 1, 1500) : 100;
    const qint64 time = pending.isEmpty() ? (started ? last + delay : 0) : pending.last().time + delay;
    queued += pixels.sizeInBytes();
    pending.append({ time, area, std::move(pixels) });
    clock.start();
}
void Recording::commit()
{
    if (pending.isEmpty())
        return;
    const bool first = !started;
    started = true;
    last = pending.last().time;
    auto patches = std::exchange(pending, {});
    pool.start([this, first, patches = std::move(patches)] {
        QFile file(path);
        if (!failed && !file.open(QIODevice::WriteOnly | QIODevice::Append))
            failed = true;
        QDataStream out(&file);
        if (first && !failed)
            out << magic << extent;
        for (const auto &patch : patches) {
            const auto bytes = patch.image.sizeInBytes();
            if (!failed) {
                const auto packed = qCompress(patch.image.constBits(), int(bytes), 1);
                // Repeat the timestamp so resuming a long recording is O(1).
                out << patch.time << patch.area << quint32(packed.size());
                out.writeRawData(packed.constData(), packed.size());
                out << patch.time;
                if (out.status() != QDataStream::Ok)
                    failed = true;
            }
            queued -= bytes;
        }
        if (!failed && !file.flush())
            failed = true;
    });
}

Replay::Replay(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    timer.setInterval(16);
    timer.setTimerType(Qt::PreciseTimer);
    connect(&timer, &QTimer::timeout, this, &Replay::advance);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](auto state) {
        if (state != Qt::ApplicationActive && playing())
            toggle();
    });
}
void Replay::stop()
{
    timer.stop();
    file.close();
    image = {};
    position = base = duration = 0;
    next = -1;
    update();
    Q_EMIT stateChanged();
}
bool Replay::start(const QString &key)
{
    stop();
    const QUuid uuid(key);
    if (uuid.isNull() || key != uuid.toString(QUuid::WithoutBraces))
        return false;
    file.setFileName(
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/projects/" + key + ".rlt");
    if (!file.open(QIODevice::ReadOnly) || !rewind()) {
        stop();
        return false;
    }
    toggle();
    return true;
}
bool Replay::rewind()
{
    QSize extent;
    if (!file.seek(0) || !readHeader(file, extent, duration) || duration <= 0)
        return false;
    position = base = 0;
    image = QImage(extent, QImage::Format_RGB32);
    image.fill(Qt::white);
    QDataStream in(&file);
    in >> next;
    if (next != 0 || !decode())
        return false;
    update();
    return true;
}
bool Replay::decode()
{
    QDataStream in(&file);
    QRect area;
    quint32 count;
    in >> area >> count;
    if (in.status() != QDataStream::Ok || area.isEmpty() || !image.rect().contains(area) || count < 5
        || count > limit * limit * 5 || file.bytesAvailable() < count + 8)
        return false;
    const auto packed = file.read(count);
    const auto bytes = area.width() * area.height() * 4;
    if (packed.size() != count || qFromBigEndian<quint32>(packed.constData()) != quint32(bytes))
        return false;
    const auto raw = qUncompress(packed);
    if (raw.size() != bytes)
        return false;
    qint64 stamp;
    in >> stamp;
    if (stamp != next)
        return false;
    for (int row = 0; row < area.height(); ++row)
        memcpy(image.scanLine(area.y() + row) + area.x() * 4, raw.constData() + row * area.width() * 4,
            area.width() * 4);
    if (file.atEnd()) {
        next = -1;
        return stamp == duration;
    }
    in >> next;
    return in.status() == QDataStream::Ok && next > stamp && next <= duration;
}
void Replay::toggle()
{
    if (!file.isOpen())
        return;
    if (playing()) {
        timer.stop();
    } else {
        if (finished() && !rewind()) {
            stop();
            Q_EMIT damaged();
            return;
        }
        base = position;
        clock.start();
        timer.start();
    }
    Q_EMIT stateChanged();
}
void Replay::advance()
{
    position = std::min(duration, base + speed * clock.elapsed());
    bool changed = false;
    QElapsedTimer slice;
    slice.start();
    while (next >= 0 && next <= position) {
        if (!decode()) {
            stop();
            Q_EMIT damaged();
            return;
        }
        changed = true;
        // A burst of compressed patches must not block navigation.
        if (slice.nsecsElapsed() >= 6000000)
            break;
    }
    if (changed)
        update();
    if (finished())
        timer.stop();
    Q_EMIT stateChanged();
}
void Replay::paint(QPainter *p)
{
    if (image.isNull())
        return;
    const auto target = image.size().scaled(boundingRect().size().toSize(), Qt::KeepAspectRatio);
    const QRectF rect(
        (width() - target.width()) / 2, (height() - target.height()) / 2, target.width(), target.height());
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    p->drawImage(rect, image);
}
