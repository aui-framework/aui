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
// Created by Alex2772 on 11/11/2021.
//

#include <range/v3/all.hpp>

#include "ViewPropertiesView.h"
#include <AUI/ASS/ASS.h>
#include <AUI/Common/IStringable.h>
#include <AUI/Platform/AClipboard.h>
#include <AUI/Reflect/AReflect.h>
#include <AUI/Traits/iterators.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/AButton.h>
#include <AUI/View/ACheckBox.h>
#include <AUI/View/AHDividerView.h>
#include <AUI/View/ALabel.h>
#include <AUI/Model/AListModel.h>

#include "AUI/View/AText.h"
#include "Devtools.h"
#include "AUI/View/ADropdownList.h"
#include "AUI/View/ARadioGroup.h"
#include "AUI/View/AGroupBox.h"
#include "AUI/Common/AString.h"
#include "AUI/View/AForEachUI.h"

using namespace ass;
using namespace aui;

ViewPropertiesView::ViewPropertiesView(const _<AView>& targetView) {
    setCustomStyle({
      Border {
        1_px,
        0x505050_rgb,
      },
      Padding { 1_px },
      MinSize { 200_dp },
      Expanding(),
    });
    mScrollContents = aui::makeView(aui::Stacked { .modifier = Expanding {} });
    aui::setContent(*this, aui::ScrollArea {
        .scrollbarAppearance = { ScrollbarAppearance::ALWAYS, ScrollbarAppearance::ON_DEMAND },
    } += {
        mScrollContents,
    });
    setTargetView(targetView);
}

void ViewPropertiesView::setTargetView(const _<AView>& targetView) {
    if (!targetView) {
        return;
    }
    AUI_NULLSAFE(targetView->getWindow())->profiling()->highlightView = targetView;
    AUI_NULLSAFE(targetView->getWindow())->redraw();

    mTargetView = targetView;
    if (!targetView)
        return;

    ADeque<ass::legacy::IPropertyBase*> applicableDeclarations;

    auto addressStr = "{}"_format((void*) targetView.get());
    _<AViewContainer> dst = Vertical { .modifier = Modifier {} | LayoutSpacing { 4_dp } | Padding { 4_dp } } += {
        Label { .modifier = FontSize { 14_pt }, .text = Devtools::prettyViewName(targetView.get()) },
        Horizontal { .modifier = LayoutSpacing { 4_dp } } += {
            Label { .text = addressStr },
            Button { .onClick = [addressStr] { AClipboard::copyToClipboard(addressStr); } } += {
                Label { .text = "Copy" },
            },
        },
        Label { .text = AUI_REACT("Min size = {}px"_format(targetView->getMinimumSize())) },
        Label { .text = AUI_REACT("Size = {}px"_format(targetView->size())) },
        Vertical {} += {
            CheckBox {
                .checked = AUI_REACT(targetView->enabled()),
                .onCheckedChange = [targetView](bool enabled) { targetView->enabled() = enabled; },
            } += {
                Label { .text = "Enabled" },
            },
            CheckBox {
                .checked = AUI_REACT(targetView->expanding() != glm::ivec2(0)),
                .onCheckedChange = [targetView](bool expanding) {
                    targetView->expanding() = glm::ivec2(expanding ? 1 : 0);
                },
            } += {
                Label { .text = "Expanding" },
            },
        },
        AText::fromString((targetView->getAssNames() | ranges::to<AStringVector>()).join(", ")),
        Button {
            .modifier = Enabled { !targetView->getAssNames().contains("DevtoolsTest") },
            .onClick = [this, targetView] {
                setTargetView(targetView);
                targetView->addAssName("DevtoolsTest");
            },
        } += {
            Label { .text = "Add \"DevtoolsTest\" stylesheet name" },
        },
        GroupBox { .title = Label { .text = "Visibility" } } += {
            AUI_DECLARATIVE_FOR(i, aui::enumerate::ALL_VALUES<Visibility>, AVerticalLayout) {
                return RadioButton {
                    .checked = AUI_REACT(targetView->visibility() == i),
                    .onClick = [=] { targetView->visibility() = i; },
                } += {
                    Label { .text = "{}"_format(i) },
                };
            },
        },
        Label { .text = "view's custom style" },
        Label { .text = "{" } << ".declaration_br",
    };

    displayApplicableRule(dst, applicableDeclarations, &targetView->getCustomAss());

    for (const auto& r : aui::reverse_iterator_wrap(targetView->getAssHelper()->getPossiblyApplicableRules())) {
        if (r.getSelector().isStateApplicable(targetView.get())) {
            AStringVector sl;
            for (auto& ss : r.getSelector().getSubSelectors()) {
                if (auto classOf = _cast<class_of>(ss)) {
                    sl << "ass::class_of(\"{}\")"_format(classOf->getClasses().join(", "));
                } else {
                    sl << IStringable::toString(ss);
                }
            }
            if (sl.size() == 1) {
                dst->addView(_new<ALabel>(sl.join(',') + ","));
            } else {
                dst->addView(_new<ALabel>("{" + sl.join(',') + "},"));
            }
            displayApplicableRule(dst, applicableDeclarations, &r);
        }
    }
    dst->addView(_new<ALabel>("}") << ".declaration_br");
    aui::setContent(*mScrollContents, std::move(dst));

    applyGeometryToChildrenIfNecessary();
    redraw();
}

void ViewPropertiesView::displayApplicableRule(
    const _<AViewContainer>& dst, ADeque<ass::legacy::IPropertyBase*>& applicableDeclarations,
    const ass::PropertyList* rule) {
    for (const auto& decl : rule->declarations()) {
        applicableDeclarations.push_front(decl.get());
        dst->addView(_new<ALabel>(IStringable::toString(decl)) AUI_OVERRIDE_STYLE { Opacity { 0.7f } });
    }
    dst->addView(Horizontal {} += {
      _new<ALabel>("},") << ".declaration_br",
    });
    dst->addView(
        _new<AHDividerView>()
            AUI_OVERRIDE_STYLE { BackgroundSolid { 0x505050_rgb }, Margin { 5_dp, 0 }, MinSize { {}, 10_dp } });
}

void ViewPropertiesView::requestTargetUpdate() {
    if (auto targetView = mTargetView.lock()) {
        if (auto targetWindow = targetView->getWindow()) {
            targetWindow->applyGeometryToChildrenIfNecessary();
            targetWindow->redraw();
        }
    }
}
