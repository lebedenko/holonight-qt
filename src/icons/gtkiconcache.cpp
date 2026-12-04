// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "gtkiconcache.h"

#include <QDir>
#include <QtEndian>

#include <array>
#include <limits>
#include <mutex>

namespace Holonight {
namespace {

// GTK's version 1 cache stores big-endian offsets to a hash table of names
// and to a directory table. Only the name and directory records affect selection.
std::shared_ptr<const IconDirectories> parseGtkIconDirectories(const QByteArray& bytes) {
  const auto fits = [&](qsizetype offset, qsizetype size) {
    return offset >= 0 && size >= 0 && offset <= bytes.size() && size <= bytes.size() - offset;
  };
  const auto word = [&](qsizetype offset) { return qFromBigEndian<quint32>(bytes.constData() + offset); };
  const auto stringAt = [&](qsizetype offset) {
    const qsizetype end = fits(offset, 1) ? bytes.indexOf('\0', offset) : -1;
    return end > offset ? QString::fromUtf8(bytes.constData() + offset, end - offset) : QString{};
  };
  if (!fits(0, 12) || word(0) != 0x00010000) {
    return {};
  }
  const qsizetype hash = word(4);
  const qsizetype directory_table = word(8);
  if (!fits(hash, 4) || !fits(directory_table, 4)) {
    return {};
  }
  const qsizetype bucket_count = word(hash);
  const qsizetype directory_count = word(directory_table);
  if (!fits(hash + 4, 4 * bucket_count) || !fits(directory_table + 4, 4 * directory_count)) {
    return {};
  }
  QStringList names;
  for (qsizetype i = 0; i < directory_count; ++i) {
    const QString name = stringAt(word(directory_table + 4 + 4 * i));
    if (name.isEmpty()) {
      return {};
    }
    names.append(QDir::cleanPath(name));
  }

  IconDirectories result;
  QSet<quint32> visited;
  for (qsizetype i = 0; i < bucket_count; ++i) {
    quint32 record = word(hash + 4 + 4 * i);
    while (record != std::numeric_limits<quint32>::max()) {
      if (!fits(record, 12) || visited.contains(record)) {
        return {};
      }
      visited.insert(record);
      const QString name = stringAt(word(record + 4));
      const qsizetype images = word(record + 8);
      if (name.isEmpty() || !fits(images, 4)) {
        return {};
      }
      const qsizetype image_count = word(images);
      if (!fits(images + 4, 8 * image_count)) {
        return {};
      }
      for (qsizetype j = 0; j < image_count; ++j) {
        const auto directory = qFromBigEndian<quint16>(bytes.constData() + images + 4 + 8 * j);
        if (directory >= names.size()) {
          return {};
        }
        result[name].insert(names[directory]);
      }
      record = word(record);
    }
  }
  return std::make_shared<const IconDirectories>(std::move(result));
}

}  // namespace

std::shared_ptr<const IconDirectories> sharedGtkIconDirectories(const QByteArray& bytes) {
  constexpr qsizetype kMaximumSharedBytes = 1024 * 1024;
  constexpr std::size_t kMaximumEntries = 4;
  if (bytes.size() > kMaximumSharedBytes) {
    return parseGtkIconDirectories(bytes);
  }

  struct Entry {
    QByteArray bytes;
    std::shared_ptr<const IconDirectories> names;
  };
  static std::mutex mutex;
  static std::array<Entry, kMaximumEntries> entries;
  static std::size_t next_entry = 0;
  const std::lock_guard lock{mutex};
  for (const auto& entry : entries) {
    if (entry.names && entry.bytes == bytes) {
      return entry.names;
    }
  }
  auto names = parseGtkIconDirectories(bytes);
  if (names) {
    entries[next_entry] = {bytes, names};
    next_entry = (next_entry + 1) % entries.size();
  }
  return names;
}

}  // namespace Holonight
