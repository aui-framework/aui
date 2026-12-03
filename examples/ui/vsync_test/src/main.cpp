/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <AUI/Platform/ARenderingContextOptions.h>
#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/AButton.h>

#include <algorithm>
#include <chrono>
#include <optional>

using namespace ass;
using namespace declarative;

namespace {
struct State {
    AProperty<float> fps = 0.f;
    AProperty<AString> vsyncStatus;
    bool requestedVsync = true;

    void recordFrame(const AWindow& window) {
        const auto now = std::chrono::steady_clock::now();
        const auto elapsed = now - mSampleStart;
        if (++mFrames > 1 && elapsed >= std::chrono::milliseconds(250)) {
            fps = float(mFrames - 1) / std::chrono::duration<float>(elapsed).count();
            mSampleStart = now;
            mFrames = 1;
            updateVsyncStatus(window);
        }
    }

    void updateVsyncStatus(const AWindow& window) {
        if (!window.isVsyncSupported()) {
            vsyncStatus = "VSync: unsupported";
            return;
        }

        const bool enabled = window.isVsyncEnabled();
        if (enabled == requestedVsync) {
            vsyncStatus = enabled ? "VSync: supported, reports on" : "VSync: supported, reports off";
        } else {
            vsyncStatus = enabled ? "VSync: supported, reports on (requested off)"
                                  : "VSync: supported, reports off (requested on)";
        }
    }
private:
    std::chrono::steady_clock::time_point mSampleStart = std::chrono::steady_clock::now();
    unsigned mFrames = 0;
};

void requestNextFrame(const AWindow& current) {
    const auto& windows = AWindow::getWindowManager().getWindows();
    auto next = std::find_if(windows.begin(), windows.end(), [&current](const auto& candidate) {
        return candidate.get() == &current;
    });
    if (next == windows.end()) {
        return;
    }

    // Let each window redraw in turn, even when another window requests frames continuously.
    for (auto remaining = windows.size(); remaining > 0; --remaining) {
        if (++next == windows.end()) {
            next = windows.begin();
        }
        if (!(*next)->isClosed() && !(*next)->isMinimized()) {
            (*next)->flagRedraw();
            return;
        }
    }
}

void refreshVsyncStatus(const _<AWindow>& window, const _<State>& state) {
    window->beforeFrameQueue().enqueue([weakWindow = _weak<AWindow>{window}, state](IRenderer&) {
        if (auto window = weakWindow.lock()) {
            state->updateVsyncStatus(*window);
        }
    });
}

void showTestWindow(std::optional<bool> copiedVsync = std::nullopt) {
    auto state = _new<State>();
    auto window = _new<AWindow>(copiedVsync ? "AUI VSync test (copy)" : "AUI VSync test", 480_dp, 240_dp);
    if (copiedVsync) {
        state->requestedVsync = *copiedVsync;
        if (window->isVsyncSupported()) {
            window->setVsyncEnabled(*copiedVsync);
            refreshVsyncStatus(window, state);
        }
    }
    state->updateVsyncStatus(*window);

    auto toggleVsync = _new<AButton>("Toggle VSync");
    toggleVsync->setEnabled(window->isVsyncSupported());
    AObject::connect(toggleVsync->clicked, AObject::GENERIC_OBSERVER,
        [weakWindow = _weak<AWindow>{window}, state] {
            if (auto window = weakWindow.lock()) {
                if (!window->isVsyncSupported()) {
                    return;
                }
                const bool enabled = !state->requestedVsync;
                window->setVsyncEnabled(enabled);
                state->requestedVsync = enabled;
                refreshVsyncStatus(window, state);
                window->flagRedraw();
            }
        });

    auto duplicate = _new<AButton>("Duplicate");
    AObject::connect(duplicate->clicked, AObject::GENERIC_OBSERVER, [state] {
        showTestWindow(state->requestedVsync);
    });

    AObject::connect(window->redrawn, AObject::GENERIC_OBSERVER, [weakWindow = _weak<AWindow>{window}, state] {
        if (auto window = weakWindow.lock()) {
            state->recordFrame(*window);
            requestNextFrame(*window);
        }
    });

    window->setContents(
        Centered {
            Vertical {
                Label { AUI_REACT(fmt::format("Measured FPS: {:.1f}", *state->fps)) },
                Label { AUI_REACT(*state->vsyncStatus) },
                Horizontal { toggleVsync, duplicate },
            }
        }
    );
    window->show();
}
} // namespace

AUI_ENTRY {
    ARenderingContextOptions::set({
        .initializationOrder = { ARenderingContextOptions::OpenGL{} },
    });

    showTestWindow();
    return 0;
}
