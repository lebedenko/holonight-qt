// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include "holonight/appearance_reader.h"

namespace Holonight {
// GUI thread only. Returns null outside the application lifetime.
AppearanceReader* sharedAppearanceReader();
// May run on the QML loader thread.
ResolvedAppearance bootstrapAppearance();
}  // namespace Holonight
