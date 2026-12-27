// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "Surface.h"
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QQuickPaintedItem>
#include <QSettings>
#include <QTimer>

class Canvas : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QStringList papers READ papers CONSTANT)
    Q_PROPERTY(int paper READ paper WRITE setPaper NOTIFY changed)
    Q_PROPERTY(bool mixing READ mixing WRITE setMixing NOTIFY changed)
    Q_PROPERTY(bool drawing READ drawing NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(int layerCount READ layerCount NOTIFY changed)
    Q_PROPERTY(int selected READ selected NOTIFY changed)
    Q_PROPERTY(QSize sheet READ sheet NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QStringList presets READ presets CONSTANT)
    Q_PROPERTY(QVariantList gallery READ gallery NOTIFY galleryChanged)
    Q_PROPERTY(QVariantMap insets READ insets NOTIFY marginsChanged)
    Q_PROPERTY(bool showFps READ showFps WRITE setShowFps NOTIFY fpsChanged)
    Q_PROPERTY(int fps READ fps NOTIFY fpsChanged)
    Q_PROPERTY(int qualityLevel READ qualityLevel NOTIFY changed)
    Q_PROPERTY(QString quality READ quality NOTIFY changed)
public:
    explicit Canvas(QQuickItem *parent = nullptr);
    ~Canvas() override;
    QStringList papers() const { return RL::paperNames(); }
    int paper() const { return int(layerCount() ? doc.paper : newPaper); }
    void setPaper(int index);
    bool mixing() const { return mixEnabled; }
    bool drawing() const { return penDown; }
    bool canUndo() const { return !undoStack.empty(); }
    bool canRedo() const { return !redoStack.empty(); }
    int layerCount() const { return doc.layers.size(); }
    int selected() const { return doc.current; }
    QSize sheet() const { return layerCount() ? doc.layers.first().pixels.size() : QSize(); }
    QString title() const { return name; }
    QStringList presets() const;
    QVariantList gallery() const;
    QVariantMap insets() const;
    bool showFps() const { return monitor; }
    int fps() const { return measuredFps; }
    void setShowFps(bool enabled);
    int qualityLevel() const { return level; }
    QString quality() const;
    void setMixing(bool);
    void paint(QPainter *) override;
    Q_INVOKABLE bool create(int width, int height, const QUrl &image = {});
    Q_INVOKABLE bool open(const QString &id);
    Q_INVOKABLE bool closeDocument();
    Q_INVOKABLE bool save();
    Q_INVOKABLE void exportPng(const QUrl &url);
    Q_INVOKABLE QVariantMap preset(int index) const;
    Q_INVOKABLE void configure(
        int preset, double width, double opacity, QColor color, bool erase, double water);
    Q_INVOKABLE void setQuality(int level);
    Q_INVOKABLE void fit();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void addLayer();
    Q_INVOKABLE void removeLayer();
    Q_INVOKABLE void selectLayer(int i);
    Q_INVOKABLE void toggleLayer(int i);
    Q_INVOKABLE bool visibleLayer(int i) const;
    Q_INVOKABLE QString notices() const;
signals:
    void changed();
    void galleryChanged();
    void marginsChanged();
    void fpsChanged();
    void message(QString text);

protected:
    void geometryChange(const QRectF &, const QRectF &) override;
    void touchEvent(QTouchEvent *) override;
    void touchUngrabEvent() override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseUngrabEvent() override;
    bool eventFilter(QObject *, QEvent *) override;

private:
    struct Layer {
        QImage pixels;
        RL::Surface surface;
        bool visible = true;
    };
    struct Document {
        QList<Layer> layers;
        int current = 0;
        RL::Paper paper = RL::Paper::ColdPress;
    };
    struct Step {
        int layer;
        QVector<RL::Frame> frames;
    };
    struct Point {
        QPointF pos;
        float force;
        QPointF tilt;
    };
    RL::Paper newPaper = RL::Paper::ColdPress;
    Document doc, before;
    QList<Document> undoStack, redoStack;
    RL::Recipe brush;
    RL::Tool tool;
    Point last, cursor;
    QRect firstImprint;
    qreal toNext = 0;
    QColor ink = Qt::black;
    float opacity = 1;
    bool mixEnabled = true, eraser = false, penDown = false, stylus = false, dirty = false;
    bool navigating = false, ignoreTouches = false, suspended = false, evolving = false;
    int finger = -1, generation = 0, runningGeneration = 0, level = 0;
    qreal zoom = 1, rotationAngle = 0;
    QPointF pan, lastMid, lastVector;
    QString dir, id, name;
    QTimer drying, autosave;
    QMetaObject::Connection frameConnection;
    QElapsedTimer frameTimer;
    int frames = 0, measuredFps = 0;
    bool monitor = false;
    void monitorFrames();
    QFutureWatcher<QList<Step>> job;
    QFutureWatcher<bool> writer;
    bool writing = false;
    static bool writeDocument(const Document &snapshot, const QString &path, const QString &title);
    void saveInBackground();
    void saved();
    QPointer<QQuickWindow> observed;
    QTransform view() const;
    QImage flattened() const;
    QRect paintDab(Point);
    QRect strokeTo(Point);
    void begin(Point);
    void move(Point);
    void finish(bool cancel = false);
    void preserve();
    void checkpoint();
    void commit();
    void evolve();
    void schedule();
    void apply();
    void refresh(QRect);
    int budget() const;
};
