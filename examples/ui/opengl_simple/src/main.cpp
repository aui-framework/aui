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

#include "AUI/GL/gl.h"
#include "AUI/GL/Loader.h"
#include "AUI/Platform/ARenderingContextOptions.h"

#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Util/UIBuildingHelpers.h>

using namespace ass;
using namespace declarative;

namespace {

struct State {
    AProperty<float> fps = 0;
};

class MyRenderer : public AView {
public:
    MyRenderer(_<State> state) : mState(std::move(state)) {}

    ~MyRenderer() override {
        if (mVertexBufferObject) {
            glDeleteBuffers(1, &mVertexBufferObject);
            mVertexBufferObject = 0;
        }
        if (mVertexArray) {
            glDeleteVertexArrays(1, &mVertexArray);
            mVertexArray = 0;
        }
        if (mProgram) {
            if (mShaderVertex)
                glDetachShader(mProgram, mShaderVertex);
            if (mShaderFragment)
                glDetachShader(mProgram, mShaderFragment);
            glDeleteProgram(mProgram);
            mProgram = 0;
        }
        if (mShaderVertex) {
            glDeleteShader(mShaderVertex);
            mShaderVertex = 0;
        }
        if (mShaderFragment) {
            glDeleteShader(mShaderFragment);
            mShaderFragment = 0;
        }
    }

    void cleanupAUIGLState() {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindVertexArray(0);
        glUseProgram(0);
    }

    // GL objects are created on the first draw: the constructor may run before there is a GL context (under GTK, the
    // context appears when the window is shown)
    void initGl() {
        // Simple passthrough shaders. The version depends on the context: OpenGL or OpenGL ES.
        const std::string version = gl::isES() ? "#version 300 es\nprecision mediump float;\n" : "#version 330 core\n";
        const std::string vsSrc = version +
            "in vec2 aPos;\n"
            "void main(){\n"
            "  gl_Position = vec4(aPos, 0.0, 1.0);\n"
            "}\n";
        const std::string fsSrc = version +
            "out vec4 color;\n"
            "void main(){\n"
            "  color = vec4(1.0, 0.4, 0.2, 1.0);\n"
            "}\n";

        // Compile vertex shader
        mShaderVertex = glCreateShader(GL_VERTEX_SHADER);
        const char* vsData = vsSrc.c_str();
        glShaderSource(mShaderVertex, 1, &vsData, nullptr);
        glCompileShader(mShaderVertex);

        // Compile fragment shader
        mShaderFragment = glCreateShader(GL_FRAGMENT_SHADER);
        const char* fsData = fsSrc.c_str();
        glShaderSource(mShaderFragment, 1, &fsData, nullptr);
        glCompileShader(mShaderFragment);

        // Link program
        mProgram = glCreateProgram();
        glAttachShader(mProgram, mShaderVertex);
        glAttachShader(mProgram, mShaderFragment);
        glBindAttribLocation(mProgram, 0, "aPos");
        glLinkProgram(mProgram);

        // Triangle vertices (clip space)
        const GLfloat verts[] = {
            -0.6f, -0.6f, 0.0f, 0.6f, 0.6f, -0.6f,
        };

        // Create VAO and VBO
        glGenVertexArrays(1, &mVertexArray);
        glGenBuffers(1, &mVertexBufferObject);
        glBindBuffer(GL_ARRAY_BUFFER, mVertexBufferObject);
        glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    void render(ARenderContext ctx) override {
        AView::render(ctx);

        ctx.canvas.enqueueGlCallback([this](const glm::mat4& transform) {
            cleanupAUIGLState();
            if (!mProgram) {
                initGl();
            }

            // Draw triangle
            glUseProgram(mProgram);
            glBindVertexArray(mVertexArray);
            glBindBuffer(GL_ARRAY_BUFFER, mVertexBufferObject);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(GLfloat), (const void*) 0);
            glDrawArrays(GL_TRIANGLES, 0, 3);

            cleanupAUIGLState();
        });

        // calculate fps
        auto now = std::chrono::high_resolution_clock::now();
        mState->fps = 1'000'000.f / std::chrono::duration_cast<std::chrono::microseconds>(now - mLastFrame).count();
        mLastFrame = now;

        // request redraw if you'd like to show animations
        redraw();
    }

private:
    _<State> mState;
    std::chrono::high_resolution_clock::time_point mLastFrame {};
    GLuint mProgram {};
    GLuint mShaderVertex {};
    GLuint mShaderFragment {};
    GLuint mVertexBufferObject {};
    GLuint mVertexArray {};
};
}   // namespace

AUI_ENTRY {
    // raw OpenGL needs an OpenGL device (no fallback)
    ARenderingContextOptions::set({
        .initializationOrder = {
            ARenderingContextOptions::Regfx { .api = ARenderingContextOptions::Regfx::Api::OPENGL },
        },
        .flags = ARenderContextFlags::NO_SMOOTH | ARenderContextFlags::NO_VSYNC,
    });

    auto window = _new<AWindow>("OpenGL Demo", 600_dp, 300_dp);
    auto state = _new<State>();
    window->setContents(
        Stacked {
          _new<MyRenderer>(state) AUI_OVERRIDE_STYLE { Expanding() },
          Horizontal::Expanding {
            Vertical {
              Vertical {
                Label { AUI_REACT(fmt::format("FPS: {:.1f}", *state->fps)) },
              } AUI_OVERRIDE_STYLE {
                    Padding(16_dp),
                    BackgroundSolid { AColor::WHITE.transparentize(0.5f) },
                    MinSize { 150_dp, {} },
                  },
            },
          },
        } AUI_OVERRIDE_STYLE { Padding(0) });
    window->show();
    return 0;
}
