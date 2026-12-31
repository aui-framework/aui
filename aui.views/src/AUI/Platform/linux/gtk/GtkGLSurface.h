/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2026 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

// gio goes before AUI headers: their `signals` macro breaks it
#include "gtk_types.h"
#include "gtk_functions.h"

#include <functional>
#include <memory>
#include <vector>
#include <glm/glm.hpp>
#include <AUI/Platform/ASurface.h>
#include <AUI/Common/SharedPtr.h>

/**
 * @brief Where an AUI renderer draws to under GTK: a framebuffer of a texture in the GDK GL context, which is handed
 * over to GTK. Shared by the renderers that use OpenGL (ARender and regfx).
 */
class GtkGLSurface {
public:
    /**
     * @brief Creates the GL context of the application, if there is none yet.
     * @param apis OpenGL APIs GDK may choose from
     */
    static void createContext(aui::gtk4_fake::GtkWidget* widget, aui::gtk4_fake::GdkGLAPI apis);

    [[nodiscard]]
    static bool hasContext() {
        return ourContext != nullptr;
    }

    /**
     * @return true if the context is OpenGL ES
     */
    [[nodiscard]]
    static bool isES();

    /**
     * @return resolver of GL functions of the context
     */
    static void* getProcAddress(const char* name);

    /**
     * @brief Makes the context current until the returned object is destroyed.
     */
    static auto contextScope() {
        using namespace aui::gtk4_fake;
        auto prev = gdk_gl_context_get_current();
        auto ctx = ourContext;
        if (ctx != nullptr && prev == ctx) {
            // already under the context (i.e., a window is realized while processing messages under gtkDoUnderContext);
            // the outer scope restores everything.
            ctx = nullptr;
        }
        if (ctx != nullptr) {
            // GTK may destroy the previous context meanwhile, i.e., the one of a window closed under this scope
            if (prev != nullptr) {
                g_object_ref(prev);
            }
            gdk_gl_context_make_current(ctx);
        }
        return aui::ptr::manage_unique(ctx, [prev](GdkGLContext*) {
            gdk_gl_context_clear_current();
            if (prev != nullptr) {
                gdk_gl_context_make_current(prev);
                g_object_unref(prev);
            }
        });
    }

    /**
     * @brief Draws a frame and appends it to the snapshot. The context must be current.
     * @param render draws to the framebuffer, whose size in pixels was reported to ASurface::onResize
     */
    void snapshot(aui::gtk4_fake::GtkWidget* widget, aui::gtk4_fake::GtkSnapshot* snapshot, ASurface& window,
                  const std::function<void(unsigned framebuffer)>& render);

    /**
     * @brief Releases the textures and the framebuffer.
     */
    void unrealize();

    static void destroyNativeWindow(ASurface& window);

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
    unsigned mFramebufferForGtk = 0;
    bool mHaveBuffers = false;

    void ensureTexture(aui::gtk4_fake::GtkWidget* widget, ASurface& window);
    void allocateTexture(aui::gtk4_fake::GtkWidget* widget, ASurface& window);
    void ensureBuffers(aui::gtk4_fake::GtkWidget* widget);
    void attachBuffers(aui::gtk4_fake::GtkWidget* widget, ASurface& window);
    void deleteBuffers();
    void deleteTextures();
};
