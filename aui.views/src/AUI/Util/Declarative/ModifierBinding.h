// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Util/Declarative/Modifier.h>

namespace aui::detail {
/** Per-view lifetime of a reusable modifier chain. Only stateful chains need auxiliary storage. */
class ModifierBinding {
public:
    ModifierBinding();
    ~ModifierBinding();

    [[nodiscard]] const Modifier& chain() const noexcept { return mChain; }
    [[nodiscard]] _<InteractionBinding> interactions() const noexcept;

    void set(AView& view, Modifier modifier);
    void reapply(AView& view);
    void onLayoutAttached(AView& view);
    void drawBehind(AView& view, ARenderContext ctx);
    void drawAbove(AView& view, ARenderContext ctx);

private:
    struct State;
    Modifier mChain;
    AUnique<State> mState;
    bool mInUse = false;

    State& ensure(AView& view);
    void use(AView& view, auto&& callback);
    void replace(AView& view, Modifier modifier);
    void apply(AView& view);
    void updateFields(AView& view, ass::detail::ModifierFields before, ass::detail::ModifierFields after);
    [[nodiscard]] ass::detail::ModifierFields observeProperties(AView& view, const Modifier& modifier);
};
}   // namespace aui::detail
