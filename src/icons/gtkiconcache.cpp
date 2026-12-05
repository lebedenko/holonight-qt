// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "gtkiconcache.h"

#include <QDir>
#include <QtEndian>

#include <array>
#include <limits>
#include <mutex>
#include <optional>

namespace Holonight {
namespace {

constexpr qsizetype kWordSize = sizeof(quint32);

bool fits(QByteArrayView bytes, qsizetype offset, qsizetype size) {
  return offset >= 0 && offset <= bytes.size() && size <= bytes.size() - offset;
}

// Callers bound the containing header, table or record before reading a word.
quint32 word(QByteArrayView bytes, qsizetype offset = 0) {
  return qFromBigEndian<quint32>(bytes.sliced(offset, kWordSize).data());
}

QString stringAt(QByteArrayView bytes, qsizetype offset) {
  if (!fits(bytes, offset, 1)) {
    return {};
  }
  const auto tail = bytes.sliced(offset);
  const auto end = tail.indexOf('\0');
  return end > 0 ? QString::fromUtf8(tail.first(end)) : QString{};
}

std::optional<QByteArrayView> readTable(QByteArrayView bytes, qsizetype offset, qsizetype entry_size) {
  if (!fits(bytes, offset, kWordSize)) {
    return std::nullopt;
  }
  const qsizetype count = word(bytes, offset);
  const auto payload = bytes.sliced(offset + kWordSize);
  if (count > payload.size() / entry_size) {
    return std::nullopt;
  }
  return payload.first(count * entry_size);
}

std::optional<QStringList> readDirectories(QByteArrayView bytes, QByteArrayView table) {
  QStringList names;
  for (qsizetype offset = 0; offset < table.size(); offset += kWordSize) {
    const QString name = stringAt(bytes, word(table, offset));
    if (name.isEmpty()) {
      return std::nullopt;
    }
    names.append(QDir::cleanPath(name));
  }
  return names;
}

std::optional<quint32> readRecord(QByteArrayView bytes, qsizetype offset, const QStringList& directories,
                                  IconDirectories& result) {
  constexpr qsizetype kRecordSize = 12;
  constexpr qsizetype kImageEntrySize = 8;
  if (!fits(bytes, offset, kRecordSize)) {
    return std::nullopt;
  }
  const auto record = bytes.sliced(offset, kRecordSize);
  const QString name = stringAt(bytes, word(record, 4));
  const auto images = readTable(bytes, word(record, 8), kImageEntrySize);
  if (name.isEmpty() || !images) {
    return std::nullopt;
  }
  for (qsizetype position = 0; position < images->size(); position += kImageEntrySize) {
    const auto directory = qFromBigEndian<quint16>(images->sliced(position, sizeof(quint16)).data());
    if (directory >= directories.size()) {
      return std::nullopt;
    }
    result[name].insert(directories[directory]);
  }
  return word(record);
}

// GTK version 1 stores big-endian offsets to a name hash table and a directory table.
std::shared_ptr<const IconDirectories> parseGtkIconDirectories(QByteArrayView bytes) {
  if (!fits(bytes, 0, 12) || word(bytes) != 0x00010000) {
    return {};
  }
  const auto buckets = readTable(bytes, word(bytes, 4), kWordSize);
  const auto directory_table = readTable(bytes, word(bytes, 8), kWordSize);
  if (!buckets || !directory_table) {
    return {};
  }
  const auto directories = readDirectories(bytes, *directory_table);
  if (!directories) {
    return {};
  }

  IconDirectories result;
  QSet<quint32> visited;
  for (qsizetype offset = 0; offset < buckets->size(); offset += kWordSize) {
    quint32 record = word(*buckets, offset);
    while (record != std::numeric_limits<quint32>::max()) {
      if (visited.contains(record)) {
        return {};
      }
      visited.insert(record);
      const auto next = readRecord(bytes, record, *directories, result);
      if (!next) {
        return {};
      }
      record = *next;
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
  const std::scoped_lock lock{mutex};
  for (const auto& entry : entries) {
    if (entry.names && entry.bytes == bytes) {
      return entry.names;
    }
  }
  auto names = parseGtkIconDirectories(bytes);
  if (names) {
    entries.at(next_entry) = {.bytes = bytes, .names = names};
    next_entry = (next_entry + 1) % entries.size();
  }
  return names;
}

}  // namespace Holonight
