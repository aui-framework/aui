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

#include "AFontStyle.h"

#include <AUI/Platform/AFontManager.h>
#include <AUI/Font/ITextEngine.h>

int AFontStyle::getWidth(AStringView text) const {
    const auto utf32 = AString(text).toUtf32();
    return getWidth(std::u32string_view(utf32));
}

int AFontStyle::getWidth(std::u32string_view text) const {
    return int(glm::ceil(measureWidth(text)));
}

float AFontStyle::measureWidth(std::u32string_view text) const {
    auto& engine = aui::ITextEngine::current();
    float width = 0;
    for (size_t begin = 0;; ) {
        const auto end = text.find(U'\n', begin);
        width = glm::max(width, engine.measureLine(*this, text.substr(begin, end - begin)));
        if (end == std::u32string_view::npos) {
            break;
        }
        begin = end + 1;
    }
    return width;
}

float AFontStyle::getSpaceWidth() const { return aui::ITextEngine::current().spaceWidth(*this); }

// Normally, text will be rendered as this:
    //
    //
    //      - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
    //      ^                          *@@@@@                                                 ^
    //      |                          #@@@@@                                                 |
    //    A |                          #@@@@@                                                 |
    //    S |                          #@@@@@                                                 |
    //    C |                          #@@@@@                                                 |
    //    E |        .:-=+******+=-.   #@@@@@     :+++++=                   .++++++.          |
    //    N |     .-*@@@@@@@@@@@@@@@#-.+@@@@@      +@@@@@+.                .#@@@@@-           |
    //    D |   .+@@@@@@%*-:...::=*%@@@%@@@@@       =@@@@@+.              .#@@@@@-            |
    //    E |  .%@@@@@#.            .#@@@@@@@        =@@@@@+              #@@@@@-             |
    //    R |  #@@@@@=.              .+@@@@@@        .-@@@@@+            *@@@@@-              | S
    //      | :@@@@@#.                .@@@@@@          -@@@@@+          +@@@@@-               | I
    //      | +@@@@@+                  #@@@@@           -@@@@@+        +@@@@@-                | Z
    //      | +@@@@@=                  *@@@@@            -@@@@@+.     =@@@@@=                 | E
    //      | -@@@@@*                  #@@@@@             :@@@@@+.   =@@@@@=                  |
    //      | .@@@@@@:                :@@@@@@              :@@@@@=  -@@@@@=                   |
    //      |  :@@@@@@-              :@@@@@@@               .@@@@@-.@@@@@=.                   |
    //      |   :#@@@@@%+-..   ...-+%@@@@@@@@                .%@@@%%@@@@=                     |
    //      |    .-*@@@@@@@@@@@@@@@@@*-:@@@@@                 .%@@@@@@@=                      |
    // -----+------ .:=**#%%%%%##*+-. - +#### ---------------- .%@@@@@= ----------------------------> baseline
    //    D |                                                 .=@@@@@=                        |
    //    E |                                                .+@@@@@=                         |
    //    S |                                               .%@@@@@-.                         |
    //    C |                                      --:::-=*%@@@@@*.                           |
    //    E |                                      %@@@@@@@@@@%+:.                            |
    //    N v                                      =**####*+-:.                               V
    //    D - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
    //    E
    //    R
    //
    // However, it feels like it stuck to the top of the border. So, we'll just add the height of descender, so it
    // basically mirrors the descender at the bottom. This way, CAPITALS are centered, and text feels natural.
    //
    //      - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
    //      ^
    //      |
    //      |   <-------- added height
    //      |
    //      |
    //      | - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
    //      ^                          *@@@@@                                                 ^
    //      |                          #@@@@@                                                 |
    //    A |                          #@@@@@                                                 |
    //    S |                          #@@@@@                                                 |
    //    C |                          #@@@@@                                                 |
    //    E |        .:-=+******+=-.   #@@@@@     :+++++=                   .++++++.          |
    //    N |     .-*@@@@@@@@@@@@@@@#-.+@@@@@      +@@@@@+.                .#@@@@@-           |
    //    D |   .+@@@@@@%*-:...::=*%@@@%@@@@@       =@@@@@+.              .#@@@@@-            |
    //    E |  .%@@@@@#.            .#@@@@@@@        =@@@@@+              #@@@@@-             |
    //    R |  #@@@@@=.              .+@@@@@@        .-@@@@@+            *@@@@@-              | S
    //      | :@@@@@#.                .@@@@@@          -@@@@@+          +@@@@@-               | I
    //      | +@@@@@+                  #@@@@@           -@@@@@+        +@@@@@-                | Z
    //      | +@@@@@=                  *@@@@@            -@@@@@+.     =@@@@@=                 | E
    //      | -@@@@@*                  #@@@@@             :@@@@@+.   =@@@@@=                  |
    //      | .@@@@@@:                :@@@@@@              :@@@@@=  -@@@@@=                   |
    //      |  :@@@@@@-              :@@@@@@@               .@@@@@-.@@@@@=.                   |
    //      |   :#@@@@@%+-..   ...-+%@@@@@@@@                .%@@@%%@@@@=                     |
    //      |    .-*@@@@@@@@@@@@@@@@@*-:@@@@@                 .%@@@@@@@=                      |
    // -----+------ .:=**#%%%%%##*+-. - +#### ---------------- .%@@@@@= ----------------------------> baseline
    //    D |                                                 .=@@@@@=                        |
    //    E |                                                .+@@@@@=                         |
    //    S |                                               .%@@@@@-.                         |
    //    C |                                      --:::-=*%@@@@@*.                           |
    //    E |                                      %@@@@@@@@@@%+:.                            |
    //    N v                                      =**####*+-:.                               V
    //    D - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
    //    E
    //    R

int AFontStyle::getTextBlockHeight() const {
    return getAscenderHeight() + 2 * getDescenderHeight();
}

int AFontStyle::getBaselineY(int top, int height, VerticalAlign verticalAlign) const {
    // adding height of descender, see the explanation above.
    int y = top + getAscenderHeight() + getDescenderHeight();

    if (verticalAlign == VerticalAlign::MIDDLE) {
        // the glyphs with the mirrored descender above them occupy getTextBlockHeight() pixels regardless of the line
        // spacing; center exactly this block within the area.
        y += (height - getTextBlockHeight()) / 2;
    }
    return y;
}
