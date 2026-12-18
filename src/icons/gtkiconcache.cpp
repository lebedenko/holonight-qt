// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "gtkiconcache.h"

#include <QDir>
#include <QtEndian>

#include <limits>
#include <utility>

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

QByteArrayView stringAt(QByteArrayView bytes, qsizetype offset) {
  if (!fits(bytes, offset, 1)) {
    return {};
  }
  const auto tail = bytes.sliced(offset);
  const auto end = tail.indexOf('\0');
  return end > 0 ? tail.first(end) : QByteArrayView{};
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
    const auto name = stringAt(bytes, word(table, offset));
    if (name.isEmpty()) {
      return std::nullopt;
    }
    names.append(QDir::cleanPath(QString::fromUtf8(name)));
  }
  return names;
}

// GTK hashes signed UTF-8 bytes, with unsigned 32-bit wraparound.
quint32 nameHash(QByteArrayView name) {
  quint32 hash = 0;
  for (const char byte : name) {
    hash = (hash * 31) + static_cast<quint32>(static_cast<qint8>(byte));
  }
  return hash;
}

}  // namespace

GtkIconCache::GtkIconCache(QByteArray bytes, QStringList directories, qsizetype bucket_offset, qsizetype bucket_count)
    : bytes_(std::move(bytes)),
      directories_(std::move(directories)),
      bucket_offset_(bucket_offset),
      bucket_count_(bucket_count) {}

std::optional<GtkIconCache> GtkIconCache::open(QByteArray bytes) {
  if (!fits(bytes, 0, 12) || word(bytes) != 0x00010000) {
    return std::nullopt;
  }
  const qsizetype bucket_offset = word(bytes, 4);
  const auto buckets = readTable(bytes, bucket_offset, kWordSize);
  const auto directory_table = readTable(bytes, word(bytes, 8), kWordSize);
  if (!buckets || buckets->isEmpty() || !directory_table) {
    return std::nullopt;
  }
  auto directories = readDirectories(bytes, *directory_table);
  if (!directories) {
    return std::nullopt;
  }
  return GtkIconCache{std::move(bytes), std::move(*directories), bucket_offset + kWordSize,
                      buckets->size() / kWordSize};
}

std::optional<QSet<QString>> GtkIconCache::directoriesFor(const QString& name) const {
  constexpr qsizetype kRecordSize = 12;
  constexpr qsizetype kImageEntrySize = 8;
  const QByteArray utf8 = name.toUtf8();
  const auto bucket = nameHash(utf8) % static_cast<quint32>(bucket_count_);
  quint32 offset = word(bytes_, bucket_offset_ + (bucket * kWordSize));
  QSet<quint32> visited;
  QSet<QString> result;
  while (offset != std::numeric_limits<quint32>::max()) {
    if (!fits(bytes_, offset, kRecordSize) || visited.contains(offset)) {
      return std::nullopt;
    }
    visited.insert(offset);
    const auto record = QByteArrayView{bytes_}.sliced(offset, kRecordSize);
    const auto stored_name = stringAt(bytes_, word(record, 4));
    const auto images = readTable(bytes_, word(record, 8), kImageEntrySize);
    if (stored_name.isEmpty() || !images) {
      return std::nullopt;
    }
    for (qsizetype position = 0; position < images->size(); position += kImageEntrySize) {
      const auto directory = qFromBigEndian<quint16>(images->sliced(position, sizeof(quint16)).data());
      if (directory >= directories_.size()) {
        return std::nullopt;
      }
      if (stored_name == utf8) {
        result.insert(directories_[directory]);
      }
    }
    offset = word(record);
  }
  return result;
}

}  // namespace Holonight
