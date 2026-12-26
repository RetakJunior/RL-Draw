// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "rendering/RLCanvasRenderer.h"
#include <QOpenGLWidget>

class RLCanvasController;
class RLCanvasWidget final : public QOpenGLWidget
{
    Q_OBJECT
public:
    explicit RLCanvasWidget(RLCanvasController &canvas, QWidget *parent = nullptr);
    ~RLCanvasWidget() override;
    QPointF imagePosition(QPointF widgetPoint) const;
    qreal zoom() const;
    void fit();
Q_SIGNALS:
    void zoomChanged(qreal zoom);
    void pressureChanged(qreal pressure);
    void graphicsError();

protected:
    void initializeGL() override;
    void paintGL() override;
    void resizeGL(int, int) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void tabletEvent(QTabletEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void keyReleaseEvent(QKeyEvent *) override;
    void focusOutEvent(QFocusEvent *) override;

private:
    void cleanup();
    void resetCursor();
    QRectF sheet() const;
    RLCanvasController &canvas;
    RLCanvasRenderer renderer;
    QRect dirty;
    QPointF pan, last;
    qreal scale = 1;
    bool fitted = true, space = false, panning = false, pen = false, ready = false;
};
