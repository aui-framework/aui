// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Platform/AApplication.h>
#include <AUI/Views.h>

namespace aui::platform {
/**
 * Read the system preference on the AUI thread. The first read starts observation independently of AWindow.
 * A reactive expression automatically tracks subsequent changes. Missing preferences default to light and normal.
 */
[[nodiscard]] API_AUI_VIEWS AAppearance systemAppearance();
}   // namespace aui::platform
