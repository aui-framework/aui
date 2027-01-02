// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Util/Declarative/Modifier.h>
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/ASS/Property/Expanding.h>
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/ASS/Property/Stroke.h>

namespace aui {
using ass::Clickable;
using ass::Padding;
using ass::Stroke;
using ass::Weight;
using Size = ass::FixedSize;
using Background = ass::SolidFill;

struct Width {
    AMetric value;
};

struct Height {
    AMetric value;
};

struct FillMaxWidth {};
struct FillMaxHeight {};
struct FillMaxSize {};

inline Modifier operator|(Modifier modifier, Width width) {
    return std::move(modifier) | Size { width.value, {} };
}

inline Modifier operator|(Modifier modifier, Height height) {
    return std::move(modifier) | Size { {}, height.value };
}

inline Modifier operator|(Modifier modifier, FillMaxWidth) {
    return std::move(modifier) | ass::Expanding { 1, {} };
}

inline Modifier operator|(Modifier modifier, FillMaxHeight) {
    return std::move(modifier) | ass::Expanding { {}, 1 };
}

inline Modifier operator|(Modifier modifier, FillMaxSize) {
    return std::move(modifier) | ass::Expanding { 1 };
}
}   // namespace aui
