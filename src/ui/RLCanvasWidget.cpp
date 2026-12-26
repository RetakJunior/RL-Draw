// SPDX-License-Identifier: GPL-3.0-only
#include "RLCanvasWidget.h"
#include "bridge/RLCanvasController.h"
#include <QMouseEvent>
#include <QTabletEvent>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

RLCanvasWidget::RLCanvasWidget(RLCanvasController &c, QWidget *parent)
    : QOpenGLWidget(parent)
    , canvas(c)
{
    setFocusPolicy(Qt::StrongFocus);
    resetCursor();
    connect(&canvas, &RLCanvasController::updated, this, [this](QRect area) {
        dirty |= area.intersected(QRect(QPoint(), canvas.size()));
        update();
    });
}
RLCanvasWidget::~RLCanvasWidget()
{
    cleanup();
}
void RLCanvasWidget::cleanup()
{
    if (!context())
        return;
    disconnect(context(), nullptr, this, nullptr);
    makeCurrent();
    renderer.release();
    doneCurrent();
    ready = false;
}
void RLCanvasWidget::initializeGL()
{
    connect(context(), &QOpenGLContext::aboutToBeDestroyed, this, &RLCanvasWidget::cleanup);
    ready = renderer.initialize(canvas.size());
    if (!ready)
        Q_EMIT graphicsError();
    dirty = QRect(QPoint(), canvas.size());
}
void RLCanvasWidget::paintGL()
{
    if (!ready || size().isEmpty())
        return;
    if (!dirty.isEmpty()) {
        renderer.upload(dirty.topLeft(), canvas.projection(dirty));
        dirty = { };
    }
    renderer.draw(size(), sheet());
}
void RLCanvasWidget::resizeGL(int, int)
{
    if (fitted)
        fit();
}
void RLCanvasWidget::fit()
{
    fitted = true;
    pan = { };
    scale = std::max(
        .01, std::min((width() - 64.) / canvas.size().width(), (height() - 64.) / canvas.size().height()));
    Q_EMIT zoomChanged(scale);
    update();
}
qreal RLCanvasWidget::zoom() const
{
    return scale;
}
QRectF RLCanvasWidget::sheet() const
{
    QRectF result(QPointF(), QSizeF(canvas.size()) * scale);
    result.moveCenter(QPointF(width() * .5, height() * .5) + pan);
    return result;
}
QPointF RLCanvasWidget::imagePosition(QPointF p) const
{
    return (p - sheet().topLeft()) / scale;
}
void RLCanvasWidget::wheelEvent(QWheelEvent *e)
{
    if (canvas.drawing())
        return;
    const auto anchor = imagePosition(e->position());
    const qreal delta = e->pixelDelta().isNull() ? e->angleDelta().y() / 120. : e->pixelDelta().y() / 60.;
    scale = std::clamp(scale * std::exp2(delta / 4.), .025, 32.);
    pan += e->position() - (sheet().topLeft() + anchor * scale);
    fitted = false;
    Q_EMIT zoomChanged(scale);
    update();
    e->accept();
}
void RLCanvasWidget::resetCursor()
{
    setCursor(panning ? Qt::ClosedHandCursor : (space ? Qt::OpenHandCursor : Qt::CrossCursor));
}
void RLCanvasWidget::mousePressEvent(QMouseEvent *e)
{
    if (pen || e->button() != Qt::LeftButton)
        return;
    setFocus();
    if (space) {
        panning = true;
        last = e->position();
        resetCursor();
    } else {
        canvas.beginStroke({ imagePosition(e->position()), 1, { }, e->timestamp() });
        if (canvas.drawing())
            Q_EMIT pressureChanged(1);
    }
}
void RLCanvasWidget::mouseMoveEvent(QMouseEvent *e)
{
    if (pen)
        return;
    if (panning) {
        pan += e->position() - last;
        last = e->position();
        fitted = false;
        update();
    } else if (canvas.drawing()) {
        canvas.appendStroke({ imagePosition(e->position()), 1, { }, e->timestamp() });
    }
}
void RLCanvasWidget::mouseReleaseEvent(QMouseEvent *e)
{
    if (pen || e->button() != Qt::LeftButton)
        return;
    if (canvas.drawing()) {
        canvas.appendStroke({ imagePosition(e->position()), 1, { }, e->timestamp() });
        canvas.endStroke();
    }
    panning = false;
    resetCursor();
    Q_EMIT pressureChanged(0);
}
void RLCanvasWidget::tabletEvent(QTabletEvent *e)
{
    e->accept(); // prevent synthetic mouse events for this pen stream
    const RLStrokeSample sample { imagePosition(e->position()), e->pressure(), { e->xTilt(), e->yTilt() },
        e->timestamp() };
    if (e->type() == QEvent::TabletPress) {
        setFocus();
        pen = true;
        if (space) {
            panning = true;
            last = e->position();
            resetCursor();
        } else {
            canvas.beginStroke(sample, e->pointerType() == QPointingDevice::PointerType::Eraser);
        }
    } else if (pen && e->type() == QEvent::TabletMove) {
        if (panning) {
            pan += e->position() - last;
            last = e->position();
            fitted = false;
            update();
        } else {
            canvas.appendStroke(sample);
        }
    } else if (pen && e->type() == QEvent::TabletRelease) {
        canvas.endStroke();
        pen = panning = false;
        resetCursor();
    }
    Q_EMIT pressureChanged(pen && canvas.drawing() ? sample.pressure : 0);
}
void RLCanvasWidget::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Space && !canvas.drawing()) {
        space = true;
        resetCursor();
    } else if (e->key() == Qt::Key_Escape) {
        canvas.cancelStroke();
        Q_EMIT pressureChanged(0);
    } else
        QOpenGLWidget::keyPressEvent(e);
}
void RLCanvasWidget::keyReleaseEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Space && !e->isAutoRepeat()) {
        space = false;
        resetCursor();
    } else
        QOpenGLWidget::keyReleaseEvent(e);
}
void RLCanvasWidget::focusOutEvent(QFocusEvent *e)
{
    canvas.endStroke();
    pen = space = panning = false;
    resetCursor();
    Q_EMIT pressureChanged(0);
    QOpenGLWidget::focusOutEvent(e);
}
