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
// Created by alex2 on 6/9/2021.
//

#include "ASurface.h"
#include <AUI/Traits/strings.h>
#include "AUI/Event/APointerIndex.h"
#include "AUI/Performance/APerformanceSection.h"
#include "AUI/Render/ABrush.h"
#include "AUI/Util/ARandom.h"
#include "AUI/Platform/AWindow.h"
#include <AUI/Action/AMenu.h>
#include <AUI/Traits/memory.h>
#include <AUI/Util/kAUI.h>
#include <chrono>
#include "AUI/Logging/ALogger.h"
#include "AUI/View/AViewContainer.h"
#include "AUI/Util/Breakpoint.h"
#include <AUI/Devtools/DevtoolsPanel.h>
#include <glm/gtc/matrix_transform.hpp>
#include <AUI/Util/ALayoutInflater.h>
#include <AUI/Util/AViewProfiler.h>
#include <AUI/UITestState.h>
#include <AUI/Platform/AImeConnection.h>
#include <AUI/View/detail/FramePhase.h>

static constexpr auto LOG_TAG = "ASurface";

ASurface* ASurface::current() { return currentWindowStorage(); }

ASurface::ASurface() {}

ASurface::~ASurface() {
    closeImeConnection();
    if (currentWindowStorage() == this) {
        currentWindowStorage() = nullptr;
    }
}

float ASurface::fetchDpiFromSystem() const { return 1.0f; }

void ASurface::onResize(int width, int height) {
    setSize({ width, height });
    requestLayout();
}

void ASurface::updateDpi() {
    float newDpi = [&]() -> float {
        const float systemDpi = UITestState::isTesting() ? UITestState::systemDpi() : fetchDpiFromSystem();
        float ratio = mScalingParams.scalingFactor * systemDpi;
        if (!mScalingParams.minimalWindowSizeDp) {
            return ratio;
        }

        glm::vec2 maxDpiRatios = glm::vec2(getSize()) / glm::vec2(*mScalingParams.minimalWindowSizeDp);
        float maxDpiRatio = glm::min(maxDpiRatios.x, maxDpiRatios.y);
        maxDpiRatio = glm::round(maxDpiRatio / 0.25f) * 0.25f;
        return glm::min(ratio, maxDpiRatio);
    }();
    if (mDpiRatio == newDpi)
        return;
    mDpiRatio = newDpi;
    emit dpiChanged;
    onDpiChanged();
}

void ASurface::setScalingParams(ScalingParams params) {
    mScalingParams = std::move(params);
    updateDpi();
}

_unique<AWindowManager>& ASurface::getWindowManagerImpl() {
    thread_local _unique<AWindowManager> ourWindowManager = std::make_unique<AWindowManager>();
    return ourWindowManager;
}

void ASurface::setFocusedView(const _<AView>& view) {
    if (mFocusedView.lock() == view) {
        return;
    }
    // XIM/GTK focus-out can synchronously commit text. Its observers may focus another view, so a nested
    // transition wins over this one; do not overwrite its focus or create an IME connection for the old target.
    const auto revision = ++mFocusRevision;
    auto previous = mFocusedView.lock();
    closeImeConnection();
    if (revision != mFocusRevision) {
        return;
    }
    if (previous) {
        previous->onFocusLost();
    }
    if (revision != mFocusRevision) {
        return;
    }
    mFocusedView = view;
    if (!view) {
        return;
    }
    if (!view->hasFocus()) {
        view->onFocusAcquired();
    }
    if (revision != mFocusRevision) {
        return;
    }
    openImeConnection();

    if (mKeyboardPolicy == ATouchscreenKeyboardPolicy::SHOWN_IF_NEEDED) {
        if (view->wantsTouchscreenKeyboard()) {
            mKeyboardRequestedState = KeyboardRequest::SHOW;
        } else {
            mKeyboardRequestedState = KeyboardRequest::HIDE;
        }
    }
}

void ASurface::updateFocusChain() {
    if (auto focusedView = mFocusedView.lock()) {
        _weak<AView> focusChainTarget = mFocusedView;
        if (auto container = _cast<AViewContainer>(focusedView)) {
            container->setFocusChainTarget({});
        }

        for (auto target = focusedView->getParent(); target != nullptr; target = target->getParent()) {
            target->setFocusChainTarget(std::move(focusChainTarget));
            focusChainTarget = _weak<AView>(aui::ptr::weak_from_this(target));
        }
    }
}

void ASurface::focusNextView() {
    AView* beginPoint = getFocusedView().get();

    bool triedToSearchFromBeginning = false;

    if (beginPoint == nullptr) {
        beginPoint = this;
        triedToSearchFromBeginning = true;
    }
    auto target = beginPoint;
    while (target != nullptr) {
        if (auto asContainer = dynamic_cast<AViewContainer*>(target)) {
            // container
            if (!asContainer->getViews().empty()) {
                target = asContainer->getViews().first().get();
                continue;
            }
        }
        if (target == beginPoint || !target->handlesNonMouseNavigation() ||
            target->getVisibilityRecursive() == Visibility::GONE) {
            // we should jump to the next element
            if (target->getParent()) {
                // up though hierarchy
                while (auto parent = target->getParent()) {
                    auto& parentViews = parent->getViews();

                    auto index = [&]() -> size_t {
                        for (size_t i = 0; i < parentViews.size(); ++i) {
                            if (parentViews[i].get() == target)
                                return i;
                        }

                        return static_cast<size_t>(-1);
                    }() + 1;
                    if (index >= parentViews.size()) {
                        // jump to the next container since we already visited all the elements in current container
                        target = target->getParent();
                        if (target == nullptr) {
                            if (triedToSearchFromBeginning) {
                                break;
                            } else {
                                beginPoint = target = this;
                                triedToSearchFromBeginning = true;
                                break;
                            }
                        }
                    } else {
                        target = parentViews[index].get();
                        break;
                    }
                }
            } else {
                // root element
                if (triedToSearchFromBeginning) {
                    // already tried searching from beginning, breaking loop
                    target = nullptr;
                    break;
                } else {
                    // try to search from beginning
                    beginPoint = target = this;
                    triedToSearchFromBeginning = true;
                }
            }
        } else {
            // found something what is not beginPoint
            break;
        }
    }

    if (target != this) {
        target->focus();
    }
}

void ASurface::closeOverlappingSurfaces() {
    // creating copy because of comodification
    AVector<_<AOverlappingSurface>> toClose;
    toClose.reserve(mOverlappingSurfaces.size());
    for (auto& surface : mOverlappingSurfaces) {
        toClose << surface;
    }
    for (auto& surface : toClose) {
        closeOverlappingSurface(surface);
    }
}

void ASurface::closeOverlappingSurfacesOnClick() {
    // creating copy because of comodification
    AVector<_<AOverlappingSurface>> surfacesToClose;
    surfacesToClose.reserve(mOverlappingSurfaces.size());
    for (auto& surface : mOverlappingSurfaces) {
        if (surface->isCloseOnClick()) {
            surfacesToClose << surface;
        }
    }
    for (auto& surface : surfacesToClose) {
        closeOverlappingSurface(surface);
    }
}

void ASurface::onPointerPressed(const APointerPressedEvent& event) {
    currentWindowStorage() = this;
#if AUI_PLATFORM_IOS || AUI_PLATFORM_ANDROID
    AWindow::getWindowManager().watchdog().runOperation([&] {
#endif
#if AUI_SHOW_TOUCHES
        if (!isPressed()) {
            // first touch of gesture
            mShowTouches.clear();
        }
        ALogger::info("AUI_SHOW_TOUCHES")
            << "onPointerPressed(pointerIndex = " << event.pointerIndex << ", pos = " << event.position << ")";
        mShowTouches[event.pointerIndex] = { .press = event.position };
#endif
        mMousePos = event.position;
        closeOverlappingSurfacesOnClick();
        mPreventClickOnPointerRelease = false;
        mPerformDoubleClickOnPointerRelease = false;
        auto focusCopy = mFocusedView.lock();

        // handle touchscreen scroll
        if (event.pointerIndex.isFinger()) {
            // any new touch stops the inertia, whichever finger has flung it: the new touch has a pointer index of its
            // own (on iOS Safari every touch gets a new Touch.identifier), so it would not stop by the index alone
            mScrolls.erase(std::remove_if(mScrolls.begin(), mScrolls.end(), [](const Scroll& scroll) {
                return scroll.scroller.isKinetic();
            }), mScrolls.end());
            if (auto it = std::find_if(
                    mScrolls.begin(), mScrolls.end(),
                    [&](const Scroll& scroll) { return event.pointerIndex == scroll.pointer; });
                it != mScrolls.end()) {
                mScrolls.erase(it);
            }
            ATouchScroller scroller;
            scroller.handlePointerPressed(event);
            mScrolls.push_back({
                .pointer = event.pointerIndex,
                .scroller = std::move(scroller),
            });
        }

        AViewContainer::onPointerPressed(event);
        auto currentFocusedView = mFocusedView.lock();
        if (currentFocusedView != focusCopy && focusCopy != nullptr) {
            if (focusCopy->hasFocus()) {
                focusCopy->onFocusLost();
            }
        }

        if (currentFocusedView == focusCopy && mKeyboardPolicy == ATouchscreenKeyboardPolicy::SHOWN_IF_NEEDED) {
            if (currentFocusedView && currentFocusedView->wantsTouchscreenKeyboard()) {
                mKeyboardRequestedState = KeyboardRequest::SHOW;
            } else {
                mKeyboardRequestedState = KeyboardRequest::HIDE;
            }
        }

        // check for double clicks
        using namespace std::chrono;
        using namespace std::chrono_literals;
        static constexpr auto DOUBLECLICK_RANGE2 = 10_dp;
        auto now = duration_cast<milliseconds>(system_clock::now().time_since_epoch());
        auto delta = now - mLastButtonPressedTime;
        if (delta < DOUBLECLICK_MAX_DURATION &&
            glm::distance2(mLastPosition, event.position) <= DOUBLECLICK_RANGE2.getValuePx()) {
            if (mLastButtonPressed == event.pointerIndex) {
                mPerformDoubleClickOnPointerRelease = true;
                mLastButtonPressedTime = 0ms;
            }
        } else {
            mLastButtonPressedTime = now;
            mLastButtonPressed = event.pointerIndex;
            mLastPosition = event.position;
        }
        AMenu::close();
#if AUI_PLATFORM_IOS || AUI_PLATFORM_ANDROID
    });
#endif
}

void ASurface::onPointerReleased(const APointerReleasedEvent& event) {
    currentWindowStorage() = this;
#if AUI_PLATFORM_IOS || AUI_PLATFORM_ANDROID
    AWindow::getWindowManager().watchdog().runOperation([&] {
#endif
        APointerReleasedEvent copy = event;
        auto nonBlockingClicksPointers = std::count_if(
            pointerEventsMapping().begin(), pointerEventsMapping().end(),
            [](const auto& event) { return !event.isBlockClicksWhenPressed; });
        // in case of multitouch, we should not treat pointer release event as a click.
        copy.triggerClick =
            pointerEventsMapping().size() - nonBlockingClicksPointers < 2 &&
            !mPreventClickOnPointerRelease.valueOr(true);
        mPreventClickOnPointerRelease.reset();

#if AUI_SHOW_TOUCHES
        if (auto c = mShowTouches.contains(event.pointerIndex)) {
            c->second.release = event.position;
        }

        ALogger::info("AUI_SHOW_TOUCHES")
            << "onPointerReleased(pI=" << copy.pointerIndex << ",pos=" << copy.position << ",tC=" << copy.triggerClick
            << ")";
#endif

        // handle touchscreen scroll
        if (event.pointerIndex.isFinger()) {
            if (auto it = std::find_if(
                    mScrolls.begin(), mScrolls.end(),
                    [&](const Scroll& scroller) { return event.pointerIndex == scroller.pointer; });
                it != mScrolls.end()) {
                it->scroller.handlePointerReleased(event);
            } else {
                ALogger::warn(LOG_TAG) << "ASurface::onPointerReleased is unable to find finger " << event.pointerIndex;
            }
        }

        AViewContainer::onPointerReleased(copy);
        if (mPerformDoubleClickOnPointerRelease) {
            onPointerDoubleClicked(
                { .position = event.position, .pointerIndex = event.pointerIndex, .asButton = event.asButton });
        }
        mPerformDoubleClickOnPointerRelease = false;

#if AUI_PLATFORM_IOS || AUI_PLATFORM_ANDROID
    });
#endif
}

void ASurface::forceUpdateCursor() {
    if (mForceUpdateCursorGuard) {
        return;
    }
    mForceUpdateCursorGuard = true;
    AUI_DEFER { mForceUpdateCursorGuard = true; };
    AViewContainer::onPointerMove(mMousePos, {});
}

void ASurface::onScroll(const AScrollEvent& event) {
    if (AInput::isKeyDown(AInput::LSHIFT) || AInput::isKeyDown(AInput::RSHIFT)) {
        auto copy = event;
        std::swap(copy.delta.x, copy.delta.y);
        AViewContainer::onScroll(copy);
    } else {
        AViewContainer::onScroll(event);
    }
    AViewContainer::onPointerMove(mMousePos, { event.pointerIndex });   // update hovers inside scrollarea
}

void ASurface::onPointerMove(glm::vec2 pos, const APointerMoveEvent& event) {
    currentWindowStorage() = this;
#if AUI_PLATFORM_IOS || AUI_PLATFORM_ANDROID
    AWindow::getWindowManager().watchdog().runOperation([&] {
#endif
#if AUI_SHOW_TOUCHES
        ALogger::info("AUI_SHOW_TOUCHES") << "onPointerMove(pI=" << event.pointerIndex << ",pos=" << pos << ")";
        if (auto c = mShowTouches.contains(event.pointerIndex)) {
            c->second.moves << pos;
        }
        flagRedraw();
#endif
        mMousePos = pos;
        mCursor = ACursor::DEFAULT;

        // handle touchscreen scroll
        if (event.pointerIndex.isFinger()) {
            if (auto it = std::find_if(
                    mScrolls.begin(), mScrolls.end(),
                    [&](const Scroll& scroller) { return event.pointerIndex == scroller.pointer; });
                it != mScrolls.end()) {
                auto d = it->scroller.handlePointerMove(pos);
                if (d != glm::ivec2(0, 0)) {
                    onScroll(AScrollEvent {
                        .origin = it->scroller.origin(),
                        .delta = d,
                        .kinetic = false,
                        .pointerIndex = event.pointerIndex,
                    });
                }
            } else {
                ALogger::warn(LOG_TAG) << "ASurface::onPointerMove is unable to find finger " << event.pointerIndex;
            }
        }

        {
            mForceUpdateCursorGuard = true;
            AUI_DEFER { mForceUpdateCursorGuard = false; };
            AViewContainer::onPointerMove(pos, event);
        }

        emit mouseMove(pos);
#if AUI_PLATFORM_IOS || AUI_PLATFORM_ANDROID
    });
#endif
}

void ASurface::onKeyDown(AInput::Key key) {
    currentWindowStorage() = this;
    AViewContainer::onKeyDown(key);
    emit keyDown(key);

#if AUI_DEBUG
    if (key == AInput::F12 && AInput::isKeyDown(AInput::LCONTROL) ||
        key == AInput::I && AInput::isKeyDown(AInput::LCONTROL) && AInput::isKeyDown(AInput::LSHIFT)) {
        createDevtoolsWindow();
    }
#endif
}

void ASurface::onKeyRepeat(AInput::Key key) {
    currentWindowStorage() = this;
    AViewContainerBase::onKeyRepeat(key);
}

void ASurface::onKeyUp(AInput::Key key) {
    currentWindowStorage() = this;
    AViewContainerBase::onKeyUp(key);
}

void ASurface::createDevtoolsWindow() {
    auto surface = createOverlappingSurface({ 0, 0 }, { 500_dp, 400_dp });
    surface->setCloseOnClick(false);
    ALayoutInflater::inflate(surface, _new<DevtoolsPanel>(this));
}

void ASurface::flagRedraw() {}

bool ASurface::hasPendingLayout() const noexcept { return mWantsLayoutUpdate || !mPendingLayoutRoots.empty(); }

void ASurface::applyPendingLayout() {
    AUI_ASSERT_UI_THREAD_ONLY();
    AUI_ASSERT(!mLayoutGuard.is_locked());
#if AUI_DEBUG
    AUI_ASSERTX(aui::view::detail::renderingDepth == 0, "Layout during rendering is forbidden");
    AUI_ASSERTX(aui::view::detail::layoutDepth == 0, "Pending layout must be applied outside layout callbacks");
#endif
    if (!hasPendingLayout()) {
        return;
    }
    if (mWantsLayoutUpdate) {
        layout(getPosition(), getSize());
    }
    applyPendingLayoutRoots();
}

void ASurface::onLayout(glm::ivec2 size) {
    APerformanceSection updateLayout("layout update");
    AViewContainer::onLayout(size);
}

void ASurface::onLayoutComplete() {
    AViewContainer::onLayoutComplete();
    emit layoutUpdateComplete;
}

void ASurface::enqueueLayoutRoot(AView& view) {
    AUI_ASSERT_UI_THREAD_ONLY();
    view.mPendingLayoutRoot = true;
    mPendingLayoutRoots << aui::ptr::weak_from_this(&view);
}

void ASurface::applyPendingLayoutRoots() {
    if (mPendingLayoutRoots.empty()) {
        return;
    }
    AUI_ASSERT(!mLayoutGuard.is_locked());
#if AUI_DEBUG
    AUI_ASSERTX(aui::view::detail::renderingDepth == 0, "Layout during rendering is forbidden");
#endif
    std::unique_lock guard(mLayoutGuard);
    ++aui::view::detail::layoutDepth;
    AUI_DEFER { --aui::view::detail::layoutDepth; };
    APerformanceSection section("layout roots update");
    for (const auto& weak : std::exchange(mPendingLayoutRoots, {})) {
        auto view = weak.lock();
        if (view == nullptr) {
            continue;
        }
        view->mPendingLayoutRoot = false;
        if (!view->mWantsLayoutUpdate) {
            // laid out by someone else (i.e. by its parent) in the meantime.
            continue;
        }
        if (view->getWindow() != this) {
            // detached from us in the meantime.
            continue;
        }
        // the view is a layout boundary, so its own geometry is exactly the one it already has.
        view->layout(view->getPosition(), view->getSize());
    }
}

void ASurface::prepareFrame(IRenderer& renderer) {
#if AUI_DEBUG
    AUI_ASSERTX(aui::view::detail::layoutDepth == 0, "Frame preparation during layout is forbidden");
    AUI_ASSERTX(aui::view::detail::renderingDepth == 0, "Frame preparation during rendering is forbidden");
#endif
    currentWindowStorage() = this;
#if AUI_PLATFORM_IOS || AUI_PLATFORM_ANDROID
    AWindow::getWindowManager().watchdog().runOperation([&] {
#endif
        {
            APerformanceSection root("before frame");
            std::exchange(mBeforeFrameQueue, {}).processMessages(renderer);
        }
        processTouchscreenKeyboardRequest();

        mScrolls.erase(
            std::remove_if(
                mScrolls.begin(), mScrolls.end(),
                [&](Scroll& scroll) {
                    auto delta = scroll.scroller.gatherKineticScrollValue();
                    if (!delta) {
                        return false;
                    }
                    if (*delta == glm::ivec2(0, 0)) {
                        return true;
                    }

#if AUI_SHOW_TOUCHES
                    ALogger::info("AUI_SHOW_TOUCHES")
                        << "onScroll(pointerIndex = " << scroll.pointer << ", delta = " << *delta
                        << ", kinetic = true)";
#endif
                    onScroll(AScrollEvent {
                        .origin = scroll.scroller.origin(),
                        .delta = *delta,
                        .kinetic = true,
                        .pointerIndex = scroll.pointer,
                    });
                    flagRedraw();
                    return false;
                }),
            mScrolls.end());

        applyPendingLayout();
        if (auto connection = mImeConnection) {
            connection->updateCaret();
        }
#if AUI_PLATFORM_IOS || AUI_PLATFORM_ANDROID
    });
#endif
}

void ASurface::render(ARenderContext context) {
#if AUI_DEBUG
    AUI_ASSERTX(aui::view::detail::layoutDepth == 0, "Rendering during layout is forbidden");
#endif
    ++aui::view::detail::renderingDepth;
    AUI_DEFER { --aui::view::detail::renderingDepth; };
    APerformanceSection root("render");
    currentWindowStorage() = this;
#if AUI_PLATFORM_IOS || AUI_PLATFORM_ANDROID
    AWindow::getWindowManager().watchdog().runOperation([&] {
#endif
        AViewContainer::render(context);

        if (auto& p = profiling()) {
            if (auto v = p->highlightView->lock()) {
                AViewProfiler::displayBoundsOn(*v, context);
            }
        }

#if AUI_SHOW_TOUCHES
        for (const auto& [pointerIndex, data] : mShowTouches) {
            {
                AVector<glm::vec2> lines;
                lines << data.press;
                lines << data.moves;

                if (data.release) {
                    lines << *data.release;
                }
                context.render.lines(ASolidBrush { AColor::BLUE }, lines);
            }
            context.render.points(ASolidBrush { AColor::RED }, data.moves, 6_dp);
            glm::vec2 p[1] = { data.press };
            context.render.points(ASolidBrush { AColor::GREEN }, p, 6_dp);

            if (data.release) {
                glm::vec2 p[1] = { *data.release };
                context.render.points(ASolidBrush { AColor::GREEN.transparentize(0.3f) }, p, 6_dp);
            }
        }
#endif

        using namespace std::chrono;
        using namespace std::chrono_literals;
        auto now = high_resolution_clock::now();
        ++mFpsCounter;
        if (auto delta = duration_cast<microseconds>(now - mLastTimeFpsCaptured).count();
            delta >= duration_cast<microseconds>(1s).count()) {
            mLastCapturedFps = duration_cast<microseconds>(1s).count() * (mFpsCounter) / delta;
            mFpsCounter = 0;
            mLastTimeFpsCaptured = now;
        }
#if AUI_PLATFORM_IOS || AUI_PLATFORM_ANDROID
    });
#endif
}

ASurface*& ASurface::currentWindowStorage() {
    thread_local ASurface* threadLocal = nullptr;
    static ASurface* global = nullptr;
    if (threadLocal) {
        return threadLocal;
    }
    return global;
}

void ASurface::openImeConnection() {
    if (mImeConnection || !mIsFocused || UITestState::isTesting()) {
        return;
    }
    auto view = mFocusedView.lock();
    auto* client = view ? dynamic_cast<AImeConnection::IClient*>(view.get()) : nullptr;
    auto* window = dynamic_cast<AWindow*>(this);
    if (!client || !client->imeIsEditable() || !window) {
        return;
    }
    auto connection = AImeConnection::create(_<AImeConnection::IClient>(view, client));
    auto server = window->createImeServer(connection);
    if (!server || !connection->active() || mFocusedView.lock() != view || !mIsFocused) {
        connection->finish();
        return;
    }
    mImeConnection = connection;
    connection->setServer(std::move(server));
}

void ASurface::closeImeConnection() {
#if AUI_PLATFORM_WIN
    mPendingHighSurrogate = 0;
#endif
    if (auto connection = std::exchange(mImeConnection, nullptr)) {
        connection->finish();
    }
}

void ASurface::refreshImeConnection() {
    if (auto connection = mImeConnection) {
        connection->cancel();
    }
    closeImeConnection();
    openImeConnection();
}

void ASurface::onFocusAcquired() {
    mIsFocused = true;
    AViewContainer::onFocusAcquired();
    openImeConnection();
}

void ASurface::onFocusLost() {
    mIsFocused = false;
    closeImeConnection();
    AView::onFocusLost();
    closeOverlappingSurfacesOnClick();
}

void ASurface::blockUserInput(bool blockUserInput) {}

bool ASurface::onDragEnter(const ADragNDrop::EnterEvent& event) { return false; }

void ASurface::onDragLeave() {}

void ASurface::onDragDrop(const ADragNDrop::DropEvent& event) {}

void ASurface::requestShowTouchscreenKeyboard() { mKeyboardRequestedState = KeyboardRequest::SHOW; }

void ASurface::requestHideTouchscreenKeyboard() { mKeyboardRequestedState = KeyboardRequest::HIDE; }

bool ASurface::shouldDisplayHoverAnimations() const {
#if AUI_PLATFORM_ANDROID || AUI_PLATFORM_IOS
    return false;
#else
    return isFocused() && !AInput::isKeyDown(AInput::LBUTTON) && !AInput::isKeyDown(AInput::CBUTTON) &&
           !AInput::isKeyDown(AInput::RBUTTON) && !isPreventingClickOnPointerRelease();
#endif
}

void ASurface::showTouchscreenKeyboardImpl() {
    // stub
}

void ASurface::hideTouchscreenKeyboardImpl() {
    // stub
}

void ASurface::preventClickOnPointerRelease() {
    if (!mPreventClickOnPointerRelease) {
        return;
    }
    if (mPreventClickOnPointerRelease.value()) {
        return;
    }
    AViewContainer::onClickPrevented();
    mPreventClickOnPointerRelease = true;
}

bool ASurface::onGesture(const glm::ivec2& origin, const AGestureEvent& event) {
    bool v = AViewContainer::onGesture(origin, event);
    if (v) {
        preventClickOnPointerRelease();
    }
    return v;
}

void ASurface::processTouchscreenKeyboardRequest() {
    switch (mKeyboardRequestedState) {
        case KeyboardRequest::SHOW:
            showTouchscreenKeyboardImpl();
            emit touchscreenKeyboardShown;
            break;

        case KeyboardRequest::HIDE:
            hideTouchscreenKeyboardImpl();
            emit touchscreenKeyboardHidden;
            break;

        case KeyboardRequest::NO_OP:
            break;

        default:
            AUI_ASSERT_NO_CONDITION("shouldn't reach there");
    }

    mKeyboardRequestedState = KeyboardRequest::NO_OP;
}

void ASurface::requestLayout() {
    if (auto& p = profiling()) {
        if (p->breakpointOnMarkMinContentSizeInvalid) {
            p->breakpointOnMarkMinContentSizeInvalid = false;
            AUI_BREAKPOINT();
        }
    }
    AViewContainer::requestLayout();
    flagRedraw();
}

void ASurface::markPixelDataInvalid(ARect<int> invalidArea) { flagRedraw(); }
