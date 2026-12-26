// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QImage>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <memory>

class RLCanvasRenderer : protected QOpenGLFunctions_3_3_Core
{
public:
    bool initialize(QSize size);
    void release();
    void upload(QPoint offset, const QImage &pixels);
    void draw(QSize viewport, QRectF sheet);

private:
    GLuint texture = 0, vao = 0;
    std::unique_ptr<QOpenGLShaderProgram> program;
};
