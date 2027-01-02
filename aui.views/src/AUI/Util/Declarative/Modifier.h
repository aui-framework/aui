// AUI Framework - Declarative UI toolkit for modern C++20
// Copyright (C) 2020-2025 Alex2772 and Contributors
//
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include "ModifierFields.h"
#include <AUI/ASS/AShape.h>
#include <concepts>
#include <optional>
#include <AUI/Util/AMetric.h>
#include <functional>
#include <AUI/Common/SharedPtr.h>
#include <AUI/Common/APropertyPrecomputed.h>
#include "AUI/Render/ARenderContext.h"

#include <utility>

class AView;
struct ABoxFields;

namespace aui {
using RoundedCornerShape = ass::AShapeRoundedRectangle;

class Indication;
namespace detail {
struct InteractionOptions;
class InteractionBinding;
class ModifierBinding;
}
}

namespace ass {
/** Position a child relative to the content origin of an Absolute container. */
struct AbsoluteOffset {
    AMetric x {};
    AMetric y {};
    bool operator==(const AbsoluteOffset&) const = default;
};

/** Positive relative share of the available space along the main axis of a linear layout. */
struct Weight {
    float value;
};

struct Clickable;
struct Padding;
struct FixedSize;
struct MinSize;
struct MaxSize;

/**
 * @brief An ordered chain of layout properties and drawing callbacks.
 * @details
 * Copies share storage until a chain is extended. Start with a single property or
 * combine reusable chains with `|`. Drawing callbacks run in insertion order.
 */
class Modifier {
public:
    using Element = std::function<void(AView&)>;

    /** Mount Effect(view, config) per view. Return true from an optional update(config) to keep the instance. */
    template <class Effect, class Config>
    Modifier& indication(Config config) {
        using Instance = AUnique<aui::Indication>;
        return setIndicationFactory([config = std::move(config)](AView& view, auto previous) -> Instance {
            if constexpr (requires(Effect& effect) { effect.update(config); }) {
                if (auto effect = _cast<Effect>(previous); effect && effect->update(config)) {
                    return previous;
                }
            }
            return std::make_unique<Effect>(view, config);
        });
    }

    [[nodiscard]] API_AUI_VIEWS bool clickable() const noexcept;
    [[nodiscard]] API_AUI_VIEWS float weight() const noexcept;
    [[nodiscard]] API_AUI_VIEWS std::optional<AbsoluteOffset> absoluteOffset() const noexcept;

    /**
     * @brief Render context passed to renderBehind callbacks.
     * @details
     * Extends ARenderContext with layout information about the view being drawn,
     * so that render callbacks no longer need a direct reference to AView.
     * Inspired by DrawScope in Jetpack Compose.
     */
    struct RenderCtx : ARenderContext {
        /**
         * @brief The bounding rect size of the view in its local coordinate space.
         */
        glm::uvec2 size;

        /**
         * @brief Optional pointer to the view being rendered.
         * @details
         * Provided as an escape hatch for callbacks that must access view-specific state
         * (e.g. text rendering helpers). Prefer using `size` and `render` directly.
         * May be null in unit-test / off-screen contexts.
         */
        AView* view = nullptr;
    };

    /**
     * @brief Callback type for renderBehind.
     * @details
     * Receives a RenderCtx instead of AView& so that the callback is decoupled
     * from the view hierarchy.  All geometry needed for drawing (size, etc.) is
     * available through RenderCtx::rect; the renderer is available through
     * ARenderContext::render.
     */
    using RenderCallback = std::function<void(RenderCtx ctx)>;

    Modifier() = default;

    template <class P>
        requires (!std::same_as<P, Modifier>) && requires(Modifier m, P p) {
            { operator|(std::move(m), std::move(p)) } -> std::same_as<Modifier>;
        }
    Modifier(P property) : Modifier(Modifier {} | std::move(property)) {}

    [[nodiscard]] bool empty() const noexcept { return !mData; }

    API_AUI_VIEWS Modifier& then(Element element);
    API_AUI_VIEWS Modifier& then(detail::ModifierFields fields, Element element);

    /** Properties read while drawing automatically request a repaint when they change. */
    API_AUI_VIEWS Modifier& renderBehind(RenderCallback callback);

    /** Paint above the content and children, unwinding the chain from the inside out. */
    API_AUI_VIEWS Modifier& renderAbove(RenderCallback callback);

    /** Paint the component's background instead of the default stylesheet fill. */
    API_AUI_VIEWS Modifier& renderBackground(RenderCallback callback);

    /**
     * @brief Evaluate a paint property at draw time. Its dependencies request a repaint only.
     * @details
     * Keep layout properties outside the expression, e.g.
     * `Modifier {} | Padding { 12_dp } | AUI_REACT(SolidFill { *color })`.
     */
    template <class F, class Paint = std::remove_cvref_t<std::invoke_result_t<F>>>
        requires requires(const Paint& paint, RenderCtx ctx) {
            paint.draw(ctx);
            Paint::IS_BACKGROUND;
        }
    friend Modifier operator|(Modifier prefix, aui::react::Expression<F> paint) {
        auto draw = [evaluate = std::move(paint.expression)](RenderCtx ctx) { evaluate().draw(ctx); };
        if constexpr (requires { requires Paint::DRAW_ABOVE; }) {
            prefix.renderAbove(std::move(draw));
        } else if constexpr (Paint::IS_BACKGROUND) {
            prefix.renderBackground(std::move(draw));
        } else {
            prefix.renderBehind(std::move(draw));
        }
        return prefix;
    }

    /** Update a property in place. The expression can change which axes or edges the property owns. */
    template <class F, class Property = std::remove_cvref_t<std::invoke_result_t<F>>>
        requires requires(const Property& property, AView& view) {
            { property.modifierFields() } -> std::same_as<detail::ModifierFields>;
            property.apply(view);
        }
    friend Modifier operator|(Modifier prefix, aui::react::Expression<F> expression) {
        auto property = _new<APropertyPrecomputed<Property>>(std::move(expression));
        if constexpr (requires(const Property& p, Box& box) { resolve(p, box); }) {
            prefix.appendReactiveLayout([property = std::move(property)](Box& box) {
                resolve(property->value(), box);
            });
        } else {
            auto fields = [property] { return property->value().modifierFields(); };
            prefix.appendReactiveElement(
                std::move(fields),
                [property = std::move(property)](AView& view) { property->value().apply(view); });
        }
        return prefix;
    }

    friend API_AUI_VIEWS Modifier operator|(Modifier modifier, AbsoluteOffset value);

    [[nodiscard]] API_AUI_VIEWS bool hasBackground() const noexcept;

    template <class T>
        requires std::same_as<T, Modifier>
    friend Modifier operator|(Modifier prefix, T suffix) {
        return merge(std::move(prefix), std::move(suffix));
    }

private:
    friend class ::AView;
    friend class aui::detail::InteractionBinding;
    friend class aui::detail::ModifierBinding;
    friend API_AUI_VIEWS Modifier operator|(Modifier modifier, Clickable clickable);

    friend struct aui::detail::InteractionOptions;
    using IndicationFactory = std::function<AUnique<aui::Indication>(AView&, AUnique<aui::Indication>)>;
    API_AUI_VIEWS Modifier& setIndicationFactory(IndicationFactory factory);
    aui::detail::InteractionOptions& writableInteractions();
    API_AUI_VIEWS void appendInteractions(const Modifier& suffix);

    struct Box;
    struct Data;
    struct Draw;
    struct Layout;
    struct ReactiveElement;

    // The callback can resolve a property without needing the definition of Box in this header.
    using LayoutResolver = std::function<void(Box&)>;

    static API_AUI_VIEWS Modifier merge(Modifier prefix, Modifier suffix);
    friend API_AUI_VIEWS Modifier operator|(Modifier modifier, Weight weight);
    static API_AUI_VIEWS void resolve(const Padding& value, Box& box);
    static API_AUI_VIEWS void resolve(const FixedSize& value, Box& box);
    static API_AUI_VIEWS void resolve(const MinSize& value, Box& box);
    static API_AUI_VIEWS void resolve(const MaxSize& value, Box& box);
    friend API_AUI_VIEWS Modifier operator|(Modifier, Padding);
    friend API_AUI_VIEWS Modifier operator|(Modifier, FixedSize);
    friend API_AUI_VIEWS Modifier operator|(Modifier, MinSize);
    friend API_AUI_VIEWS Modifier operator|(Modifier, MaxSize);

    void appendBox(const Padding& value);
    void appendBox(const FixedSize& value);
    void appendBox(const MinSize& value);
    void appendBox(const MaxSize& value);
    void addBox(const auto& value);

    API_AUI_VIEWS void appendReactiveLayout(LayoutResolver resolve);
    API_AUI_VIEWS void appendReactiveElement(std::function<detail::ModifierFields()> fields, Element apply);

    [[nodiscard]] ABoxFields insets(std::size_t depth) const;
    void applyLayout(AView& view) const;

    AArc<Data> mData;
    Data& writable();
    [[nodiscard]] const Data& data() const;
};
}   // namespace ass

namespace aui {
using ass::Modifier;
}   // namespace aui
