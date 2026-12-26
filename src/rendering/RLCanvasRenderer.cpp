// SPDX-License-Identifier: GPL-3.0-only
#include "RLCanvasRenderer.h"

bool RLCanvasRenderer::initialize(QSize size)
{
    if (!initializeOpenGLFunctions())
        return false;
    program = std::make_unique<QOpenGLShaderProgram>();
    const char *vertex = R"(#version 330 core
        uniform vec4 sheet;
        out vec2 uv;
        void main() {
            uv = vec2(gl_VertexID & 1, gl_VertexID >> 1);
            vec2 pos = sheet.xy + uv * sheet.zw;
            gl_Position = vec4(pos.x * 2.0 - 1.0, 1.0 - 2.0 * pos.y, 0.0, 1.0);
        })";
    const char *fragment = R"(#version 330 core
        in vec2 uv;
        out vec4 pixel;
        uniform sampler2D canvas;
        void main() {
            vec4 ink = texture(canvas, uv);
            pixel = vec4(mix(vec3(1.0), ink.rgb, ink.a), 1.0);
        })";
    if (!program->addShaderFromSourceCode(QOpenGLShader::Vertex, vertex)
        || !program->addShaderFromSourceCode(QOpenGLShader::Fragment, fragment) || !program->link())
        return false;
    glGenVertexArrays(1, &vao);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(
        GL_TEXTURE_2D, 0, GL_RGBA8, size.width(), size.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    return glGetError() == GL_NO_ERROR;
}

void RLCanvasRenderer::release()
{
    if (texture)
        glDeleteTextures(1, &texture);
    if (vao)
        glDeleteVertexArrays(1, &vao);
    texture = vao = 0;
    program.reset();
}

void RLCanvasRenderer::upload(QPoint offset, const QImage &pixels)
{
    const auto data = pixels.convertToFormat(QImage::Format_RGBA8888);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, offset.x(), offset.y(), data.width(), data.height(), GL_RGBA,
        GL_UNSIGNED_BYTE, data.constBits());
}

void RLCanvasRenderer::draw(QSize viewport, QRectF sheet)
{
    glClearColor(.104f, .112f, .131f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    program->bind();
    program->setUniformValue("sheet",
        QVector4D(sheet.x() / viewport.width(), sheet.y() / viewport.height(),
            sheet.width() / viewport.width(), sheet.height() / viewport.height()));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
    program->release();
}
