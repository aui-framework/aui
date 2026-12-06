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

#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Platform/ARenderingContextOptions.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/AButton.h>
#if AUI_DEBUG && __has_include(<AUI/Remote/ARemoteDebug.h>)
#include <AUI/Remote/ARemoteDebug.h>
#define MY_APP_REMOTE_DEBUG 1
#endif

using namespace declarative;
using namespace ass;

AUI_ENTRY {
#if MY_APP_REMOTE_DEBUG
    auto debug = ARemoteDebug::start(ARemoteDebug::Options::fromEnvironment());
#endif
    // use the regfx renderer; falls back to OpenGL if it can't be initialized
    ARenderingContextOptions::set({
      .initializationOrder = {
        ARenderingContextOptions::Regfx {},
        ARenderingContextOptions::OpenGL {},
      },
    });

    auto window = _new<AWindow>("regfx", 600_dp, 300_dp);
    auto clicks = _new<AProperty<int>>(0);
    window->setContents(Centered {
      Vertical {
        Label { AUI_REACT("Clicks: {}"_format(**clicks)) },
        Button {
          .content = Label { "Click me" },
          .onClick = [clicks] { *clicks += 1; },
        },
      } AUI_OVERRIDE_STYLE { LayoutSpacing { 8_dp } },
    });
    window->show();
    return 0;
}
