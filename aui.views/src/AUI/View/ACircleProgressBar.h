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

#include <AUI/Util/Declarative/Component.h>

#include <AUI/View/AViewContainer.h>
#include <AUI/Traits/values.h>
#include <AUI/Util/ADataBinding.h>
#include "AUI/Util/Declarative/Contracts.h"

/**
 * @brief A circle-shaped progress bar.
 *
 * ![](imgs/views/ACircleProgressBar.png)
 *
 * @ingroup views_indication
 * @details
 * A progress bar is used to express a long operation (i.e. file copy) with known progress and reassure the user that
 * application is still running.
 *
 * Use `aui::CircleProgressBar` for circular progress. Copy this component into your own UI kit to change
 * how the indicator reads or presents the progress.
 *
 * <!-- aui:component aui.views/src/AUI/View/ACircleProgressBar.h CircleProgressBar_component -->
 */
class API_AUI_VIEWS ACircleProgressBar: public AViewContainerBase {
public:
    class Inner: public AView {
    public:
        ~Inner() override;
    };
    ~ACircleProgressBar() override;

    /**
     * Set progress bar value.
     * @param value progress value, where `0.0f` = 0%, `1.0f` = 100%
     */
    void setValue(aui::float_within_0_1 value) {
        mValue = value;
        redraw();

        emit valueChanged(value);
    }

    [[nodiscard]]
    auto value() const noexcept {
        return APropertyDef {
            this,
            &ACircleProgressBar::mValue,
            &ACircleProgressBar::setValue,
            valueChanged,
        };
    }

    [[nodiscard]]
    const _<Inner>& innerView() const noexcept {
        return mInner;
    }

public:
    ACircleProgressBar();

    void render(ARenderContext context) override;

private:
    aui::float_within_0_1 mValue = 0.f;
    _<Inner> mInner;


signals:
    emits<aui::float_within_0_1> valueChanged;
};

namespace declarative {
/**
 * <!-- aui:no_dedicated_page -->
 */
struct CircleProgressBar {
    /**
     * @brief Current progress value.
     * @details
     * Where `0.0f` = 0%, `1.0f` = 100%
     */
    contract::In<aui::float_within_0_1> progress;

    API_AUI_VIEWS _<AView> operator()();
};
}

namespace aui {
/**
 * @brief A circular indicator for progress in the range from zero to one.
 */
/// [CircleProgressBar_component]
struct CircleProgressBar {
    ModifierArg modifier;
    contract::In<float_within_0_1> progress = 0.f;

    static _<ACircleProgressBar> render(CircleProgressBar p) {
        auto view = _new<ACircleProgressBar>();
        std::move(p.progress).bindTo(AUI_SLOT(view)::setValue);
        std::move(p.modifier).bindTo(AUI_SLOT(view)::setModifier);
        return view;
    }
};
/// [CircleProgressBar_component]
}   // namespace aui
