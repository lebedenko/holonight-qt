// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include <QSize>
#include <QString>

namespace Holonight {

void traceIconLookup(const QString& source, QSize size, qreal scale, const QString& outcome, const QString& theme = {},
                     const QString& matched_name = {}, bool cached = false);

}  // namespace Holonight
