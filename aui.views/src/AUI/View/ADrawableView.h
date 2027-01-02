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
// Created by alex2 on 23.10.2020.
//

#pragma once

#include <AUI/Common/AOptional.h>
#include <AUI/Image/IDrawable.h>
#include <AUI/Url/AUrl.h>
#include <AUI/Util/Declarative/Containers.h>
#include <AUI/Util/Declarative/Contracts.h>
#include "AView.h"

/**
 * ---
 * title: Images
 * icon: material/image
 * ---
 *
 * @brief Simple view to draw images.
 *
 * ![](imgs/views/ADrawableView.png)
 *
 * @ingroup views_indication
 * @details
 * ADrawableView brings you more control over the drawable. This is useful for drawables with extended interface
 * (i.e., AAnimatedImage).
 *
 *
 * The sizing and positioning acts like ass::BackgroundImage. Moreover, these rules are taken from ass::BackgroundImage
 * applied to ADrawableView:
 * ```cpp
 * auto drawable = IDrawable::fromUrl(":animation.webp");
 * _new<ADrawableView>(drawable) AUI_OVERRIDE_STYLE {
 *   BackgroundImage({}, {}, {}, Sizing::COVER), // <- drawable is sized and positioned as with COVER.
 * };
 * ```
 *
 * When applying ass::BackgroundImage, do not pass url to it, it's redundant for ADrawableView and would cause a debug
 * error.
 *
 * ## Build an icon for your UI kit
 *
 * Copy `aui::Icon` to implement a project-specific resource lookup or to select an image from reactive state.
 *
 * <!-- aui:component aui.views/src/AUI/View/ADrawableView.h Icon_component -->
 */
class API_AUI_VIEWS ADrawableView : public AView {
public:
    /**
     * @brief Create an instance with the URL of a image resource.
     * @param url URL to the image resource.
     */
    explicit ADrawableView(const AUrl& url);

    /**
     * @brief Drawable property.
     */
    auto drawable() const {
        return APropertyDef {
            this,
            &ADrawableView::getDrawable,
            &ADrawableView::setDrawable,
            mDrawableChanged,
        };
    }

    /**
     * @brief Create an instance from the given drawable.
     * @param drawable The IDrawable to be rendered.
     */
    explicit ADrawableView(_<IDrawable> drawable);
    ADrawableView();
    ~ADrawableView() override = default;
    void render(ARenderContext context) override;

    void setDrawable(const _<IDrawable>& drawable) {
        mDrawable = drawable;
        redraw();
    }

    [[nodiscard]]
    const _<IDrawable>& getDrawable() const noexcept {
        return mDrawable;
    }

private:
    _<IDrawable> mDrawable;
    emits<_<IDrawable>> mDrawableChanged;
};

template <aui::derived_from<ADrawableView> T>
struct ADataBindingDefault<T, _<IDrawable>> {
public:
    static auto property(const _<ADrawableView>& view) { return view->drawable(); }

    static void setup(const _<ADrawableView>& view) {}

    static auto getSetter() { return &ADrawableView::setDrawable; }
};

class ADrawableIconView : public ADrawableView {
public:
    using ADrawableView::ADrawableView;
    ~ADrawableIconView() override = default;
};

namespace declarative {

/**
 * <!-- aui:no_dedicated_page -->
 * @details
 * Accepts an url (`Icon { ":img/logo.svg" }`), a drawable, or a [reactive] expression that evaluates to either of
 * them:
 *
 * ```cpp
 * Icon { AUI_REACT(*expanded ? ":img/expanded.svg" : ":img/collapsed.svg") }
 * ```
 */
struct Icon : aui::ui_building::view<ADrawableIconView> {
    using aui::ui_building::view<ADrawableIconView>::view;

    /**
     * @brief Icon that follows a [reactive] expression of an url or a drawable.
     */
    template <typename F>
    Icon(aui::react::Expression<F>&& expression) : Icon(contract::In<_<IDrawable>>(toDrawable(std::move(expression)))) {}

    /**
     * @brief Icon that shows a drawable, possibly reactive.
     */
    Icon(contract::In<_<IDrawable>> drawable) : aui::ui_building::view<ADrawableIconView>() {
        auto view = (*this)();
        std::move(drawable).bindTo(AUI_SLOT(view)::setDrawable);
    }

private:
    template <typename F>
    static auto toDrawable(aui::react::Expression<F>&& expression) {
        if constexpr (std::is_convertible_v<std::invoke_result_t<F&>, AUrl>) {
            return aui::react::makeExpression([f = std::move(expression.expression)]() -> _<IDrawable> {
                return IDrawable::fromUrl(f());
            });
        } else {
            return std::move(expression);
        }
    }
};
}   // namespace declarative

namespace aui {
/**
 * @brief An icon loaded from a URL or drawn from a provided drawable.
 */
/// [Icon_component]
struct Icon {
    contract::In<Modifier> modifier;
    AOptional<contract::In<AUrl>> url;
    contract::In<_<IDrawable>> drawable = _<IDrawable> {};

    static _<ADrawableIconView> render(Icon p) {
        auto view = _new<ADrawableIconView>();
        if (p.url) {
            std::move(*p.url).bindTo(view, [target = view.get()](const AUrl& url) {
                target->setDrawable(IDrawable::fromUrl(url));
            });
        } else {
            std::move(p.drawable).bindTo(AUI_SLOT(view)::setDrawable);
        }
        return aui::withModifier(std::move(view), std::move(p.modifier));
    }
};
/// [Icon_component]
using Image = Icon;
}   // namespace aui
