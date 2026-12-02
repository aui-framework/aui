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

#pragma once

#include "RenderingContextGtk.h"
#include <AUI/Platform/OpenGLRenderingContext.h>
#include "gtk_functions.h"

class OpenGLRenderingContextGtk: public OpenGLRenderingContext, public RenderingContextGtk {
public:
    OpenGLRenderingContextGtk(const ARenderingContextOptions::OpenGL& config, ASurface& window)
      : OpenGLRenderingContext(config), RenderingContextGtk(window) {}

    ~OpenGLRenderingContextGtk() override = default;
    void init(const Init& init);
    void destroyNativeWindow(ASurface& window) override;
    void gtkRealize(aui::gtk4_fake::GtkWidget* widget) override;
    void gtkSnapshot(aui::gtk4_fake::GtkWidget* widget, aui::gtk4_fake::GtkSnapshot* snapshot) override;
    void gtkUnrealize(aui::gtk4_fake::GtkWidget* widget) override;
    void beginResize(ASurface& window) override;
    void endResize(ASurface& window) override;

    static auto contextScope(aui::gtk4_fake::GdkGLContext* ctx = ourContext) {
        using namespace aui::gtk4_fake;
        auto prev = gdk_gl_context_get_current();
        if (ctx != nullptr && prev == ctx) {
            // already under the context (i.e., a window is realized while processing messages under gtkDoUnderContext);
            // the outer scope restores everything.
            ctx = nullptr;
        }
        if (ctx != nullptr) {
            if (prev != nullptr) {
                g_object_ref(prev);
            }
            gdk_gl_context_make_current(ctx);
        }
        return aui::ptr::manage_unique(ctx, [prev](GdkGLContext*) {
            if (prev != nullptr) {
                gdk_gl_context_make_current(prev);
                g_object_unref(prev);
            } else {
                gdk_gl_context_clear_current();
            }
        });
    }
    void gtkDoUnderContext(const std::function<void()>& callback) override; // this is soo bad

protected:
    void runWithGlContext(const std::function<void()>& callback) override { gtkDoUnderContext(callback); }

public:

private:
    /**
     * @brief A GL texture the window is rendered to, wrapped into a GdkGLTexture to be handed over to GTK.
     * @details
     * A texture handed over to GTK may still be in use by GSK while the next frame is rendered. Hence, each frame takes
     * a texture that GTK has released already, the same way GtkGLArea does. The fence sync set on the builder belongs to
     * the GdkGLTexture built from this very builder, so the release callback deletes the right one.
     */
    struct Texture {
        aui::gtk4_fake::GdkGLTextureBuilder* builder {};

        /**
         * @brief GdkGLTexture built from builder and still held by GTK; null once GTK released it.
         */
        aui::gtk4_fake::GdkTexture* gl_texture {};

        ~Texture();
    };

    /**
     * @brief Texture the current frame is rendered to.
     */
    std::unique_ptr<Texture> mTexture;

    /**
     * @brief Textures handed over to GTK. The ones with null gl_texture are released by GTK and can be reused.
     */
    std::vector<std::unique_ptr<Texture>> mTextures;
    glm::ivec2 mTextureSize {};
    static aui::gtk4_fake::GdkGLContext* ourContext;
    GLuint mFramebufferForGtk = 0;
    bool mNeedsResize = false;
    bool mHaveBuffers = false;
    aui::gtk4_fake::GdkGLAPI mAllowedApis = static_cast<aui::gtk4_fake::GdkGLAPI>(aui::gtk4_fake::GDK_GL_API_GL | aui::gtk4_fake::GDK_GL_API_GLES);

    void realCreateContext(aui::gtk4_fake::GtkWidget* widget);
    void ensureTexture(aui::gtk4_fake::GtkWidget* widget);
    void allocateTexture(aui::gtk4_fake::GtkWidget* widget);
    void ensureBuffers(aui::gtk4_fake::GtkWidget* widget);
    void attachBuffers(aui::gtk4_fake::GtkWidget* widget);
    void deleteBuffers();
    void deleteTextures();

protected:
    void endFramebuffer() override;
};
