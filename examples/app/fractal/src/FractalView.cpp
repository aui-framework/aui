/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

//
// Created by alex2772 on 12/9/20.
//

#include "FractalView.h"
#include "AUI/Render/ACanvas.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <AUI/GL/Loader.h>
#include <AUI/Logging/ALogger.h>
#include <AUI/Render/ARender/IRendererBackend.h>
#include <glm/gtc/type_ptr.hpp>

namespace {
GLuint compileShader(GLenum type, const std::string& source) {
    const GLuint shader = glCreateShader(type);
    const char* data = source.c_str();
    glShaderSource(shader, 1, &data, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] {};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        aui::logger().err("FractalView") << "shader: " << log;
    }
    return shader;
}
}   // namespace

FractalView::FractalView() : mTransform(1.f) {
    setExpanding();
}

FractalView::~FractalView() {
    if (!mProgram) {
        return;
    }
    glDeleteProgram(mProgram);
    glDeleteTextures(1, &mTexture);
    glDeleteBuffers(1, &mVertexBuffer);
    glDeleteVertexArrays(1, &mVertexArray);
}

// GL objects are created on the first draw: the constructor may run before there is a GL context
void FractalView::initGl() {
    // the version depends on the context: OpenGL or OpenGL ES
    const std::string prefix =
        gl::isES() ? "#version 300 es\nprecision highp float;\nprecision highp int;\n" : "#version 330 core\n";
    const GLuint vertex = compileShader(GL_VERTEX_SHADER, prefix + R"(
in vec2 pos;
in vec2 uv;
out vec2 pass_uv;
uniform float ratio;
uniform mat4 SL_uniform_transform;

void main() {
    gl_Position = SL_uniform_transform * vec4(pos, 0.0, 1.0);
    pass_uv = (uv - 0.5) * 2.0;
    pass_uv.x *= ratio;
}
)");
    const GLuint fragment = compileShader(GL_FRAGMENT_SHADER, prefix + R"(
in vec2 pass_uv;

#define product(a) vec2(a.x*a.x-a.y*a.y, 2.0*a.x*a.y)

uniform int iterations;
uniform mat4 tr;
uniform sampler2D tex;

out vec4 color;

void main() {
    vec2 tmp_pass_uv = (tr * vec4(pass_uv, 0.0, 1.0)).xy;
    vec2 v = vec2(0, 0);
    int i = 0;
    for (; i < iterations; ++i) {
        v = product(v) + tmp_pass_uv;
        if (dot(v, v) > 4.0) {
            break;
        }
    }
    if (i == iterations) {
        color = vec4(0, 0, 0, 1);
    } else {
        float theta = float(i) / float(iterations);
        color = texture(tex, vec2(theta, 0));
    }
}
)");
    mProgram = glCreateProgram();
    glAttachShader(mProgram, vertex);
    glAttachShader(mProgram, fragment);
    glBindAttribLocation(mProgram, 0, "pos");
    glBindAttribLocation(mProgram, 1, "uv");
    glLinkProgram(mProgram);
    glDeleteShader(vertex);
    glDeleteShader(fragment);

    glUseProgram(mProgram);
    glUniform1i(glGetUniformLocation(mProgram, "tex"), 0);
    mUniformTr = glGetUniformLocation(mProgram, "tr");
    mUniformRatio = glGetUniformLocation(mProgram, "ratio");
    mUniformIterations = glGetUniformLocation(mProgram, "iterations");
    mUniformTransform = glGetUniformLocation(mProgram, "SL_uniform_transform");

    glGenVertexArrays(1, &mVertexArray);
    glGenBuffers(1, &mVertexBuffer);

    // the color scheme: one row of pixels
    auto image = AImage::fromUrl(":img/color_scheme_wikipedia.png")->convert(APixelFormat::R8G8B8A8_UNORM);
    glGenTextures(1, &mTexture);
    glBindTexture(GL_TEXTURE_2D, mTexture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, GLsizei(image.width()), GLsizei(image.height()), 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, image.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void FractalView::render(ARenderContext context) {
    AView::render(context);

    if (getSize().x <= 0 || getSize().y <= 0) return;

    const auto projection = context.backend.getProjectionMatrix();
    context.canvas.enqueueGlCallback([this, projection](const glm::mat4& transform) {
        if (!mProgram) {
            initGl();
        }
        glUseProgram(mProgram);
        glUniformMatrix4fv(mUniformTr, 1, GL_FALSE, glm::value_ptr(mTransform));
        glUniform1f(mUniformRatio, mAspectRatio);
        glUniform1i(mUniformIterations, int(mIterations));
        const glm::mat4 clip = projection * transform;
        glUniformMatrix4fv(mUniformTransform, 1, GL_FALSE, glm::value_ptr(clip));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, mTexture);

        // interleaved: position, uv
        const auto size = glm::vec2(getSize());
        const glm::vec2 vertices[] = {
            { 0, 0 }, { 0, 1 }, { size.x, 0 }, { 1, 1 }, { 0, size.y }, { 0, 0 }, size, { 1, 0 },
        };
        glBindVertexArray(mVertexArray);
        glBindBuffer(GL_ARRAY_BUFFER, mVertexBuffer);
        glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STREAM_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(glm::vec2), nullptr);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(
            1, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(glm::vec2), reinterpret_cast<const void*>(sizeof(glm::vec2)));
        glDisable(GL_BLEND);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray(0);
    });
}

void FractalView::onLayout(glm::ivec2 size) {
    AView::onLayout(size);
    mAspectRatio = float(size.x) / float(size.y);
}

void FractalView::setIterations(unsigned it) {
    mIterations = it;
    redraw();
}

void FractalView::onScroll(const AScrollEvent& event) {
    AView::onScroll(event);
    auto projectedPos = (glm::dvec2(event.origin) / glm::dvec2(getSize()) - glm::dvec2(0.5)) * 2.0;
    projectedPos.x *= mAspectRatio;
    mTransform = glm::translate(mTransform, glm::vec3 { projectedPos, 0.0 });
    mTransform = glm::scale(mTransform, glm::vec3(1.0 - event.delta.y / 1000.0));
    mTransform = glm::translate(mTransform, -glm::vec3 { projectedPos, 0.0 });

    handleMatrixUpdated();

    redraw();
}

void FractalView::reset() {
    mTransform = glm::dmat4(1.0);
    handleMatrixUpdated();
    redraw();
}

void FractalView::handleMatrixUpdated() {
    emit centerPosChanged(getPlotPosition(), getPlotScale());
}

/// [key_handling]
void FractalView::onKeyDown(AInput::Key key) {
    AView::onKeyDown(key);
    onKeyRepeat(key);
}

void FractalView::onKeyRepeat(AInput::Key key) {
    AView::onKeyRepeat(key);
    constexpr float SPEED = 0.2f;
    switch (key) {
        case AInput::UP:
            mTransform = glm::translate(mTransform, { 0, -SPEED, 0 });
            break;
        case AInput::DOWN:
            mTransform = glm::translate(mTransform, { 0, SPEED, 0 });
            break;
        case AInput::LEFT:
            mTransform = glm::translate(mTransform, { -SPEED, 0, 0 });
            break;
        case AInput::RIGHT:
            mTransform = glm::translate(mTransform, { SPEED, 0, 0 });
            break;
        case AInput::PAGEDOWN:
            mTransform = glm::scale(mTransform, glm::vec3 { 0.99 });
            break;
        case AInput::PAGEUP:
            mTransform = glm::scale(mTransform, glm::vec3 { 1.01 });
            break;

        default:
            return;
    }
    handleMatrixUpdated();
}
/// [key_handling]

glm::dvec2 FractalView::getPlotPosition() const { return glm::dvec2(mTransform[3]); }

double FractalView::getPlotScale() const { return mTransform[0][0]; }

void FractalView::setPlotPositionAndScale(glm::dvec2 position, double scale) {
    mTransform = glm::dmat4(scale);
    mTransform[3] = glm::dvec4 { position, 0, 1 };
    handleMatrixUpdated();
}
