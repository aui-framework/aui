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


#include "RegfxFrameRenderer.h"

#include <AUI/Logging/ALogger.h>
#include <AUI/Util/kAUI.h>
#if defined(REGFX_GPU_OPENGL)
#include <AUI/GL/gl.h>
#include <AUI/GL/IOpenGLObserver.h>
#include <regfx/backend_gl.hpp>
#endif

static const ALogCategory LOG_TAG { "RegfxFrameRenderer" };

namespace {
// all windows share a backend (and thus the font atlases and mask textures)
_<RegfxBackend> sharedBackend(const _<RegfxRuntime>& runtime) {
    static _weak<RegfxBackend> weak;
    if (auto b = weak.lock(); b && b->runtime() == runtime) {
        return b;
    }
    auto b = _new<RegfxBackend>(runtime);
    weak = b;
    return b;
}
}   // namespace

RegfxFrameRenderer::RegfxFrameRenderer(_<RegfxRuntime> runtime)
  : mRuntime(std::move(runtime)), mBackend(sharedBackend(mRuntime)), mCanvas(*mBackend, mRuntime),
    mRenderer(mCanvas, *mBackend) {
    mPresentCanvas.setContext(&mRuntime->context());
#if defined(REGFX_GPU_OPENGL)
    const auto type = mRuntime->device().getBackendType();
    mGl = type == regfx::BackendType::OpenGL || type == regfx::BackendType::OpenGLES;
    if (mGl) {
        mCanvas.setGlCallbackRunner([this](const auto& callback, const glm::mat4& transform, auto clipBox) {
            if (mWindowTarget) {
                runGlCallback(mCanvas, *mWindowTarget, callback, transform, clipBox);
            }
        });
    }
#endif
}

RegfxFrameRenderer::~RegfxFrameRenderer() {
#if defined(REGFX_GPU_OPENGL)
    if (mGlFramebuffer) {
        glDeleteFramebuffers(1, &mGlFramebuffer);
    }
#endif
}

void RegfxFrameRenderer::runGlCallback(
    RegfxCanvas& canvas, RegfxTexture& target, const std::function<void(const glm::mat4& transform)>& callback,
    const glm::mat4& transform, std::optional<glm::vec4> clipBox) {
#if defined(REGFX_GPU_OPENGL)
    // everything drawn before the callback: the finished offscreen passes (the target may show them) and the part of
    // the canvas recorded so far
    auto commandBuffer = mRuntime->commandBuffer();
    commandBuffer->begin();
    mBackend->encodeOffscreen(*commandBuffer);
    canvas.flush(*commandBuffer);
    commandBuffer->end();
    // No waiting here: the callback draws with the same OpenGL context, and the commands of a context are executed
    // in order. And no endFrame(): the frame goes on after the callback, within the same slot of the transient
    // buffers.
    mRuntime->submit(std::move(commandBuffer));

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast): the device is made by this backend
    auto& device = static_cast<regfx::GLDevice&>(mRuntime->device());
    const GLuint texture = device.getNativeHandle(target.renderTarget().get());
    if (!texture) {
        aui::logger().warn(LOG_TAG) << "enqueueGlCallback: the target has no OpenGL handle";
        return;
    }
    GLint prevFramebuffer = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFramebuffer);
    if (!mGlFramebuffer) {
        glGenFramebuffers(1, &mGlFramebuffer);
        mGlFramebufferTexture = 0;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, mGlFramebuffer);
    if (mGlFramebufferTexture != texture) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        mGlFramebufferTexture = texture;
    }
    const auto size = target.getSize();
    glViewport(0, 0, GLsizei(size.x), GLsizei(size.y));

    // raw OpenGL of the callback (ASpineView) multiplies the transform by the projection of the backend, which maps the
    // pixels of the window otherwise
    const auto frameSize = mBackend->getViewportSize();
    mBackend->setFrameSize(size);
    AUI_DEFER { mBackend->setFrameSize(frameSize); };
    if (clipBox) {
        // the surface is stored bottom-up
        const GLint x1 = std::clamp(GLint(std::floor(clipBox->x)), 0, GLint(size.x));
        const GLint x2 = std::clamp(GLint(std::ceil(clipBox->z)), 0, GLint(size.x));
        const GLint y1 = std::clamp(GLint(std::floor(clipBox->y)), 0, GLint(size.y));
        const GLint y2 = std::clamp(GLint(std::ceil(clipBox->w)), 0, GLint(size.y));
        glEnable(GL_SCISSOR_TEST);
        glScissor(x1, GLint(size.y) - y2, std::max(0, x2 - x1), std::max(0, y2 - y1));
    } else {
        glDisable(GL_SCISSOR_TEST);
    }

    // regfx samples through sampler objects, which override the parameters of whatever texture the callback binds to
    // the unit (wrap, filtering, mipmaps). regfx forgets its GL state at the next submit, so they aren't bound back.
    static const GLint units = [] {
        GLint result = 0;
        glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &result);
        return result;
    }();
    for (GLint unit = 0; unit < units; ++unit) {
        glBindSampler(GLuint(unit), 0);
    }

    if (const auto status = glCheckFramebufferStatus(GL_FRAMEBUFFER); status != GL_FRAMEBUFFER_COMPLETE) {
        aui::logger().warn(LOG_TAG) << "enqueueGlCallback: incomplete framebuffer 0x" << AString::numberHex(int(status));
    }

    // the callback starts with no vertex array bound. regfx caches the attribute enables and divisors of its VAOs
    // (GL < 4.3), which stays valid only as long as nothing outside regfx changes them: a callback that touches the
    // attribute state before binding its own vertex array would otherwise do that to the VAO of regfx.
    glBindVertexArray(0);

    callback(transform);
    if (const auto error = glGetError(); error != GL_NO_ERROR) {
        aui::logger().warn(LOG_TAG) << "enqueueGlCallback: OpenGL error 0x" << AString::numberHex(int(error));
    }

    // what regfx doesn't set itself for each submit
    glBindVertexArray(0);
    glUseProgram(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBindFramebuffer(GL_FRAMEBUFFER, GLuint(prevFramebuffer));
#endif
}

void RegfxFrameRenderer::begin(glm::uvec2 size) {
    size = glm::max(size, glm::uvec2(1));
#if defined(REGFX_GPU_OPENGL)
    if (const auto& observer = gl::IOpenGLObserver::current(); mGl && observer) {
        observer->onFrameBegin(size);
    }
#endif
    if (!mWindowTarget || mWindowTarget->getSize() != size) {
        auto target = _new<RegfxTexture>(mRuntime, size, APixelFormat::R8G8B8A8_UNORM, TextureFilter::LINEAR);
        target->makeRenderTarget();
        mWindowTarget = std::move(target);
    }
    mBackend->setFrameSize(size);
    mCanvas.begin(mWindowTarget->renderTarget());
    mFrameOpen = true;
#if defined(REGFX_GPU_OPENGL)
    if (mGl) {
        mBackend->setOffscreenGlCallbackRunner(
            [this](RegfxCanvas& canvas, RegfxTexture& target, const auto& callback, const glm::mat4& transform,
                   auto clipBox) { runGlCallback(canvas, target, callback, transform, clipBox); });
    }
#endif
}

void RegfxFrameRenderer::end(const regfx::Arc<regfx::Texture>& target, bool flipY, bool overContent) {
    mFrameOpen = false;
    // the passes of this frame are recorded; the runner refers to this renderer and its OpenGL context
    mBackend->setOffscreenGlCallbackRunner(nullptr);
    auto commandBuffer = mRuntime->commandBuffer();
    commandBuffer->begin();
    mBackend->encodeOffscreen(*commandBuffer);
    mCanvas.encode(*commandBuffer);

    if (target && mWindowTarget) {
        const auto& desc = target->getDesc();
        mPresentCanvas.setSurface(target);
        if (flipY) {
            // the origin of an OpenGL default framebuffer is the bottom left corner
            mPresentCanvas.translate(0, float(desc.size.height));
            mPresentCanvas.scale(1, -1);
        }
        regfx::Paint paint;
        paint.blend_mode = overContent ? regfx::BlendMode::SrcOver : regfx::BlendMode::Src;
        mPresentCanvas.drawImageRect(
            mWindowTarget->image(),
            regfx::Rect::MakeXYWH(0, 0, float(desc.size.width), float(desc.size.height)), regfx::SamplingOptions::Linear(),
            &paint);
        mPresentCanvas.encodeCommands(commandBuffer.get());
        mPresentCanvas.reset();
    }
    commandBuffer->end();
    mRuntime->submit(std::move(commandBuffer));
    mRuntime->endFrame();
#if defined(REGFX_GPU_OPENGL)
    if (const auto& observer = gl::IOpenGLObserver::current(); mGl && observer) {
        observer->onFrameEnd();
    }
#endif
}

AImage RegfxFrameRenderer::screenshot() {
    if (!mWindowTarget) {
        return {};
    }
    // The read can land in the middle of a frame: the application may pump messages while drawing (i.e.,
    // engine::Window::onDrawWindow processes them between the GL callbacks of the scene and the composite). The
    // target then holds whatever was drawn so far (i.e., the scene over an incomplete UI), and the window of the
    // previous frame is long gone. Render what the canvas has recorded by now, like runGlCallback does, so the
    // readback is a complete picture. The frame goes on after this: the recorded ops are not lost (flush keeps the
    // canvas recording), and end() of this frame submits and composites as usual.
    if (mGl && mFrameOpen) {
        auto commandBuffer = mRuntime->commandBuffer();
        commandBuffer->begin();
        mBackend->encodeOffscreen(*commandBuffer);
        mCanvas.flush(*commandBuffer);
        commandBuffer->end();
        mRuntime->submit(std::move(commandBuffer));
    }
#if defined(REGFX_GPU_OPENGL)
    if (mGl) {
        // regfx can't read textures of an OpenGL device back
        return glReadback();
    }
#endif
    return mWindowTarget->readback();
}

#if defined(REGFX_GPU_OPENGL)
AImage RegfxFrameRenderer::glReadback() const {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast): the device is made by this backend
    auto& device = static_cast<regfx::GLDevice&>(mRuntime->device());
    const GLuint texture = device.getNativeHandle(mWindowTarget->renderTarget().get());
    if (!texture) {
        aui::logger().warn(LOG_TAG) << "window texture has no OpenGL handle";
        return {};
    }
    GLint prevFramebuffer = 0, prevPackBuffer = 0, prevAlignment = 4;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevFramebuffer);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &prevPackBuffer);
    glGetIntegerv(GL_PACK_ALIGNMENT, &prevAlignment);
    GLuint framebuffer = 0;
    glGenFramebuffers(1, &framebuffer);
    AUI_DEFER {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(prevFramebuffer));
        glBindBuffer(GL_PIXEL_PACK_BUFFER, GLuint(prevPackBuffer));
        glPixelStorei(GL_PACK_ALIGNMENT, prevAlignment);
        glDeleteFramebuffers(1, &framebuffer);
    };
    glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    if (const auto status = glCheckFramebufferStatus(GL_READ_FRAMEBUFFER); status != GL_FRAMEBUFFER_COMPLETE) {
        aui::logger().warn(LOG_TAG) << "screenshot: incomplete framebuffer 0x" << AString::numberHex(int(status));
        return {};
    }
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    const auto size = mWindowTarget->getSize();
    AByteBuffer data(std::size_t(size.x) * size.y * 4);
    glReadPixels(0, 0, GLsizei(size.x), GLsizei(size.y), GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    data.setSize(std::size_t(size.x) * size.y * 4);
    AImage result(std::move(data), size, APixelFormat::R8G8B8A8_UNORM);
    result.mirrorVertically();   // the surface is stored bottom-up
    return result;
}
#endif
