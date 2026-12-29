// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QQuickPaintedItem>
#include <QThreadPool>
#include <QTimer>
#include <atomic>

// A sidecar records visible document pixels, never the screen or tool panels.
// Pending patches belong to one gesture and are discarded if it becomes a pinch.
class Recording
{
public:
    Recording();
    ~Recording();
    void open(const QString &path, QSize sheet);
    void close();
    void cancel();
    void append(QRect area, QImage pixels);
    void commit();
    bool flush();
    bool ready() const { return started; }
    bool due() const { return !clock.isValid() || clock.elapsed() >= 100; }
    QSize size() const { return extent; }
    bool busy() const { return queued.load() > 8 * 1024 * 1024; }

private:
    struct Patch {
        qint64 time;
        QRect area;
        QImage image;
    };
    QThreadPool pool;
    QElapsedTimer clock;
    QString path;
    QSize extent;
    QList<Patch> pending;
    qint64 last = 0;
    bool started = false;
    std::atomic_bool failed = false;
    std::atomic<qint64> queued = 0;
};

class Replay : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY stateChanged)
    Q_PROPERTY(bool finished READ finished NOTIFY stateChanged)
public:
    explicit Replay(QQuickItem *parent = nullptr);
    Q_INVOKABLE bool start(const QString &key);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void toggle();
    const QImage &frame() const { return image; }
    bool playing() const { return timer.isActive(); }
    bool finished() const { return duration > 0 && position >= duration && next < 0; }
    double progress() const { return duration ? double(position) / duration : 0; }
    void paint(QPainter *) override;
Q_SIGNALS:
    void stateChanged();
    void damaged();

private:
    QFile file;
    QImage image;
    QTimer timer;
    QElapsedTimer clock;
    qint64 duration = 0, position = 0, base = 0, next = -1;
    bool rewind();
    bool decode();
    void advance();
};
