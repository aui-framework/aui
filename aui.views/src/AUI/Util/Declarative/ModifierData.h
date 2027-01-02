// AUI Framework - Declarative UI toolkit for modern C++20
// Copyright (C) 2020-2025 Alex2772 and Contributors
//
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include "Modifier.h"
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/Common/ABoxFields.h>
#include <AUI/Common/ASmallVector.h>

#include <vector>

namespace aui::detail {
struct InteractionOptions {
    struct Click {
        std::size_t depth;
        ass::Clickable property;
    };

    ASmallVector<Click, 1> clickables;
    ass::Modifier::IndicationFactory indication;
    std::size_t indicationDepth = 0;
};
}   // namespace aui::detail

namespace ass {
struct Modifier::ReactiveElement {
    std::function<detail::ModifierFields()> fields;
    Element apply;
    void operator()(AView& view) const {
        aui::react::DependencyObserverScope isolate(nullptr);
        apply(view);
    }
};

struct Modifier::Draw {
    std::size_t depth;
    RenderCallback callback;
    void paint(ARenderContext ctx, AView& view, const ABoxFields& inset) const;
};

struct Modifier::Box {
    detail::ModifierFields fields;
    ABoxFields padding {};
    glm::ivec2 size {};
};

struct Modifier::Layout {
    LayoutResolver resolve;

    Box operator()() const {
        Box box;
        resolve(box);
        return box;
    }
};

struct Modifier::Data {
    std::optional<AbsoluteOffset> absoluteOffset;
    float weight = 0.f;
    detail::ModifierFields fields;
    bool hasBackground = false;
    bool clickable = false;
    bool hasReactiveProperties = false;
    AArc<aui::detail::InteractionOptions> interactions;
    ASmallVector<Element, 1> elements;
    ASmallVector<Draw, 1> renderBehind;
    std::vector<Draw> renderAbove;
    ASmallVector<Layout, 1> layout;
};
}   // namespace ass
