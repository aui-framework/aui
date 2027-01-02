// AUI Framework - Declarative UI toolkit for modern C++20
// Copyright (C) 2020-2025 Alex2772 and Contributors
//
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

//
// Created by alex2772 on 12/5/25.
//

#include "ModifierData.h"

#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/MaxSize.h>
#include <AUI/ASS/Property/MinSize.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/View/AView.h>

#include <cmath>

namespace ass {
Modifier::Data& Modifier::writable() {
    if (!mData) {
        mData = _new<Data>();
    } else if (mData.use_count() > 1) {
        mData = _new<Data>(*mData);
    }
    return *mData;
}

const Modifier::Data& Modifier::data() const {
    static const Data empty;
    return mData ? *mData : empty;
}

bool Modifier::clickable() const noexcept { return mData && mData->clickable; }

float Modifier::weight() const noexcept { return mData ? mData->weight : 0.f; }

std::optional<AbsoluteOffset> Modifier::absoluteOffset() const noexcept {
    return mData ? mData->absoluteOffset : std::nullopt;
}

bool Modifier::hasBackground() const noexcept { return mData && mData->hasBackground; }

Modifier& Modifier::then(Element element) {
    writable().elements << std::move(element);
    return *this;
}

Modifier& Modifier::then(detail::ModifierFields fields, Element element) {
    auto& data = writable();
    data.fields = data.fields | fields;
    data.elements << std::move(element);
    return *this;
}

Modifier& Modifier::renderBehind(RenderCallback callback) {
    auto& data = writable();
    data.renderBehind << Draw { data.layout.size(), std::move(callback) };
    return *this;
}

Modifier& Modifier::renderAbove(RenderCallback callback) {
    auto& data = writable();
    data.renderAbove.push_back({ data.layout.size(), std::move(callback) });
    return *this;
}

Modifier& Modifier::renderBackground(RenderCallback callback) {
    writable().hasBackground = true;
    return renderBehind(std::move(callback));
}

void Modifier::appendReactiveLayout(LayoutResolver resolve) {
    auto& data = writable();
    data.hasReactiveProperties = true;
    data.layout << Layout { std::move(resolve) };
}

void Modifier::appendReactiveElement(std::function<detail::ModifierFields()> fields, Element apply) {
    auto& data = writable();
    data.hasReactiveProperties = true;
    data.elements << ReactiveElement { .fields = std::move(fields), .apply = std::move(apply) };
}

Modifier operator|(Modifier modifier, AbsoluteOffset value) {
    modifier.writable().absoluteOffset = value;
    return modifier;
}

Modifier operator|(Modifier modifier, Weight weight) {
    const bool valid = std::isfinite(weight.value) && weight.value > 0.f;
    AUI_ASSERTX(valid, "weight must be finite and positive");
    if (valid) {
        modifier.writable().weight = weight.value;
    }
    return modifier;
}

Modifier Modifier::merge(Modifier prefix, Modifier suffix) {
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
        if (suffix.mData->weight > 0) {
            target.weight = suffix.mData->weight;
        }
        if (suffix.mData->interactions) {
            prefix.appendInteractions(suffix);
        }
        target.hasReactiveProperties |= suffix.mData->hasReactiveProperties;
        for (const auto& element : suffix.mData->elements) {
            target.elements << element;
        }
        for (const auto& draw : suffix.mData->renderBehind) {
            target.renderBehind << Draw { target.layout.size() + draw.depth, draw.callback };
        }
        for (const auto& draw : suffix.mData->renderAbove) {
            target.renderAbove.push_back({ target.layout.size() + draw.depth, draw.callback });
        }
        for (const auto& layout : suffix.mData->layout) {
            target.layout << layout;
        }
    }
    return prefix;
}

namespace {
int pixels(const unset_wrap<AMetric>& value) {
    return int(std::floor(value.orDefault(0_px).getValuePx() + 0.5f));
}

glm::ivec2 dimensions(const auto& value) {
    return { pixels(value.width), pixels(value.height) };
}

ABoxFields add(ABoxFields a, ABoxFields b) {
    return { .left = a.left + b.left, .right = a.right + b.right, .top = a.top + b.top, .bottom = a.bottom + b.bottom };
}
}   // namespace

void Modifier::resolve(const Padding& value, Box& box) {
    box = {
        .fields = value.modifierFields(),
        .padding = {
            .left = pixels(value.left),
            .right = pixels(value.right),
            .top = pixels(value.top),
            .bottom = pixels(value.bottom),
        },
    };
}

void Modifier::resolve(const FixedSize& value, Box& box) {
    box = { .fields = value.modifierFields(), .size = dimensions(value) };
}

void Modifier::resolve(const MinSize& value, Box& box) {
    box = { .fields = value.modifierFields(), .size = dimensions(value) };
}

void Modifier::resolve(const MaxSize& value, Box& box) {
    box = { .fields = value.modifierFields(), .size = dimensions(value) };
}

void Modifier::addBox(const auto& value) {
    auto& data = writable();
    data.fields = data.fields | value.modifierFields();
    data.layout << Layout { [value](Box& box) { resolve(value, box); } };
}

void Modifier::appendBox(const Padding& value) { addBox(value); }

void Modifier::appendBox(const FixedSize& value) { addBox(value); }

void Modifier::appendBox(const MinSize& value) { addBox(value); }

void Modifier::appendBox(const MaxSize& value) { addBox(value); }

ABoxFields Modifier::insets(std::size_t depth) const {
    ABoxFields result;
    for (std::size_t i = 0; i < depth; ++i) {
        result = add(result, data().layout[i]().padding);
    }
    return result;
}

void Modifier::applyLayout(AView& view) const {
    if (data().layout.empty()) {
        return;
    }
    aui::react::DependencyObserverScope isolate(nullptr);
    using Fields = detail::ModifierFields;
    using enum Fields::Field;
    Fields seen;
    ABoxFields inset;
    auto fixed = view.getFixedSize();
    auto minimum = view.getMinSize();
    auto maximum = view.getMaxSize();
    // Translate each constraint to the outer view's coordinates. The first fixed size on an axis
    // consumes its freedom. Later padding reduces available content inside that size.
    for (const auto& step : data().layout) {
        const auto box = step();
        const auto size = box.size + inset.occupiedSize();
        auto axis = [&](int i, auto exact, auto min, auto max) {
            const auto constrain = [&](int v) {
                if (seen[min]) {
                    v = std::max(v, minimum[i]);
                }
                if (seen[max] && maximum[i] >= 0) {
                    v = std::min(v, maximum[i]);
                }
                return v;
            };
            if (box.fields[exact] && !seen[exact]) {
                fixed[i] = constrain(size[i]);
            }
            if (box.fields[min]) {
                minimum[i] = constrain(size[i]);
                if (seen[exact]) {
                    minimum[i] = std::min(minimum[i], fixed[i]);
                }
            }
            if (box.fields[max]) {
                maximum[i] = box.size[i] < 0 ? (seen[max] ? maximum[i] : -1) : constrain(size[i]);
                if (seen[exact] && maximum[i] >= 0) {
                    maximum[i] = std::max(maximum[i], fixed[i]);
                }
            }
        };
        axis(0, FIXED_WIDTH, MIN_WIDTH, MAX_WIDTH);
        axis(1, FIXED_HEIGHT, MIN_HEIGHT, MAX_HEIGHT);
        inset = add(inset, box.padding);
        seen = seen | box.fields;
    }
    auto padding = view.getPadding();
    if (seen[PADDING_LEFT]) {
        padding.left = inset.left;
    }
    if (seen[PADDING_TOP]) {
        padding.top = inset.top;
    }
    if (seen[PADDING_RIGHT]) {
        padding.right = inset.right;
    }
    if (seen[PADDING_BOTTOM]) {
        padding.bottom = inset.bottom;
    }
    if (padding != view.getPadding()) {
        view.setPadding(padding);
    }
    if (minimum != view.getMinSize()) {
        view.setMinSize(minimum);
    }
    if (maximum != view.getMaxSize()) {
        view.setMaxSize(maximum);
    }
    if (fixed != view.getFixedSize()) {
        view.setFixedSize(fixed);
    }
}
}   // namespace ass
