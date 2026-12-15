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

#include <AUI/Platform/IRenderingContext.h>
#include <AUI/Platform/linux/x11/PlatformAbstractionX11.h>

namespace aui::x11 {

struct InputContextDeleter {
    void operator()(XIC ic) const noexcept { XDestroyIC(ic); }
};
using InputContext = decltype(aui::ptr::manage_unique(XIC{}, InputContextDeleter{}));

struct StyledInputContext {
    InputContext handle;
    XIMStyle style = 0;
};

struct FontSetDeleter {
    void operator()(XFontSet fontSet) const noexcept;
};
using FontSet = decltype(aui::ptr::manage_unique(XFontSet{}, FontSetDeleter{}));

}   // namespace aui::x11

class XImeConnection;

class RenderingContextX11 {
public:
    virtual ~RenderingContextX11() = default;


    /**
     * _NET_WM_SYNC_REQUEST (resize flicker fix) update request counter
     */
    struct Sync {
        uint32_t lo = 0;
        uint32_t hi = 0;
        XID counter;
    };

    Sync& sync() { return mXsyncRequestCounter; }

    XIC ic() const;
    _<AImeConnection> imeConnection() const;
    _unique<AImeConnection::IServer> createImeConnection(const _<AImeConnection>& connection);
    void setImeFocus(bool focused);
    void updateImeWindowGeometry();
    void setImeSpotLocation(glm::ivec2 pos);


protected:
    void xInitNativeWindow(const IRenderingContext::Init& init, XSetWindowAttributes& swa, XVisualInfo* vi);
    void xDestroyNativeWindow(ASurface& window);
    friend class XImeConnection;
    // Native registrations only: the surface owns this rendering context and the core connection owns its server.
    // They are installed during native initialization/connection creation and cleared before native destruction.
    ASurface* mImeWindow = nullptr;
    XIM mIM = nullptr;
    XImeConnection* mIme = nullptr;
    bool mHasNativeFocus = true;
    Sync mXsyncRequestCounter;
    aui::x11::FontSet mFontSet;
    aui::x11::StyledInputContext mInputContext;
    AString mWindowClass;
};
