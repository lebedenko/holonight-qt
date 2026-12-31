// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include "holonight/palette.h"

namespace Holonight::detail {
QColor interactionFill(const QColor& base, const QColor& text, bool pressed);
ColorTokens schemeDefaults(ThemeSchemeKind scheme);
QColor selectionForeground(const ColorTokens& tokens);
void finalizeAccent(ColorTokens& tok);
}  // namespace Holonight::detail
