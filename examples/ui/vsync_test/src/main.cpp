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

#include <chrono>

using namespace ass;
using namespace declarative;

namespace {
struct State {
    AProperty<float> fps = 0.f;
    AProperty<AString> vsyncStatus;
    bool requestedVsync = true;

    void updateVsyncStatus(const AWindow& window) {
        if (!window.isVsyncSupported()) {
            vsyncStatus = "VSync: unsupported";
            return;
        }

        const bool enabled = window.isVsyncEnabled();
        if (enabled == requestedVsync) {
            vsyncStatus = enabled ? "VSync: supported, on" : "VSync: supported, off";
        } else {
            vsyncStatus = enabled ? "VSync: supported, reports on (requested off)"
                                  : "VSync: supported, reports off (requested on)";
        }
    }
};

class FrameMeter final : public AView {
public:
    explicit FrameMeter(_<State> state) : mState(std::move(state)) {}

    void render(ARenderContext context) override {
        AView::render(context);
        const auto now = std::chrono::steady_clock::now();
        const auto elapsed = now - mSampleStart;
        if (++mFrames > 1 && elapsed >= std::chrono::milliseconds(250)) {
            mState->fps = float(mFrames - 1) / std::chrono::duration<float>(elapsed).count();
            mSampleStart = now;
            mFrames = 1;
        }
        redraw();
    }

private:
    _<State> mState;
    std::chrono::steady_clock::time_point mSampleStart = std::chrono::steady_clock::now();
    unsigned mFrames = 0;
};

void refreshVsyncStatus(const _<AWindow>& window, const _<State>& state) {
    window->beforeFrameQueue().enqueue([weakWindow = _weak<AWindow>{window}, state](IRenderer&) {
        if (auto window = weakWindow.lock()) {
            state->updateVsyncStatus(*window);
        }
    });
}
} // namespace

AUI_ENTRY {
    ARenderingContextOptions::set({
        .initializationOrder = { ARenderingContextOptions::OpenGL{} },
    });

    auto state = _new<State>();
    auto window = _new<AWindow>("AUI VSync test", 480_dp, 240_dp);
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

    window->setContents(
        Stacked {
            _new<FrameMeter>(state) AUI_OVERRIDE_STYLE { Expanding() },
            Centered {
                Vertical {
                    Label { AUI_REACT(fmt::format("Measured FPS: {:.1f}", *state->fps)) },
                    Label { AUI_REACT(*state->vsyncStatus) },
                    toggleVsync,
                }
            },
        }
    );
    window->show();
    return 0;
}
