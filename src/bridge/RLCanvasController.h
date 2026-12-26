// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "RLStrokeSample.h"
#include <QImage>
#include <QObject>
#include <QPainterPath>
#include <memory>

struct RLBrush {
    enum Tip { Round, Nib, Graphite, Wash, Spray, Star, Smudge, Blur, Bristle, Pixel };
    Tip tip = Round;
    int opacity=100, flow=100, hardness=92, spacing=14, texture=0, mix=0, smoothing=0;
    bool pressure=true;
    QString mode="normal";
};
struct RLLayer {
    QString name;
    QString mode="normal";
    int opacity=100;
    bool visible=true, locked=false, alphaLock=false, clip=false;
    QString group;
    QImage mask;
};

class RLCanvasController final : public QObject {
    Q_OBJECT
public:
    explicit RLCanvasController(QSize size = {2048,2048}, QObject *parent=nullptr);
    ~RLCanvasController() override;
    QSize size() const;
    QRect bounds() const { return {QPoint(), size()}; }
    int diameter() const;
    void setDiameter(int);
    QColor color() const;
    void setColor(QColor);
    void setEraser(bool);
    bool eraser() const;
    RLBrush &brush();
    bool drawing() const;
    bool canUndo() const;
    bool canRedo() const;
    bool modified() const;
    void beginStroke(RLStrokeSample sample, bool eraserEnd=false);
    void appendStroke(RLStrokeSample sample);
    void endStroke();
    void cancelStroke();
    void undo();
    void redo();
    QStringList history() const;
    int cursor() const;
    void seek(int step);
    QImage projection(QRect area) const;
    QImage layerPixels(QRect area) const;
    QImage pixels(int index) const;
    QImage thumbnail(int index,int edge) const;
    int count() const;
    int active() const;
    void activate(int index);
    RLLayer layer(int index) const;
    bool editable() const;
    void setLayer(int index,RLLayer info);
    void addLayer(QString name={},QImage pixels={});
    void removeLayer();
    void moveLayer(int target);
    void duplicate();
    void mergeDown();
    void folder();
    void maskFromSelection();
    void replace(QImage pixels, QString label,bool clip=true);
    QPainterPath selection() const;
    void select(QPainterPath path);
    QImage selectedPixels() const;
    void clearPixels();
    void filter(QString id);
    void flood(QPoint point, int tolerance, bool selectOnly);
    bool save(const QString &path);
    static RLCanvasController *open(const QString &path,QObject *parent=nullptr);
    void solo(int index);
    int soloIndex() const;
    void markSaved();
    static QStringList blendIds();
Q_SIGNALS:
    void updated(QRect area);
    void historyChanged();
    void layersChanged();
    void selectionChanged();
    void brushChanged();
private:
    void record(QString label);
    struct State;
    std::unique_ptr<State> d;
};
