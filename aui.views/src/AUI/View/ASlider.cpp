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
// Created by Alex2772 on 3/23/2023.
//

#include "ASlider.h"
#include <AUI/Util/Declarative/Containers.h>
#include "AUI/Common/AObject.h"

namespace {
class SliderHandleWrapper: public AViewContainerBase {
public:
    SliderHandleWrapper(_<AView> handle) : mHandle(aui::Centered {} += { std::move(handle) }) { addView(mHandle); }

    void onPointerMove(glm::vec2 pos, const APointerMoveEvent& event) override {
        AViewContainerBase::onPointerMove(pos, event);
        if (!isPressed(event.pointerIndex)) {
            return;
        }
        emit valueChanged(pos.x / float(getSize().x));
    }

    void onPointerPressed(const APointerPressedEvent& event) override {
        AViewContainerBase::onPointerPressed(event);
        emit valueChanged(event.position.x / float(getSize().x));
    }

    bool consumesClick(const glm::ivec2& pos) override {
        return true;
    }

    void setValue(aui::float_within_0_1 value) {
        mValue = value;
        requestLayout();
    }

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int) override {
        auto minMax = mHandle->computeMinMaxAxis();
        return {
            .min = minMax.min,
            .max = minMax.max,
        };
    }

    emits<aui::float_within_0_1> valueChanged;

protected:
    void onLayout(glm::ivec2 size) override {
        auto handleSize = mHandle->measure(AConstraints::fixedBlock(size.y));
        mHandle->layout({size.x * mValue - handleSize.x / 2.f, 0}, { handleSize.x, size.y });
    }

private:
    _<AView> mHandle;
    aui::float_within_0_1 mValue = 0;
};

}

_<AViewContainer> aui::makeSlider(
    contract::In<float_within_0_1> value, std::function<void(float_within_0_1)> onValueChanged, _<AView> track,
    _<AView> handle) {
    auto handleWrapper = _new<SliderHandleWrapper>(std::move(handle));
    std::move(value).bindTo(AUI_SLOT(handleWrapper)::setValue);
    if (onValueChanged) {
        AObject::connect(handleWrapper->valueChanged, AObject::GENERIC_OBSERVER, std::move(onValueChanged));
    }
    handleWrapper->setExpanding({ 2, 2 });
    return Stacked {} += {
        std::move(track),
        std::move(handleWrapper),
    };
}

_<AView> declarative::Slider::defaultTrack(const contract::In<aui::float_within_0_1>& value) {
    return aui::Slider::defaultTrack(value);
}

_<AView> declarative::Slider::defaultHandle() { return aui::Slider::defaultHandle(); }

_<AView> declarative::Slider::operator()() {
    track->setExpanding({ 1, 0 });
    return aui::makeSlider(std::move(value), std::move(onValueChanged), std::move(track), std::move(handle));
}
