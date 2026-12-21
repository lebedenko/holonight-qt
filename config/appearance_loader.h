// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include "holonight/appearance.h"

#include <holonight/config/document.h>

namespace Holonight {
AppearanceResolution loadAppearance(const HoloNight::Config::Result<HoloNight::Config::DocumentSnapshot>& snapshot);
ResolvedAppearance startupAppearance(const AppearanceResolution& loaded);
}  // namespace Holonight
