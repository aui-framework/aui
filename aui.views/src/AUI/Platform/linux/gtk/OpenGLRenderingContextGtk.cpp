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
// Created by alex2772 on 5/2/25.
//

#include "OpenGLRenderingContextGtk.h"

#include <dlfcn.h>
#include <AUI/Platform/linux/IPlatformAbstraction.h>
#include <AUI/Platform/linux/gtk/epoxy_map.hpp>
#include "PlatformAbstractionGtk.h"
#include <AUI/GL/IOpenGLObserver.h>
#include <AUI/Util/kAUI.h>
#include "gtk_functions.h"

using namespace aui::gtk4_fake;

namespace aui::gtk4_fake {
extern void* handle;
}

GdkGLContext* OpenGLRenderingContextGtk::ourContext = nullptr;

namespace aui::epoxy_fake {
void* get_proc_address(const char* name) {
    auto it = AUI_EPOXY_MAP.find(name);
    if (it == AUI_EPOXY_MAP.end()) {
        return nullptr;
    }
    return it->second;
}
}

OpenGLRenderingContextGtk::Texture::~Texture() {
    if (gl_texture) {
        // GTK still holds the texture; make it drop the GL resources. Calls the release callback synchronously.
        gdk_gl_texture_release(GDK_GL_TEXTURE(gl_texture));
    }
    auto id = gdk_gl_texture_builder_get_id(builder);
    if (id != 0) {
        glDeleteTextures(1, &id);
    }
    g_clear_object(&builder);
}

void OpenGLRenderingContextGtk::init(const IRenderingContext::Init& init) {
}

void OpenGLRenderingContextGtk::destroyNativeWindow(ASurface& window) {
    if (auto c = dynamic_cast<AWindow*>(&window)) {
        if (PlatformAbstractionGtk::isPopup(*c)) {
            auto popover = PlatformAbstractionGtk::gtkWidget(*c);
            if (gtk_widget_get_parent(popover) != nullptr) {
                gtk_widget_unparent(popover);
            }
            g_object_unref(popover);   // reference taken on creation
            return;
        }
        gtk_window_destroy(PlatformAbstractionGtk::nativeHandle(*c));
    }
}


void OpenGLRenderingContextGtk::gtkRealize(GtkWidget* widget) {
    realCreateContext(widget);
    mNeedsResize = true;
    auto acquired = contextScope();

    auto* is_desktop_gl_fn = reinterpret_cast<bool(*)()>(dlsym(aui::gtk4_fake::handle, "epoxy_is_desktop_gl"));
    if (!is_desktop_gl_fn) {
        throw AException("epoxy_is_desktop_gl is not found libepoxy.so");
    }
    bool is_desktop_gl = is_desktop_gl_fn();

    if (!OpenGLRenderer::loadGL(aui::epoxy_fake::get_proc_address, !is_desktop_gl)) {
        throw AException("Failed to load GL");
    }

    mRenderer = ourRenderer();
}

void OpenGLRenderingContextGtk::gtkSnapshot(GtkWidget* widget, GtkSnapshot* snapshot) {
    if (ourContext == nullptr) {
        return;
    }
    auto acquired = contextScope();
    attachBuffers(widget);
    if (mFramebufferForGtk == 0) {
        return;
    }
    glViewport(
        0, 0, gdk_gl_texture_builder_get_width(mTexture->builder),
        gdk_gl_texture_builder_get_height(mTexture->builder));

    IPlatformAbstraction::setCurrentWindow(&mWindow);

    gl::Framebuffer::DEFAULT_FB = mFramebufferForGtk;
    AWindow::getWindowManager().watchdog().runOperation([&] {
        if (auto w = dynamic_cast<AWindow*>(&mWindow)) {
            IPlatformAbstraction::redrawFlag(*w) = false;
        }
        mWindow.redraw();
    });

    // hand the texture over to GTK; the next frame renders to another one
    auto* texture = mTexture.get();
    mTextures.push_back(std::move(mTexture));

    auto sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    // GTK waits from another context; submit the producer's commands and fence first.
    glFlush();
    gdk_gl_texture_builder_set_sync(texture->builder, sync);
    texture->gl_texture = gdk_gl_texture_builder_build(
            texture->builder,
            [](gpointer data) {
                auto texture = reinterpret_cast<Texture*>(data);
                auto sync = (GLsync) gdk_gl_texture_builder_get_sync(texture->builder);
                if (sync != nullptr) {
                    auto acquired = contextScope(gdk_gl_texture_builder_get_context(texture->builder));
                    glDeleteSync(sync);
                    gdk_gl_texture_builder_set_sync(texture->builder, nullptr);
                }
                texture->gl_texture = nullptr;
            },
            texture);
    // gdk_gl_texture_builder_build returns a new reference; the snapshot takes its own one, so drop ours at the end.
    // Otherwise, GdkGLTexture (along with its fence sync) is never released and leaks every frame.
    auto holder = texture->gl_texture;

    gtk_snapshot_save(snapshot);
    {
        const auto scale =
            float(gdk_surface_get_scale(gtk_native_get_surface(gtk_widget_get_native(GTK_WIDGET(widget)))));

        auto physicalWidth = gdk_gl_texture_builder_get_width(texture->builder);
        auto physicalHeight = gdk_gl_texture_builder_get_height(texture->builder);

        gtk_snapshot_scale(snapshot, 1.f / scale, 1.f / scale);
        graphene_rect_t rect {
            .origin = { 0.375f, 0.375f },  // from opengl red book
            .size = { float(physicalWidth), float(physicalHeight) },
        };
        gtk_snapshot_append_scaled_texture(snapshot, holder, GSK_SCALING_FILTER_NEAREST, &rect);
    }
    gtk_snapshot_restore(snapshot);
    g_object_unref(holder);
}
void OpenGLRenderingContextGtk::endFramebuffer() {
    AUI_DEFER {
        if (const auto& observer = gl::IOpenGLObserver::current()) {
            observer->onFrameEnd();
        }
    };
    if (auto fb = std::get_if<gl::Framebuffer>(&mFramebuffer)) {
        // gtk can't flip the Y axis by itself, so we need to do it manually
        fb->bindForRead();
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, gl::Framebuffer::DEFAULT_FB);
        glBlitFramebuffer(
            0, 0,                                                 // src pos
            fb->supersampledSize().x, fb->supersampledSize().y,   // src size
            0, fb->size().y,                                      // dst pos
            fb->size().x, 0,                                      // dst size
            GL_COLOR_BUFFER_BIT,                                  // mask
            GL_LINEAR);                                           // filter
        gl::Framebuffer::unbind();
    }
}

void OpenGLRenderingContextGtk::gtkUnrealize(GtkWidget* widget) {
    deleteTextures();
    deleteBuffers();
}

void OpenGLRenderingContextGtk::realCreateContext(GtkWidget* widget) {
    if (ourContext) {
        return;
    }
    GError* error = nullptr;
    ourContext =
        gdk_surface_create_gl_context(gtk_native_get_surface(gtk_widget_get_native(GTK_WIDGET(widget))), &error);
    if (error != nullptr) {
        g_warning("Failed to create GL context: %s", error->message);
        g_clear_object(&ourContext);
        ourContext = nullptr;
        g_clear_error(&error);
        return;
    }
    gdk_gl_context_set_allowed_apis(ourContext, mAllowedApis);
    gdk_gl_context_set_required_version(ourContext, 3, 0);
    gdk_gl_context_realize(ourContext, &error);
    if (error != nullptr) {
        g_warning("Failed to create GL context: %s", error->message);
        g_clear_object(&ourContext);
        ourContext = nullptr;
        g_clear_error(&error);
    }
}

void OpenGLRenderingContextGtk::ensureTexture(GtkWidget* widget) {
    gtk_widget_realize(widget);
    if (ourContext == nullptr) {
        return;
    }
    AUI_ASSERT(gdk_gl_context_get_current() == ourContext);
    if (!mTexture) {
        // reuse a texture GTK has released already; drop the spare ones
        for (auto it = mTextures.begin(); it != mTextures.end();) {
            if ((*it)->gl_texture != nullptr) {
                ++it;
                continue;
            }
            if (!mTexture) {
                mTexture = std::move(*it);
            }
            it = mTextures.erase(it);
        }
    }
    if (!mTexture) {
        mTexture = std::make_unique<Texture>();

        mTexture->builder = gdk_gl_texture_builder_new();
        gdk_gl_texture_builder_set_context(mTexture->builder, ourContext);
        if (gdk_gl_context_get_api(ourContext) == GDK_GL_API_GLES) {
            gdk_gl_texture_builder_set_format(mTexture->builder, GDK_MEMORY_R8G8B8A8_PREMULTIPLIED);
        } else {
            gdk_gl_texture_builder_set_format(mTexture->builder, GDK_MEMORY_B8G8R8A8_PREMULTIPLIED);
        }

        GLuint id;
        glGenTextures(1, &id);
        gdk_gl_texture_builder_set_id(mTexture->builder, id);
    }
    allocateTexture(widget);
}

void OpenGLRenderingContextGtk::allocateTexture(GtkWidget* widget) {
    if (ourContext == nullptr) {
        return;
    }
    AUI_ASSERT(gdk_gl_context_get_current() == ourContext);
    if (!mTexture) {
        return;
    }

    const auto scale = gdk_surface_get_scale(gtk_native_get_surface(gtk_widget_get_native(GTK_WIDGET(widget))));
    //        const auto alignTo = std::lcm(int(std::floor(scale)), int(1.0 / std::fmod(scale, 1.0)));
    auto correctSize = [&](int i) {
      //            return int((i - (i % alignTo)) * scale);
      return int(std::ceil(i * scale));
    };

    int width = correctSize(gtk_widget_get_width(widget));
    int height = correctSize(gtk_widget_get_height(widget));

    assert(width > 0);
    assert(height > 0);

    if (gdk_gl_texture_builder_get_width(mTexture->builder) != width ||
        gdk_gl_texture_builder_get_height(mTexture->builder) != height) {
        auto texId = gdk_gl_texture_builder_get_id(mTexture->builder);
        glBindTexture(GL_TEXTURE_2D, texId);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

        if (gdk_gl_context_get_api(ourContext) == GDK_GL_API_GLES)
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        else
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_BGRA, GL_UNSIGNED_BYTE, NULL);

        gdk_gl_texture_builder_set_width(mTexture->builder, width);
        gdk_gl_texture_builder_set_height(mTexture->builder, height);
    }

    // a texture from the pool may be (re)allocated even though the window size stays the same
    if (mTextureSize != glm::ivec2 { width, height }) {
        mTextureSize = { width, height };
        mWindow.onResize(width, height);
    }
}

void OpenGLRenderingContextGtk::beginResize(ASurface& window) {

}
void OpenGLRenderingContextGtk::endResize(ASurface& window) {

}

void OpenGLRenderingContextGtk::ensureBuffers(GtkWidget* widget) {
    gtk_widget_realize(widget);
    if (ourContext == nullptr) {
        return;
    }
    if (mHaveBuffers) {
        return;
    }
    AUI_ASSERT(gdk_gl_context_get_current() == ourContext);
    mHaveBuffers = true;
    glGenFramebuffers(1, &mFramebufferForGtk);

}

void OpenGLRenderingContextGtk::attachBuffers(GtkWidget* widget) {
    if (ourContext == nullptr) {
        return;
    }
    AUI_ASSERT(gdk_gl_context_get_current() == ourContext);

    if (!mTexture) {
        ensureTexture(widget);
    } else if (mNeedsResize) {
        allocateTexture(widget);
    }

    if (!mHaveBuffers) {
        ensureBuffers(widget);
    }
    if (mFramebufferForGtk == 0) {
        return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, mFramebufferForGtk);
    if (!mTexture) {
        g_warning("No texture");
        deleteBuffers();
        return;
    }
    // the texture changes from frame to frame, see Texture
    glFramebufferTexture2D(
        GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gdk_gl_texture_builder_get_id(mTexture->builder), 0);
    auto status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        g_warning("Framebuffer incomplete: %d", status);
        deleteBuffers();
    }
}

void OpenGLRenderingContextGtk::deleteBuffers() {
    if (mFramebufferForGtk == 0) {
        return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &mFramebufferForGtk);
    mFramebufferForGtk = 0;
}

void OpenGLRenderingContextGtk::deleteTextures() {
    mTexture.reset();
    mTextures.clear();
    mTextureSize = {};
}

void OpenGLRenderingContextGtk::gtkDoUnderContext(const std::function<void()>& callback) {
    auto scope = contextScope();
    RenderingContextGtk::gtkDoUnderContext(callback);
}
