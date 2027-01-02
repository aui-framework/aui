// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "AppearanceControls.h"

namespace workshop {
/** The registration form, optionally preceded by the system appearance controls. */
_<AView> signup(const _<AppearanceSettings>& settings = nullptr);
}   // namespace workshop
