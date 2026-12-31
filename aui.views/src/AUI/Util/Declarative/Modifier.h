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
#include <concepts>
#include <optional>
#include <AUI/Util/AMetric.h>
#include <functional>
#include <AUI/Common/SharedPtr.h>
#include <AUI/Common/APropertyPrecomputed.h>
#include "AUI/Common/ASmallVector.h"
#include "AUI/Render/ARenderContext.h"
#include "AUI/Geometry2D/ARect.h"

#include <utility>

class AView;

namespace aui {
class Indication;
namespace detail {
struct InteractionOptions;
class InteractionBinding;
}
}

namespace ass {
/** Position a child relative to the content origin of an Absolute container. */
struct AbsoluteOffset {
    AMetric x {};
    AMetric y {};
    bool operator==(const AbsoluteOffset&) const = default;
};


struct Clickable;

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

    [[nodiscard]] bool clickable() const noexcept { return mData && mData->clickable; }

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

    Modifier& then(Element element) {
        writable().elements << std::move(element);
        return *this;
    }

    Modifier& then(detail::ModifierFields fields, Element element) {
        auto& data = writable();
        data.fields = data.fields | fields;
        data.elements << std::move(element);
        return *this;
    }

    /** Properties read while drawing automatically request a repaint when they change. */
    Modifier& renderBehind(RenderCallback callback) {
        writable().renderBehind << std::move(callback);
        return *this;
    }

    /** Paint the component's background instead of the default stylesheet fill. */
    Modifier& background(RenderCallback callback) {
        auto& data = writable();
        data.hasBackground = true;
        data.renderBehind << std::move(callback);
        return *this;
    }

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
        auto& data = prefix.writable();
        data.hasBackground |= Paint::IS_BACKGROUND;
        data.renderBehind << [evaluate = std::move(paint.expression)](RenderCtx ctx) {
            evaluate().draw(ctx);
        };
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
        auto& data = prefix.writable();
        data.hasReactiveProperties = true;
        data.elements << ReactiveElement {
            .fields = [property] { return property->value().modifierFields(); },
            .apply = [property = std::move(property)](AView& view) { property->value().apply(view); },
        };
        return prefix;
    }

    friend Modifier operator|(Modifier modifier, AbsoluteOffset value) {
        modifier.writable().absoluteOffset = value;
        return modifier;
    }

    [[nodiscard]] bool hasBackground() const noexcept { return mData && mData->hasBackground; }

    template <class T>
        requires std::same_as<T, Modifier>
    friend Modifier operator|(Modifier prefix, T suffix) {
        if (prefix.empty()) {
            return suffix;
        }
        if (!suffix.empty()) {
            auto& target = prefix.writable();
            target.fields = target.fields | suffix.mData->fields;
            target.hasBackground |= suffix.hasBackground();
            if (suffix.mData->absoluteOffset) {
                target.absoluteOffset = suffix.mData->absoluteOffset;
            }
            if (suffix.mData->interactions) {
                prefix.appendInteractions(suffix);
            }
            target.hasReactiveProperties |= suffix.mData->hasReactiveProperties;
            for (const auto& element : suffix.mData->elements) {
                target.elements << element;
            }
            for (const auto& callback : suffix.mData->renderBehind) {
                target.renderBehind << callback;
            }
        }
        return prefix;
    }

private:
    friend class ::AView;
    friend class aui::detail::InteractionBinding;
    friend API_AUI_VIEWS Modifier operator|(Modifier modifier, Clickable clickable);

    friend struct aui::detail::InteractionOptions;
    using IndicationFactory = std::function<AUnique<aui::Indication>(AView&, AUnique<aui::Indication>)>;
    API_AUI_VIEWS Modifier& setIndicationFactory(IndicationFactory factory);
    aui::detail::InteractionOptions& writableInteractions();
    API_AUI_VIEWS void appendInteractions(const Modifier& suffix);

    struct ReactiveElement {
        std::function<detail::ModifierFields()> fields;
        Element apply;
        void operator()(AView& view) const {
            aui::react::DependencyObserverScope isolate(nullptr);
            apply(view);
        }
    };

    struct Data {
        std::optional<AbsoluteOffset> absoluteOffset;
        detail::ModifierFields fields;
        bool hasBackground = false;
        bool clickable = false;
        bool hasReactiveProperties = false;
        AArc<aui::detail::InteractionOptions> interactions;
        ASmallVector<Element, 4> elements;
        ASmallVector<RenderCallback, 2> renderBehind;
    };

    AArc<Data> mData;

    Data& writable() {
        if (!mData) {
            mData = _new<Data>();
        } else if (mData.use_count() > 1) {
            mData = _new<Data>(*mData);
        }
        return *mData;
    }

    [[nodiscard]] const Data& data() const {
        static const Data empty;
        return mData ? *mData : empty;
    }
};
}   // namespace ass
