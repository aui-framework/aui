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

#include <AUI/Animator/AAnimationClock.h>
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/View/AButton.h>
#include <AUI/View/AScrollArea.h>
#include <AUI/View/ASlider.h>
#include "DevtoolsProfilingOptions.h"
#include "AUI/Util/UIBuildingHelpers.h"
#include "AUI/View/ACheckBox.h"
#include "AUI/View/AText.h"
#include "AUI/Platform/APlatform.h"
#include "AUI/Action/AMenu.h"

using namespace ass;
using namespace aui;

namespace {
_<AView> coloredRect(AColor c) {
    auto swatch = _new<AView>();
    swatch->setModifier(Modifier {} | SolidFill { .color = c } | FixedSize { 10_pt });
    return Centered {} += {
        std::move(swatch),
    };
}

_<AView> makeLink(AString text, AUrl destination) {
    auto l = aui::makeView(Label {
        .modifier = Modifier {} | ACursor::POINTER | Margin { 0 } | Padding { 0 }
                  | BorderBottom { 1_px, AColor::BLACK },
        .text = std::move(text),
    });
    AObject::connect(l->clicked, l, [destination = std::move(destination)] { APlatform::openUrl(destination); });
    return l;
}

_<ALabel> header(AString title) {
    return Label { .modifier = Modifier {} | FontSize { 16_pt } | Padding { 0 } | Margin { 4_dp, 24_dp, 8_dp },
                   .text = std::move(title) };
}
}   // namespace

DevtoolsProfilingOptions::DevtoolsProfilingOptions(ASurface* targetWindow) {
    using namespace std::chrono_literals;
    auto clock = AAnimationClock::current();
    auto usingSystemMenus = _new<AProperty<bool>>(AMenu::usingSystemMenus());
    auto scalingParams = _new<AProperty<aui::float_within_0_1>>(1.f / 3.f);
    auto content = Vertical { .modifier = Modifier {} | Expanding {} | MaxSize { 700_dp, {} } } += {
          header("Profiling"),
          /// [fromItems]
          AText::fromItems(
              { "These settings are applicable for render-to-texture optimizations.",
                makeLink("Learn more", "https://aui-framework.github.io/master/render-to-texture/") }),
          CheckBox {
              .checked = AUI_REACT(*targetWindow->profiling()->highlightRedrawRequests),
              .onCheckedChange = [targetWindow](bool checked) {
                targetWindow->profiling()->highlightRedrawRequests = checked;
            },
          } += {
              Label { .text = "Highlight redraw requests" },
          },
          AText::fromItems(
              { "Draws purple rect ", coloredRect(0xff00ff_rgb),
                " over view that requested redraw "
                "(AView::redraw). This can help to find views that causes window to repaint which "
                "affects application performance and device's battery life." }),
          CheckBox {
              .checked = AUI_REACT(targetWindow->profiling()->renderToTextureDecay),
              .onCheckedChange = [targetWindow](bool checked) {
                targetWindow->profiling()->renderToTextureDecay = checked;
            },
          } += {
              Label { .text = "Render to texture decay" },
          },
          AText::fromItems(
              { "Visually displays render to texture optimization by gradually transforming old pixel ",
                "data to gray ", coloredRect(AColor::GRAY),
                " color. When a view is redrawn it pixel "
                "data would be represented as unaffected to gray color and seem bright and saturated "
                "color. From perspective of performance it's good that whole screen transformed to gray "
                "color and thus no redraw is performed." }),
          CheckBox {
              .checked = AUI_REACT(targetWindow->profiling()->breakpointOnMarkMinContentSizeInvalid),
              .onCheckedChange = [targetWindow](bool checked) {
                targetWindow->profiling()->breakpointOnMarkMinContentSizeInvalid = checked;
            },
          } += {
              Label { .text = "Breakpoint on AWindow update layout flag" },
          },
          AText::fromItems(
              { "Stops the attached debugger at the point when window's update layout flag is set. This "
                "can be used to walk through stacktrace and find which view and why triggered layout "
                "update. When breakpoint is triggered, checkbox is unset. Note: when debugger is not attached, "
                "behaviour is undefined." }),
          /// [fromItems]

          header("Animations"),
          Horizontal { .modifier = LayoutSpacing { 6_dp } } += {
              Button { .onClick = [clock] { clock->setPaused(!clock->paused()); } } += {
                  Label { .text = AUI_REACT(clock->paused() ? "Resume" : "Pause") },
              },
              Button { .onClick = [clock] { clock->step(16ms); } } += {
                  Label { .text = "Step 16 ms" },
              },
              Button { .onClick = [clock] { clock->setScale(0.25f); } } += {
                  Label { .text = "0.25×" },
              },
              Button { .onClick = [clock] { clock->setScale(1.f); } } += {
                  Label { .text = "1×" },
              },
              Label { .text = AUI_REACT("{}×"_format(clock->scale())) },
          },
          header("Scale"),
          Vertical {} += {
            Slider {
              .value = AUI_REACT(*scalingParams),
              .onValueChanged = [scalingParams, targetWindow](aui::float_within_0_1 newValue) {
                  newValue = glm::round(newValue * 6) / 6.f;
                  *scalingParams = newValue;
                  targetWindow->setScalingParams({
                    glm::mix(0.5f, 2.f, float(newValue)),
                  });
              },
            },
            Horizontal {} += {
              Label { .text = "|" },
              SpacerExpanding{},
              Label { .text = "|" },
              SpacerExpanding{},
              Label { .text = "|" },
              SpacerExpanding{},
              Label { .text = "|" },
            },
            Horizontal {} += {
              Label { .text = "50%" },
              SpacerExpanding{},
              Label { .text = "100%" },
              SpacerExpanding{},
              Label { .text = "150%" },
              SpacerExpanding{},
              Label { .text = "200%" },
            },
          },
          AText::fromItems(
              { "In addition to your monitor DPI adjustments, changes scaling factor with AWindow::setScalingParams "
                "API. In this setting, 100% takes no effect." }),
          header("Menus"),
          CheckBox {
            .checked = AUI_REACT(*usingSystemMenus),
            .onCheckedChange = [usingSystemMenus](bool checked) {
                *usingSystemMenus = checked;
                AMenu::setUseSystemMenus(checked);
            },
          } += {
            Label { .text = "Use system menus" },
          },
          AText::fromItems(
              { "Switches context menus between platform-native (NSMenu, HMENU) and AUI-drawn ones "
                "(AMenu::setUseSystemMenus). No effect on Linux." }),
          header("Typography"),
          /// [fromItems]
          CheckBox {
              .checked = AUI_REACT(targetWindow->profiling()->showBaseline),
              .onCheckedChange = [targetWindow](bool checked) {
                targetWindow->profiling()->showBaseline = checked;
                targetWindow->redraw();
            },
          } += {
              Label { .text = "Show baseline" },
          },
          AText::fromItems(
              { "Displays a horizontal line indicating the text baseline. When multiple text views are placed in a row, "
                "their baselines should align for proper visual appearance." }),
    };
    setContents(Stacked {} += {
        ScrollArea {} += { content << ".items" },
    });
    setExtraStylesheet(
        { {
            { (c(".items") > t<AView>()) && !t<ALabel>() },
            BackgroundSolid { AColor::GRAY.transparentize(0.8f) },
            BorderRadius { 16_dp },
            Padding { 8_dp, 16_dp },
            Margin { 8_dp },
          },
          {
            t<AText>(),
            Padding { 0 },
            Margin { 4_dp, 24_dp, 8_dp },
            Opacity { 0.5f },
          } });
}
