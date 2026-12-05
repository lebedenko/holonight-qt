// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QString>

#include <memory>

namespace Holonight {

using IconDirectories = QHash<QString, QSet<QString>>;

[[nodiscard]] std::shared_ptr<const IconDirectories> sharedGtkIconDirectories(const QByteArray& bytes);

}  // namespace Holonight
