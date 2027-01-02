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
#include "InspectorRenderers.h"
#include <AUI/ASS/ASS.h>
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/Common/IStringable.h>
#include <AUI/Logging/ALogger.h>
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
#include "AUI/View/ANumberPicker.h"

#include <chrono>

using namespace ass;
using namespace aui;
using namespace std::chrono;

namespace {
void logDurationIfNonZero(const char* phase, high_resolution_clock::time_point start) {
    const auto durationMs = duration_cast<milliseconds>(high_resolution_clock::now() - start).count();
    if (durationMs == 0) {
        return;
    }
    ALogger::info("ViewPropertiesView") << phase << " took " << durationMs << " ms";
}
}

ViewPropertiesView::ViewPropertiesView(const _<AView>& targetView) {
    mScrollContents = aui::makeView(aui::Stacked { .modifier = Expanding {} });
    aui::setContent(*this, aui::ScrollArea {
        .scrollbarAppearance = { ScrollbarAppearance::ALWAYS, ScrollbarAppearance::ON_DEMAND },
    } += {
        mScrollContents,
    });
    setTargetView(targetView);
}

glm::ivec2 ViewPropertiesView::onIntrinsicMeasure(AConstraints constraints) {
    const auto start = high_resolution_clock::now();
    auto result = AViewContainer::onIntrinsicMeasure(constraints);
    logDurationIfNonZero(("measure " + std::to_string(constraints.maxInline) + " " + std::to_string(constraints.maxBlock)).c_str(), start);
    return result;
}

void ViewPropertiesView::setTargetView(const _<AView>& targetView) {
  if (!targetView) {
    return;
  }
  AUI_NULLSAFE(targetView->getWindow())->profiling()->highlightView = targetView;
  AUI_NULLSAFE(targetView->getWindow())->flagRedraw();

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
            Button { .onClick = [targetView] { targetView->requestLayout(); } } += {
                Label { .text = "Request Layout" },
            },
        },
        aui::inspector::render(targetView->debugInspectorInfo()),
        Label { .text = AUI_REACT("Compute min size = {}px"_format(targetView->computeMinMaxAxis().min)) },
        Label { .text = AUI_REACT("Compute max size = {}px"_format(targetView->computeMinMaxAxis().max)) },
        Label { .text = AUI_REACT("Measure (width -1) = {}px"_format(targetView->measure(AConstraints {}))) },
        Label { .text = AUI_REACT("Measure (width 0) = {}px"_format(targetView->measure(AConstraints::fixedInline(0)))) },
        Label { .text = AUI_REACT("Measure (w 256 h 40) = {}px"_format(targetView->measure(AConstraints { .maxInline = 256,
                                                                                                      .maxBlock = 40 }))) },
        Label { .text = AUI_REACT("Measure (width 256) = {}px"_format(targetView->measure(AConstraints { .maxInline = 256 }))) },
        Label { .text = AUI_REACT("Measure (width 512) = {}px"_format(targetView->measure(AConstraints { .maxInline = 512 }))) },
        Label { .text = AUI_REACT("Measure (height 512) = {}px"_format(targetView->measure(AConstraints { .maxBlock = 512 }))) },
        Label { .text = AUI_REACT("Measure (w 512 h 512) = {}px"_format(targetView->measure(AConstraints {
              .maxInline = 512, .maxBlock = 512 }))) },
        Vertical {} += {
            CheckBox {
                .checked = AUI_REACT(targetView->enabled()),
                .onCheckedChange = [targetView](bool enabled) { targetView->enabled() = enabled; },
            } += {
                Label { .text = "Enabled" },
            },
            Horizontal {} += {
                Label { .text = "Expanding" },
                _new<ANumberPicker>().connect(&ANumberPicker::valueChanged, [targetView](int64_t value) {
                    targetView->expanding() = glm::ivec2(value, targetView->expanding()->y);
                }) AUI_LET {
                    it->setMin(0);
                    it->setValue(targetView->expanding()->x);
                },
                _new<ANumberPicker>().connect(&ANumberPicker::valueChanged, [targetView](int64_t value) {
                    targetView->expanding() = glm::ivec2(targetView->expanding()->x, value);
                }) AUI_LET {
                    it->setMin(0);
                    it->setValue(targetView->expanding()->y);
                },
            },
        },
        AText::fromString((targetView->getAssNames() | ranges::to<AStringVector>()).join(", "), { WordBreak::BREAK_ALL }),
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
            Vertical {} += AUI_FOR(i, aui::enumerate::ALL_VALUES<Visibility>) {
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

    if (const auto& helper = targetView->getAssHelper()) {
        for (const auto& r : aui::reverse_iterator_wrap(helper->getPossiblyApplicableRules())) {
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
    }
    dst->addView(_new<ALabel>("}") << ".declaration_br");
    aui::setContent(*mScrollContents, std::move(dst));

  redraw();
}

void ViewPropertiesView::displayApplicableRule(
    const _<AViewContainer>& dst, ADeque<ass::legacy::IPropertyBase*>& applicableDeclarations,
    const ass::PropertyList* rule) {
    const auto start = high_resolution_clock::now();
    for (const auto& decl : rule->declarations()) {
        applicableDeclarations.push_front(decl.get());
        dst->addView(Label { .modifier = Opacity { 0.7f }, .text = IStringable::toString(decl) });
    }
    dst->addView(Horizontal {} += {
      _new<ALabel>("},") << ".declaration_br",
    });
    auto divider = _new<AHDividerView>();
    divider->setModifier(Modifier {} | SolidFill { .color = 0x505050_rgb } | Margin { 5_dp, 0 }
                         | MinSize { {}, 10_dp });
    dst->addView(std::move(divider));
    logDurationIfNonZero("displayApplicableRule", start);
}

void ViewPropertiesView::requestTargetUpdate() {
    const auto start = high_resolution_clock::now();
    if (auto targetView = mTargetView.lock()) {
        if (auto targetWindow = targetView->getWindow()) {
            targetWindow->flagRedraw();
        }
    }
    logDurationIfNonZero("requestTargetUpdate", start);
}
