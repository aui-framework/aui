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

#include "AUI/Common/AObject.h"
#include "AUI/Common/AString.h"
#include "AUI/Performance/APerformanceFrame.h"
#include "AUI/Performance/APerformanceSection.h"
#include "AUI/Platform/AWindow.h"
#include <AUI/Render/ARender/ADrawList.hpp>
#include <AUI/Render/ARender/ADisplayListCanvas.hpp>
#include <AUI/Platform/IRenderingContext.h>
#include <AUI/Render/ARender/IRendererBackend.h>
#include <AUI/Render/ARender/AUIRenderer.h>
#include "AUI/Thread/AThread.h"
#include "SoftwareRenderingContext.h"
#include "ARenderingContextOptions.h"
#include "AUI/Traits/callables.h"
#include "AUI/Util/ARaiiHelper.h"
#include "AUI/UITestState.h"
#include <chrono>
#include <AUI/Logging/ALogger.h>
#include <AUI/Action/AMenu.h>
#include <AUI/View/ATitlebar.h>
#include <AUI/View/AButton.h>
#include <AUI/Util/AImageDrawable.h>
#include <AUI/Common/AByteBuffer.h>
#include <AUI/Url/AUrl.h>

#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Devtools/DevtoolsPanel.h>
#include <AUI/Util/ALayoutInflater.h>
#include <AUI/Platform/SoftwareRenderingContext.h>
#if AUI_REGFX && AUI_PLATFORM_WIN
#include "win32/RegfxRenderingContextWin32.h"
#elif AUI_REGFX && AUI_PLATFORM_MACOS
#include "macos/RegfxRenderingContextMacOS.h"
#elif AUI_REGFX && (AUI_PLATFORM_ANDROID || AUI_PLATFORM_IOS || AUI_PLATFORM_EMSCRIPTEN)
#include "Regfx/RegfxExternalGLContext.h"
#endif

#ifdef AUI_PLATFORM_LINUX
#include <AUI/Platform/linux/IPlatformAbstraction.h>
#endif

using namespace declarative;

namespace {
static const ALogCategory LOG_LAYOUT { "aui.ui.layout" };
static const ALogCategory LOG_RENDER { "aui.ui.render" };

/**
 * @return whether the parent of a modal window has to be blocked by AUI.
 */
bool needsManualModalBlock() {
#if AUI_PLATFORM_LINUX
    return !IPlatformAbstraction::current().windowHasNativeModality();
#else
    return true;
#endif
}
}   // namespace

bool AWindow::consumesClick(const glm::ivec2& pos) { return AViewContainer::consumesClick(pos); }

AWindow::AWindow() : AWindow(Init {}) {}

AWindow::AWindow(AString title, AMetric width, AMetric height)
  : AWindow(Init { .title = std::move(title), .width = width, .height = height }) {}

AWindow::AWindow(Init init) : mInit(std::move(init)) {
    mWindowTitle = mInit.title;
    if (std::holds_alternative<Init::DecorationExtended>(mInit.decoration)) {
        addAssName(".window-extended");
    }
    mResizableCache = mInit.resizable;
    windowNativePreInit();
#if AUI_PLATFORM_WIN
    // the application icon (MAINICON), registered with the window class; AWindow::setIcon overrides it.
    if (mHandle) {
        if (auto icon = reinterpret_cast<HICON>(GetClassLongPtr(mHandle, GCLP_HICON))) {
            mWindowIcon = _new<AImageDrawable>(_new<AImage>(aui::win32::iconToImage(icon)));
        }
    }
#endif
    const auto dpi = fetchDpiFromSystem();
    const auto toPx = [&](AMetric m) {
        return m.getUnit() == AMetric::T_DP ? m.getRawValue() * dpi : m.getRawValue();
    };
    setSize(glm::ivec2(int(toPx(mInit.width)), int(toPx(mInit.height))));
    connect(windowControlsInsets.changed, this, [this] { updateSafeAreaInsetsFromControls(); });
}

void AWindow::updateDrawnWindowControlsInsets() {
    if (!std::holds_alternative<Init::DecorationExtended>(mInit.decoration) || hasNativeWindowControls()) {
        return;
    }
    // AUI-drawn controls are views, so the value is derived from the layout. Nothing reads this property back in this
    // mode (see AWindowControls::build), thus the layout is not affected.
    const auto insets = mTitlebar ? mTitlebar->drawnControlsInsets() : AWindowControlsInsets {};
    if (insets != windowControlsInsets.value()) {
        windowControlsInsets = insets;
    }
}

void AWindow::updateSafeAreaInsetsFromControls() {
#if !(AUI_PLATFORM_ANDROID || AUI_PLATFORM_IOS)
    // desktop: the controls strip is the only thing that may cover the contents. see AWindow::safeAreaInsets.
    safeAreaInsets = ABoxFields { .top = windowControlsInsets->height };
#endif
}

AWindow::AWindow(PopupTag, AWindow& parent)
  : mInit(Init {
        .title = "MENU",
        .width = 100_dp,
        .height = 100_dp,
        .parent = Init::Parent { .window = parent },
        .decoration = Init::DecorationBorderless { .shadow = false },
        .resizable = false,
    }),
    mIsPopup(true) {
    mWindowTitle = mInit.title;
    mResizableCache = false;
    windowNativePreInit();
    const auto dpi = fetchDpiFromSystem();
    setSize(glm::ivec2(int(100 * dpi), int(100 * dpi)));
}

void AWindow::doDrawWindow() {
    APerformanceSection s("AWindow::doDrawWindow");
    auto& rc = *mRenderingContext;
    auto saved = rc.canvas().save();
    AUI_DEFER { rc.canvas().restore(saved); };

    // take the invalid area before rendering: redraw requests made during this frame (i.e., by a view that redraws
    // every frame) belong to the next frame and must not be dropped
    const auto invalidArea = getInvalidArea();
    resetInvalidArea();

    bool highlightRedrawRequests = false;
    if (auto& p = profiling()) [[unlikely]] {
        highlightRedrawRequests = p->highlightRedrawRequests;
    }

    // TODO: aui::view::impl::RedrawCache::drawOffscreen duplicates this partial redraw. The expanded area below is
    //  meant to become the damage rect of the swapchain present (see the TODO there), so share it then.
    ARect<float> clipRect = ARect<float>::fromTopLeftPositionAndSize({0, 0}, getSize());
    if (!highlightRedrawRequests && invalidArea) {
        ARect<int> expandedArea = *invalidArea;
        expandedArea.p1 -= 8;
        expandedArea.p2 += 8;
        clipRect = ARect<float>::fromTopLeftPositionAndSize(expandedArea.min(), expandedArea.size());
        rc.canvas().pushClipRect(clipRect);
        APaint clear_paint;
        clear_paint.blending = Blending::CLEAR;
        rc.canvas().rectangle(clear_paint, expandedArea.min(), expandedArea.size());
    } else {
        rc.canvas().clear();
    }

    render(ARenderContext {
        .canvas = rc.canvas(),
        .backend = rc.backend(),
        .render = rc.renderer(),
        .clipRect = clipRect,
    });

    if (highlightRedrawRequests && invalidArea) {
        ARect<int> expandedArea = *invalidArea;
        expandedArea.p1 -= 8;
        expandedArea.p2 += 8;
        rc.canvas().rectangle(APaint{ASolidBrush{0x40ff00ff_argb}}, expandedArea.min(), expandedArea.size());
    }
}

void AWindow::createDevtoolsWindow() {
    class DevtoolsWindow : public AWindow {
    public:
        DevtoolsWindow() : AWindow(Init { .title = "Devtools", .width = 500_dp, .height = 400_dp }) {}

    protected:
        void createDevtoolsWindow() override {
            // you can comment out this to forbid issuing devtools on a devtools window, but who I am to disable such a
            // meme thing?
            AWindow::createDevtoolsWindow();
        }
    };
    auto window = _new<DevtoolsWindow>();
    ALayoutInflater::inflate(window, _new<DevtoolsPanel>(this));
    window->show();
}

using namespace std::chrono;
using namespace std::chrono_literals;

static auto _gLastFrameTime = 0ms;

bool AWindow::isRedrawWillBeEfficient() {
    auto now = duration_cast<milliseconds>(high_resolution_clock::now().time_since_epoch());
    auto delta = now - _gLastFrameTime;
    return 8ms < delta;
}

void AWindow::redraw() {
#if AUI_PROFILING
    APerformanceFrame frame([&](APerformanceSection::Datas sections) { emit performanceFrameComplete(sections); });
    APerformanceSection s(
        "AWindow::redraw", std::nullopt, fmt::format("frame {}", [] {
            static uint64_t frameIndex = 0;
            return frameIndex++;
        }()));
#endif

    {
        if (isClosed()) {
            return;
        }

        if (mWantsLayoutUpdate) {
            ensureAssUpdated();
            // laying our contents out in less space than they need produces garbage, so we never do: whatever the
            // window manager makes of the minimum size we announce it (see
            // IPlatformAbstraction::windowAnnounceMinMaxSize), contents that still don't fit overflow the window
            // instead of being squeezed into it.
            auto size = getSize();
            const auto maxSize = getMaxSize();
            if (maxSize.x != -1)
                size.x = glm::min(size.x, maxSize.x);
            if (maxSize.y != -1)
                size.y = glm::min(size.y, maxSize.y);
#if !(AUI_PLATFORM_ANDROID || AUI_PLATFORM_IOS || AUI_PLATFORM_EMSCRIPTEN)
            size = glm::max(size, getMinimumSize());
#else
            // mobile and web: the window is exactly the surface the system gave us. it is never grown to fit the
            // contents (not even FixedSize ones): there is nowhere to grow to, everything beyond the surface is
            // lost. contents that don't fit are laid out in the space we have and overflow it visually.
#endif
            AView::setSize(size);
#if AUI_PLATFORM_WIN || AUI_PLATFORM_MACOS
            // win32 and macos let us resize the native window right here (on macos this also announces the min/max
            // size to NSWindow), keeping it in sync with the layout. on the other platforms this would mean arguing
            // with the window manager from inside a paint, so we don't.
            setSize(size);
#endif
            auto before = duration_cast<milliseconds>(high_resolution_clock::now().time_since_epoch());
            layout(getPosition(), getSize());
#if AUI_PLATFORM_MACOS
            // also hides the native title when the titlebar is gone.
            applyTitlebarRect();
#elif AUI_PLATFORM_LINUX
            {
                const auto rectOf = [](const AView& v) {
                    return ARect<int>::fromTopLeftPositionAndSize(v.getPositionInWindow(), v.getSize());
                };
                AOptional<ARect<int>> titlebarRect;
                AOptional<ARect<int>> titleRect;
                if (mTitlebar) {
                    titlebarRect = rectOf(*mTitlebar);
                    if (auto title = mTitlebar->windowTitle(); title && title->getVisibility() == Visibility::VISIBLE) {
                        titleRect = rectOf(*title);
                    }
                }
                if (titlebarRect != mLastTitlebarRect || titleRect != mLastWindowTitleRect) {
                    mLastTitlebarRect = titlebarRect;
                    mLastWindowTitleRect = titleRect;
                    // we are in the middle of painting; toolkits don't like when their widgets are changed under
                    // painting.
                    AThread::main()->enqueue(_weak<void>(mLifetimeToken), [this, titlebarRect, titleRect] {
                        if (mClosed) {
                            return;
                        }
                        IPlatformAbstraction::current().windowSetTitlebarRect(*this, titlebarRect, titleRect);
                    });
                }
            }
#endif
            auto after = duration_cast<milliseconds>(high_resolution_clock::now().time_since_epoch());
            unsigned millis = mFrameMillis = static_cast<unsigned>((after - before).count());
            if (millis > 20 && LOG_LAYOUT.isEnabled(ALogger::WARN)) {
                static auto lastNotification = 0ms;
                if (after - lastNotification > 5min) {
                    lastNotification = after;
                    if (millis > 40) {
                        aui::logger().warn(LOG_LAYOUT, "Layout took {}ms! Unacceptably bad performance", millis);
                    } else {
                        aui::logger().warn(LOG_LAYOUT, "Layout took {}ms! Bad performance", millis);
                    }
                }
            }
#if AUI_PLATFORM_LINUX
            IPlatformAbstraction::current().windowAnnounceMinMaxSize(*this);
#endif
        }
        applyPendingLayoutRoots();
        // after both full and partial relayouts.
        updateDrawnWindowControlsInsets();

        auto before = duration_cast<milliseconds>(high_resolution_clock::now().time_since_epoch());
        {
            APerformanceSection s("IRenderingContext::beginPaint");
            mRenderingContext->beginPaint(*this);
            // whatever was drawn outside of the frame must not shift or clip the frame
            mRenderingContext->canvas().resetState();
        }
        AUI_DEFER {
            APerformanceSection s("IRenderingContext::endPaint");
            mRenderingContext->endPaint(*this);
        };

#if AUI_PLATFORM_WIN
        mRedrawFlag = true;
#elif AUI_PLATFORM_MACOS
        mRedrawFlag = false;
#endif

        doDrawWindow();
        emit postRender;

        // measure frame time
        auto after = duration_cast<milliseconds>(high_resolution_clock::now().time_since_epoch());
        unsigned millis = mFrameMillis = static_cast<unsigned>((after - before).count());
        if (millis > 20 && LOG_RENDER.isEnabled(ALogger::WARN)) {
            static auto lastNotification = 0ms;
            if (after - lastNotification > 5min) {
                lastNotification = after;
                if (millis > 40) {
                    aui::logger().warn(LOG_RENDER, "Frame render took {}ms! Unacceptably bad performance", millis);
                } else {
                    aui::logger().warn(LOG_RENDER, "Frame render took {}ms! Bad performance", millis);
                }
            }
        }
    }
    {
        APerformanceSection s2("emit redrawn");
        emit redrawn();
    }
}

_<AWindow> AWindow::wrapViewToWindow(const _<AView>& view, Init init) {
    view->setExpanding();

    auto window = _new<AWindow>(std::move(init));
    window->setContents(Stacked { view });
    return window;
}

void AWindow::show() {
    if (mClosed) {
        aui::logger().err("AWindow") << "show() called on a closed window; create another window instead:\n"
                                << AStacktrace::capture(1);
        AUI_ASSERTX(false, "closed window can't be shown again");
        return;
    }
    showImpl();
}

void AWindow::hide() {
    if (mClosed) {
        return;
    }
    hideImpl();
}

void AWindow::setTitle(AString title) {
    if (mWindowTitle == title) {
        return;
    }
    mWindowTitle = std::move(title);
    emit titleChanged(mWindowTitle);
    if (mClosed) {
        return;
    }
    setTitleImpl(mWindowTitle);
}

void AWindow::destroyNativeWindow() {
    if (std::exchange(mNativeDestroyed, true)) {
        return;
    }
    // popups may be native windows hosted by ours, so they go first
    closeOverlappingSurfaces();
#if AUI_PLATFORM_WIN
    if (mHandle) {
        ShowWindow(mHandle, SW_HIDE);
    }
#endif
    if (mRenderingContext) {
        mRenderingContext->destroyNativeWindow(*this);
    }
    mHandle = {};
}

void AWindow::close() {
    if (std::exchange(mClosed, true)) {
        return;
    }
    // keep ourselves alive until the end of this function and a bit longer, so slots connected to closed and the code
    // which called us are able to finish their business.
    auto self = std::move(mSelfHolder);
    mSelfHolder = nullptr;

    emit closed();

    if (mInit.parent && mInit.parent->modal && !mInit.parent->window.isClosed() && needsManualModalBlock()) {
        mInit.parent->window.blockUserInput(false);
    }

    destroyNativeWindow();
#if AUI_PLATFORM_WIN
    setLayout(nullptr);
#endif
    getWindowManager().mWindows.removeIf([this](const auto& p) { return p.get() == this; });
#if AUI_PLATFORM_ANDROID || AUI_PLATFORM_IOS
    // on mobile, the frame driver (see AWindowManager::redrawAllWindows) and the input dispatch
    // (runOnGLThread in AndroidJniInterface.cpp) are pointed at ASurface::current(). If the closing window is the
    // current one, leave the pointer at a window that is still alive: ASurface::~ASurface would otherwise reset it
    // to nullptr when our destruction is dequeued, and no window would be drawn nor receive input until some other
    // window becomes current. The popup pixels of the closed window are wiped by the next frame of the window
    // below, which is redrawn whole into the shared GL surface.
    if (ASurface::current() == this && !getWindowManager().mWindows.empty()) {
        getWindowManager().mWindows.front()->makeCurrent();
    }
#endif

    if (self) {
        AThread::current()->enqueue([self = std::move(self)]() mutable { self = nullptr; });
    }
    getWindowManager().notifyProcessMessages();
}

void AWindow::onFocusAcquired() {
    mIsFocused = true;
    AViewContainer::onFocusAcquired();
}

void AWindow::onPointerMove(glm::vec2 pos, const APointerMoveEvent& event) {
    ASurface::onPointerMove(pos, event);
    if (UITestState::isTesting()) {
        return;
    }
    AUI_NULLSAFE(mCursor)->applyNativeCursor(this);
#if AUI_PLATFORM_LINUX
    applyResizeEdgeCursor(pos);
#endif
}

void AWindow::onPointerPressed(const APointerPressedEvent& event) {
    if (!UITestState::isTesting() && !mClosed && captionPressed(event)) {
        return;
    }
    ASurface::onPointerPressed(event);
}

bool AWindow::isCaptionAt(const glm::ivec2& pos) {
    auto v = getViewAtRecursive(pos);
    // the deepest view is usually a part of an interactive widget (i.e., a label inside a button), so we check all
    // views from it up to the titlebar.
    for (AView* cur = v.get(); cur != nullptr && cur != this; cur = cur->getParent()) {
        if (dynamic_cast<AButton*>(cur) || cur->getAssNames().contains(".override-title-dragging")) {
            return false;
        }
        if (dynamic_cast<ATitlebar*>(cur)) {
            return true;
        }
    }
    return false;
}

void AWindow::onFocusLost() {
    mIsFocused = false;
    ASurface::onFocusLost();
    if (AMenu::isOpen()) {
        AMenu::close();
    }
}

void AWindow::onKeyDown(AInput::Key key) {
    ASurface::onKeyDown(key);
    if (mFocusNextViewOnTab && key == AInput::Key::TAB) {
        focusNextView();
    }
}

void AWindow::onKeyRepeat(AInput::Key key) {
    if (auto v = getFocusedView())
        v->onKeyRepeat(key);
}

void AWindow::onCloseButtonClicked() { close(); }

void AWindow::setPosition(glm::ivec2 position) { setGeometry(position.x, position.y, getWidth(), getHeight()); }

void AWindow::setSize(glm::ivec2 size) { setGeometry(getPosition().x, getPosition().y, size.x, size.y); }

glm::ivec2 AWindow::getMinimumSize() {
    const auto styled = getMinSize();
    // the narrowest our contents can be laid out at.
    const int width = glm::max(styled.x, computeMinMaxAxis().min);
    // the height contents need depends on the width they are laid out at (i.e., wrapped text): a wide window needs
    // less height than a narrow one. so it is measured at the current width, not at the minimum one.
    // NOTE: this deviates from the convention of GTK and Qt (gtk_widget_measure at the minimum width, and
    // QLayout::minimumHeightForWidth(minimumSize().width()) respectively), which yield a static minimum height: the
    // tallest the contents can ever be. the static one never changes during a resize, while ours is re-announced to
    // the window manager on every layout, which may feel jumpy (and lags one step behind on win32, as
    // WM_GETMINMAXINFO is handled before the new width is applied). kept for now so a wide window can be made short.
    const int height = glm::max(styled.y, measure(AConstraints::fixedInline(glm::max(width, getWidth()))).y);
    return glm::ivec2(width, height);
}

glm::ivec2 AWindow::mapPositionTo(const glm::ivec2& position, _<AWindow> other) {
    return other->mapPosition(unmapPosition(position));
}

AWindowManager::AWindowManager() : mHandle(this) {
    mHangTimer = _new<ATimer>(10s);
    return;
    AObject::connect(mHangTimer->fired, mHangTimer, [&, thread = AThread::current()] {
        if (mWatchdog.isHang()) {
            aui::logger().err("ANR") << "UI hang detected:\n" << thread->threadStacktrace();
            std::exit(-1);
        }
    });
#if !AUI_DEBUG
    mHangTimer->start();
#endif
}

AWindowManager::~AWindowManager() {}

void AWindow::windowNativePreInit() {
    const int width = int(mInit.width.getRawValue());
    const int height = int(mInit.height.getRawValue());
    mSize = (glm::max) (glm::ivec2 { width, height }, getMinSize());

    currentWindowStorage() = this;

    getWindowManager().initNativeWindow({ *this, mInit.title, width, height, mIsPopup, parentWindow() });

    moveToCenter();

    if (mInit.parent && mInit.parent->modal && needsManualModalBlock()) {
        mInit.parent->window.blockUserInput(true);
    }

    AThread::main()->enqueue(_weak<void>(mLifetimeToken), [this] { emit mSizeChanged(getSize()); });

#if AUI_PLATFORM_LINUX
    // on linux, we have to manually provide an icon for the system.
    // __aui/icon_512x512.png is provided by aui_app cmake command, so it may be absent.
    try {
        if (auto icon = AImage::fromBuffer(AByteBuffer::fromStream(AUrl(":__aui/icon_512x512.png").open()))) {
            IPlatformAbstraction::current().windowSetIcon(*this, *icon);
        }
    } catch (const AException&) {
        // no icon, nothing to set
    }
#endif
}

_<AOverlappingSurface> AWindow::createOverlappingSurfaceImpl(const glm::ivec2& position, const glm::ivec2& size) {
    class AOverlappingWindow : public AWindow {
    public:
        AOverlappingWindow(AWindow& parent) : AWindow(PopupTag {}, parent) {
            setCustomStyle({ ass::Padding { 0 } });
        }
    };
    auto window = _new<AOverlappingWindow>(*this);
    auto finalPos = unmapPosition(position);
    window->setGeometry(finalPos.x, finalPos.y, size.x, size.y);
    class MyOverlappingSurface : public AOverlappingSurface {
    public:
        void setOverlappingSurfacePosition(glm::ivec2 position) override { emit positionSet(position); }

        void setOverlappingSurfaceSize(glm::ivec2 size) override { emit sizeSet(size); }

    signals:
        emits<glm::ivec2> positionSet;
        emits<glm::ivec2> sizeSet;
    };

    auto surface = _new<MyOverlappingSurface>();
    ALayoutInflater::inflate(window, surface);

    // show later; the surface may be closed until then (closeOverlappingSurface removes it from the list)
    AThread::main()->enqueue(_weak<void>(mLifetimeToken),
                             [this, window, surface = _weak<AOverlappingSurface>(surface)] {
        auto s = surface.lock();
        if (!s || !overlappingSurfaces().contains(s)) {
            return;
        }
        window->show();
    });
    connect(surface->positionSet, window, [this, window = window.get()](const glm::ivec2& newPos) {
        window->setPosition(unmapPosition(newPos));
    });
    connect(surface->sizeSet, window, [this, window = window.get()](const glm::ivec2& size) { window->setSize(size); });

    return surface;
}

void AWindow::closeOverlappingSurfaceImpl(_<AOverlappingSurface> surface) {
    if (auto c = dynamic_cast<AWindow*>(surface->getParent())) {
        c->close();
    }
}

void AWindow::forceUpdateCursor() {
    if (mForceUpdateCursorGuard) {
        return;
    }
    ASurface::forceUpdateCursor();
    if (!mCursor) {
        mCursor = ACursor::DEFAULT;
    }
    if (UITestState::isTesting()) {
        return;
    }
    mCursor->applyNativeCursor(this);
}

void AWindowManager::initNativeWindow(const IRenderingContext::Init& init) {
#if AUI_PLATFORM_LINUX
    IPlatformAbstraction::current().windowManagerInitNativeWindow(init);
#else
    for (const auto& graphicsApi : ARenderingContextOptions::get().initializationOrder) {
        try {
            std::visit(
                aui::lambda_overloaded {
                    [](const ARenderingContextOptions::DirectX11&) { throw AException("DirectX is not supported"); },
                    [&](const ARenderingContextOptions::Regfx& config) {
#if AUI_REGFX && AUI_PLATFORM_WIN
                        auto context = std::make_unique<RegfxRenderingContextWin32>(config.resolvedApi());
                        context->init(init);
                        init.setRenderingContext(std::move(context));
#elif AUI_REGFX && AUI_PLATFORM_MACOS
                        auto context = makeRegfxRenderingContextMacOS(config.resolvedApi());
                        context->init(init);
                        init.setRenderingContext(std::move(context));
#elif AUI_REGFX && (AUI_PLATFORM_ANDROID || AUI_PLATFORM_IOS || AUI_PLATFORM_EMSCRIPTEN)
                        // OpenGL means OpenGL ES here, so that applications drawing with GL don't have to tell
                        if (const auto api = config.resolvedApi(); api != ARenderingContextOptions::Regfx::Api::OPENGL_ES &&
                                                                   api != ARenderingContextOptions::Regfx::Api::OPENGL) {
                            throw AException("regfx: this platform has OpenGL ES only");
                        }
                        init.setRenderingContext(makeRegfxPlatformContext(init));
#else
                        throw AException("regfx: this graphics API is not supported on this platform");
#endif
                    },
                    [&](const ARenderingContextOptions::Software&) {
                        auto context = std::make_unique<SoftwareRenderingContext>();
                        context->init(init);
                        init.setRenderingContext(std::move(context));
                    },
                },
                graphicsApi);
            return;
        } catch (const AException& e) {
            aui::logger().warn("AWindowManager") << "Unable to initialize graphics API:" << e;
        }
    }
    throw AException("unable to initialize graphics");
#endif
}

bool AWindow::isClosed() const noexcept { return mSelfHolder == nullptr; }

bool AWindow::isVsyncSupported() const noexcept {
    return getRenderingContext()->isVsyncSupported();
}

bool AWindow::isVsyncEnabled() const {
    return getRenderingContext()->swapInterval() > 0;
}

void AWindow::setVsyncEnabled(bool state) {
    getRenderingContext()->setSwapInterval(state ? 1 : 0);
}
