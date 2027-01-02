// SPDX-License-Identifier: MPL-2.0
#include "ModifierBinding.h"
#include "InteractionBinding.h"
#include "ModifierData.h"
#include <AUI/Font/IFontView.h>
#include <AUI/View/AViewContainerBase.h>
#include <AUI/Util/ARaiiHelper.h>
#include <AUI/Render/IRenderer.h>
#include <glm/gtc/matrix_transform.hpp>

void ass::Modifier::Draw::paint(ARenderContext ctx, AView& view, const ABoxFields& inset) const {
    if (inset == ABoxFields {}) {
        callback({ ctx, view.getSize(), &view });
        return;
    }
    const auto size = glm::max(view.getSize() - inset.occupiedSize(), glm::ivec2(0));
    // Undo only the inset. A transform modifier also affects subsequent layers and content.
    const glm::vec3 offset(inset.leftTop(), 0.f);
    ctx.render.setTransform(glm::translate(glm::mat4(1.f), offset));
    AUI_DEFER { ctx.render.setTransform(glm::translate(glm::mat4(1.f), -offset)); };
    callback({ ctx.withShiftedPosition(-inset.leftTop()), size, &view });
}

namespace aui::detail {
using Fields = ass::detail::ModifierFields;

struct ModifierBinding::State final : aui::react::DependencyObserver {
    explicit State(AView& view) : view(view) {}
    void invalidate() override { view.redraw(); }
    AView& view;
    _<InteractionBinding> interactions;
    AUnique<Modifier> pending;

    // Layout and paint have independent lifetimes. Reading a layout value must not subscribe the paint pass.
    struct Properties final : aui::react::DependencyObserver {
        explicit Properties(AView& view) : view(view) {}
        AView& view;
        Fields fields;

        void invalidate() override {
            if (!view.mModifier.mState->pending) {
                view.setModifier(view.mModifier.chain());
            }
        }
    };
    AUnique<Properties> properties;

    // Children render between the two passes, so their property reads must stay outside both scopes.
    struct Overlay final : aui::react::DependencyObserver {
        explicit Overlay(AView& view) : view(view) {}
        void invalidate() override { view.redraw(); }
        AView& view;
    };
    AUnique<Overlay> overlay;

    // Most components start with the regular AView defaults. Only retain a snapshot for a non-default value.
    struct Original {
        glm::ivec2 fixed {}, minimum {}, maximum { -1, -1 }, expanding {};
        ABoxFields padding {}, margin {};
        int layoutSpacing = 0;
        bool enabled = true;
        Visibility visibility = Visibility::VISIBLE;
        aui::float_within_0_1 opacity = 1;
        float radius = 0;
        AOverflow overflow = AOverflow::VISIBLE;
        AOverflowMask mask = AOverflowMask::ROUNDED_RECT;
        AFloat floating = AFloat::NONE;
        AColor color;
        AOptional<ACursor> cursor;
        AFontStyle font { .font = nullptr };
    };
    AUnique<Original> original;
};

ModifierBinding::ModifierBinding() = default;
ModifierBinding::~ModifierBinding() = default;

ModifierBinding::State& ModifierBinding::ensure(AView& view) {
    if (!mState) {
        mState = std::make_unique<State>(view);
    }
    return *mState;
}

_<InteractionBinding> ModifierBinding::interactions() const noexcept {
    return mState ? mState->interactions : nullptr;
}

// A synchronous signal or drawing callback can replace its own chain. Finish reading its storage first.
void ModifierBinding::use(AView& view, auto&& callback) {
    if (mInUse) {
        callback();
        return;
    }
    mInUse = true;
    AUI_DEFER { mInUse = false; };
    callback();
    while (mState && mState->pending) {
        auto next = std::move(mState->pending);
        replace(view, std::move(*next));
    }
}

void ModifierBinding::set(AView& view, Modifier modifier) {
    if (mChain.empty() && modifier.empty()) {
        return;
    }
    if (mInUse) {
        ensure(view).pending = std::make_unique<Modifier>(std::move(modifier));
        return;
    }
    use(view, [&] { replace(view, std::move(modifier)); });
}

void ModifierBinding::reapply(AView& view) {
    if (!mChain.empty()) {
        use(view, [&] { apply(view); });
    }
}

void ModifierBinding::onLayoutAttached(AView& view) {
    if (mChain.data().fields[Fields::LAYOUT_SPACING]) {
        // The new layout has its own gap. Capture it before the next style pass reapplies the chain.
        updateFields(view, {}, Fields::LAYOUT_SPACING);
        view.AView::invalidateAssHelper();
    }
}

Fields ModifierBinding::observeProperties(AView& view, const Modifier& modifier) {
    auto fields = modifier.data().fields;
    if (modifier.data().hasReactiveProperties) {
        auto& properties = ensure(view).properties;
        if (!properties) {
            properties = std::make_unique<State::Properties>(view);
        }
        using Scope = aui::react::DependencyObserverScope;
        Scope reads(properties.get(), Scope::Mode::REUSE);
        for (const auto& element : modifier.data().elements) {
            if (const auto* reactive = element.target<Modifier::ReactiveElement>()) {
                fields = fields | reactive->fields();
            }
        }
        for (const auto& layout : modifier.data().layout) {
            fields = fields | layout().fields;
        }
        properties->fields = fields;
    } else if (mState) {
        mState->properties.reset();
    }
    return fields;
}

void ModifierBinding::replace(AView& view, Modifier modifier) {
    const auto before = mState && mState->properties ? mState->properties->fields : mChain.data().fields;
    const auto after = observeProperties(view, modifier);
    if (mChain.hasBackground() != modifier.hasBackground() || mChain.clickable() || modifier.clickable()) {
        if (auto container = dynamic_cast<AViewContainerBase*>(&view)) {
            container->invalidateHitTest();
        } else if (view.mParent) {
            view.mParent->invalidateHitTest();
        }
    }
    if (mChain.mData != modifier.mData && mState) {
        // Disconnect the old paint expression before releasing its captures.
        react::DependencyObserverScope reset(mState.get());
        mState->overlay.reset();
    }
    const bool changedParentData =
        mChain.weight() != modifier.weight() || mChain.absoluteOffset() != modifier.absoluteOffset();
    mChain = std::move(modifier);
    if (view.mParent && changedParentData) {
        view.mParent->requestLayout();
    }
    const auto& data = mChain.data();
    if (data.interactions) {
        auto& binding = ensure(view).interactions;
        if (!binding) {
            binding = _new<InteractionBinding>();
        }
    } else if (mState && mState->interactions) {
        auto removed = std::move(mState->interactions);
        removed->detach();
    }

    const auto wasApplyingStyles = std::exchange(view.mApplyingStyles, true);
    AUI_DEFER { view.mApplyingStyles = wasApplyingStyles; };
    updateFields(view, before, after);
    if (mState && data.renderBehind.empty() && data.renderAbove.empty() && !data.interactions &&
        !mState->properties && !mState->original && !mState->pending) {
        mState.reset();
    }
    if (!wasApplyingStyles && !(before - after).empty()) {
        view.applyStyleRules();
    }
    apply(view);
    view.commitStyle();
    view.redraw();
}

void ModifierBinding::apply(AView& view) {
    if (mChain.empty()) {
        return;
    }
    mChain.applyLayout(view);
    if (mState && mState->interactions &&
        mState->interactions->update(view, mChain) && view.mParent) {
        view.mParent->invalidateHitTest();
    }
    for (const auto& apply : mChain.data().elements) {
        apply(view);
        if (mState && mState->pending) {
            break;
        }
    }
}

void ModifierBinding::updateFields(AView& view, Fields before, Fields after) {
    if (before == after) {
        return;
    }
    const auto added = after - before;
    const auto removed = before - after;
    auto previous = mState ? std::move(mState->original) : nullptr;
    State::Original defaults;
    auto& original = previous ? *previous : defaults;
    bool keep = bool(previous);

    // Replacing a value in place must not momentarily reset it, especially for observable properties.
    auto resolve = [&](Fields::Field id, auto& saved, const auto& current) {
        if (added[id]) {
            keep |= saved != current;
            saved = current;
        }
        return removed[id] ? saved : current;
    };
    using enum Fields::Field;
    auto dimensions = [&](auto x, auto y, auto& saved, glm::ivec2 current) {
        return glm::ivec2 { resolve(x, saved.x, current.x), resolve(y, saved.y, current.y) };
    };
    const auto fixed = dimensions(FIXED_WIDTH, FIXED_HEIGHT, original.fixed, view.mFixedSize);
    const auto minimum = dimensions(MIN_WIDTH, MIN_HEIGHT, original.minimum, view.mMinSize);
    const auto maximum = dimensions(MAX_WIDTH, MAX_HEIGHT, original.maximum, view.mMaxSize);
    const auto expanding = dimensions(EXPANDING_X, EXPANDING_Y, original.expanding, view.mExpanding);
    if (fixed != view.mFixedSize) {
        view.setFixedSize(fixed);
    }
    if (minimum != view.mMinSize) {
        view.setMinSize(minimum);
    }
    if (maximum != view.mMaxSize) {
        view.setMaxSize(maximum);
    }
    if (expanding != view.mExpanding) {
        view.setExpanding(expanding);
    }
    auto edges = [&](auto& saved, ABoxFields current, auto left, auto top, auto right, auto bottom) {
        current.left = resolve(left, saved.left, current.left);
        current.top = resolve(top, saved.top, current.top);
        current.right = resolve(right, saved.right, current.right);
        current.bottom = resolve(bottom, saved.bottom, current.bottom);
        return current;
    };
    const auto padding = edges(original.padding, view.mPadding, PADDING_LEFT, PADDING_TOP, PADDING_RIGHT, PADDING_BOTTOM);
    const auto margin = edges(original.margin, view.mMargin, MARGIN_LEFT, MARGIN_TOP, MARGIN_RIGHT, MARGIN_BOTTOM);
    if (padding != view.mPadding) {
        view.setPadding(padding);
    }
    if (margin != view.mMargin) {
        view.setMargin(margin);
    }

    auto property = [&](auto id, auto& saved, const auto& current, auto setter) {
        const auto value = resolve(id, saved, current);
        if (removed[id]) {
            (view.*setter)(value);
        }
    };
    property(ENABLED, original.enabled, view.mDirectlyEnabled, &AView::setEnabled);
    property(VISIBILITY, original.visibility, view.mVisibility, &AView::setVisibility);
    property(OPACITY, original.opacity, view.mOpacity, &AView::setOpacity);
    property(BORDER_RADIUS, original.radius, view.mBorderRadius, &AView::setBorderRadius);
    property(VIEW_OVERFLOW, original.overflow, view.mOverflow, &AView::setOverflow);
    property(OVERFLOW_MASK, original.mask, view.mOverflowMask, &AView::setOverflowMask);
    property(FLOATING, original.floating, view.mFloating, &AView::setFloating);
    property(TEXT_COLOR, original.color, view.mTextColor, &AView::setTextColor);
    if (added[CURSOR]) {
        original.cursor = view.mCursor;
        keep = true;
    } else if (removed[CURSOR]) {
        view.setCursor(original.cursor);
    }

    if (added[LAYOUT_SPACING] || removed[LAYOUT_SPACING]) {
        if (auto container = dynamic_cast<AViewContainerBase*>(&view)) {
            if (const auto& layout = container->getLayout()) {
                const auto spacing = resolve(LAYOUT_SPACING, original.layoutSpacing, layout->getSpacing());
                if (removed[LAYOUT_SPACING]) {
                    layout->setSpacing(spacing);
                }
            }
        }
    }

    if (auto fontView = dynamic_cast<IFontView*>(&view)) {
        auto& current = fontView->getFontStyle();
        auto& saved = original.font;
        current.font = resolve(FONT, saved.font, current.font);
        current.size = resolve(FONT_SIZE, saved.size, current.size);
        current.fontRendering = resolve(FONT_RENDERING, saved.fontRendering, current.fontRendering);
        current.letterSpacing = resolve(LETTER_SPACING, saved.letterSpacing, current.letterSpacing);
        current.lineSpacing = resolve(LINE_SPACING, saved.lineSpacing, current.lineSpacing);
        current.align = resolve(TEXT_ALIGN, saved.align, current.align);
    }
    if (keep && !after.empty()) {
        ensure(view).original = previous ? std::move(previous) : std::make_unique<State::Original>(std::move(defaults));
    }
}

void ModifierBinding::drawBehind(AView& view, ARenderContext ctx) {
    const auto& data = mChain.data();
    if (data.renderBehind.empty() && !(data.interactions && data.interactions->indication)) {
        view.drawBackground(ctx);
        return;
    }
    use(view, [&] {
        react::DependencyObserverScope paint(mState.get(), [&]() -> auto& { return ensure(view); });
        for (const auto& layer : data.renderBehind) {
            layer.paint(ctx, view, mChain.insets(layer.depth));
        }
        view.drawBackground(ctx);
        if (auto binding = interactions()) {
            binding->draw(ctx.render, view.getSize());
        }
    });
}

void ModifierBinding::drawAbove(AView& view, ARenderContext ctx) {
    if (mChain.empty() || mChain.data().renderAbove.empty()) {
        return;
    }
    use(view, [&] {
        auto observer = mState ? mState->overlay.get() : nullptr;
        react::DependencyObserverScope paint(observer, [&]() -> auto& {
            auto& overlay = ensure(view).overlay;
            overlay = std::make_unique<State::Overlay>(view);
            return *overlay;
        });
        const auto& layers = mChain.data().renderAbove;
        for (auto i = layers.rbegin(); i != layers.rend(); ++i) {
            i->paint(ctx, view, mChain.insets(i->depth));
        }
    });
}
}   // namespace aui::detail
