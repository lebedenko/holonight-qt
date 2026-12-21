// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "appearancecontext.h"

#include "appearance_runtime.h"

namespace Holonight {

AppearanceReader* appearanceReaderForEngine(QQmlEngine* /*engine*/) { return sharedAppearanceReader(); }

}  // namespace Holonight
