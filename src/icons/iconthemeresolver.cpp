// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "iconthemeresolver.h"

#include "iconlookuptrace.h"

#include <QCache>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QResource>
#include <QSet>
#include <QSettings>
#include <QUrl>
#include <QtEndian>

#include <limits>
#include <mutex>
#include <optional>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Holonight {
namespace {

constexpr qsizetype kMaximumSvgBytes = 1024 * 1024;
[[nodiscard]] QByteArray readFile(const QString& path, qsizetype limit = kMaximumSvgBytes) {
  QFile file = QFile{path};
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  QByteArray bytes = file.read(limit + 1);
  if (file.error() != QFileDevice::NoError || bytes.size() > limit) {
    return {};
  }
  return bytes;
}

[[nodiscard]] QString qrcPathFromUrl(const QUrl& url) {
  QString path = url.path();
  if (!path.startsWith(QLatin1Char('/'))) {
    path.prepend(QLatin1Char('/'));
  }
  return QLatin1Char(':') + path;
}

[[nodiscard]] QString directPath(const QString& source) {
  const QUrl url{source};
  if (url.scheme() == QStringLiteral("qrc")) {
    return qrcPathFromUrl(url);
  }
  if (url.isLocalFile()) {
    return url.toLocalFile();
  }
  if (source.startsWith(QStringLiteral(":/")) || QFileInfo::exists(source)) {
    return source;
  }
  return {};
}

[[nodiscard]] QStringList iconThemeNames() {
  QStringList names;
  if (!QIcon::themeName().isEmpty()) {
    names << QIcon::themeName();
  }
  if (!QIcon::fallbackThemeName().isEmpty()) {
    names << QIcon::fallbackThemeName();
  }
  names << QStringLiteral("hicolor");
  names.removeDuplicates();
  return names;
}

[[nodiscard]] QStringList iconSearchRoots() { return QIcon::themeSearchPaths(); }

using IconDirectories = QHash<QString, QSet<QString>>;

// GTK's version 1 cache stores big-endian offsets to a hash table of names
// and to a directory table. Only the name and directory records affect selection.
std::optional<IconDirectories> readInstalledIndex(const QString& path, const QStringList& directories) {
  constexpr qsizetype maximum_cache_bytes = 32 * 1024 * 1024;
  const QString cache_path = path + QStringLiteral("/icon-theme.cache");
  const QDateTime cache_time = QFileInfo(cache_path).lastModified();
  if (!cache_time.isValid() || cache_time < QFileInfo(path + QStringLiteral("/index.theme")).lastModified() ||
      cache_time < QFileInfo(path).lastModified()) {
    return std::nullopt;
  }
  for (const auto& directory : directories) {
    if (cache_time < QFileInfo(path + QLatin1Char('/') + directory).lastModified()) {
      return std::nullopt;
    }
  }

  const QByteArray bytes = readFile(cache_path, maximum_cache_bytes);
  const auto fits = [&](qsizetype offset, qsizetype size) {
    return offset >= 0 && size >= 0 && offset <= bytes.size() && size <= bytes.size() - offset;
  };
  const auto word = [&](qsizetype offset) { return qFromBigEndian<quint32>(bytes.constData() + offset); };
  const auto stringAt = [&](qsizetype offset) {
    const qsizetype end = fits(offset, 1) ? bytes.indexOf('\0', offset) : -1;
    return end > offset ? QString::fromUtf8(bytes.constData() + offset, end - offset) : QString{};
  };
  if (!fits(0, 12) || word(0) != 0x00010000) {
    return std::nullopt;
  }
  const qsizetype hash = word(4);
  const qsizetype directory_table = word(8);
  if (!fits(hash, 4) || !fits(directory_table, 4)) {
    return std::nullopt;
  }
  const qsizetype bucket_count = word(hash);
  const qsizetype directory_count = word(directory_table);
  if (!fits(hash + 4, 4 * bucket_count) || !fits(directory_table + 4, 4 * directory_count)) {
    return std::nullopt;
  }
  QStringList names;
  for (qsizetype i = 0; i < directory_count; ++i) {
    const QString name = stringAt(word(directory_table + 4 + 4 * i));
    if (name.isEmpty()) {
      return std::nullopt;
    }
    names.append(QDir::cleanPath(name));
  }

  IconDirectories result;
  QSet<quint32> visited;
  for (qsizetype i = 0; i < bucket_count; ++i) {
    quint32 record = word(hash + 4 + 4 * i);
    while (record != std::numeric_limits<quint32>::max()) {
      if (!fits(record, 12) || visited.contains(record)) {
        return std::nullopt;
      }
      visited.insert(record);
      const QString name = stringAt(word(record + 4));
      const qsizetype images = word(record + 8);
      if (name.isEmpty() || !fits(images, 4)) {
        return std::nullopt;
      }
      const qsizetype image_count = word(images);
      if (!fits(images + 4, 8 * image_count)) {
        return std::nullopt;
      }
      for (qsizetype j = 0; j < image_count; ++j) {
        const auto directory = qFromBigEndian<quint16>(bytes.constData() + images + 4 + 8 * j);
        if (directory >= names.size()) {
          return std::nullopt;
        }
        result[name].insert(names[directory]);
      }
      record = word(record);
    }
  }
  return result;
}

IconDirectories scanIndex(const QString& path, const QStringList& directories) {
  IconDirectories result;
  for (const auto& directory : directories) {
    const QDir icon_directory{path + QLatin1Char('/') + directory};
    const QStringList files = icon_directory.entryList(QDir::Files | QDir::Hidden | QDir::System, QDir::NoSort);
    for (const auto& file : files) {
      if (file.endsWith(QStringLiteral(".svg")) || file.endsWith(QStringLiteral(".png")) ||
          file.endsWith(QStringLiteral(".xpm"))) {
        result[file.chopped(4)].insert(QDir::cleanPath(directory));
      }
    }
  }
  return result;
}

struct Selection {
  QString path;
  QString outcome;
  QString theme;
  QString matched_name;
};

// Drain notifications before consulting the caches. This also works in tests and
// worker threads without a Qt event loop. Watching the nearest existing parent
// covers installations that create a previously missing theme or size directory.
class SelectionCache {
 public:
  ~SelectionCache() {
    if (descriptor_ >= 0) {
      close(descriptor_);
    }
  }

  SelectionCache() = default;
  Q_DISABLE_COPY_MOVE(SelectionCache)

  void refresh() {
    if (descriptor_ < 0) {
      return;
    }
    char events[4096];
    if (read(descriptor_, events, sizeof(events)) > 0) {
      paths.clear();
      indexes.clear();
      // Re-arm all paths, including any directories replaced by a theme update.
      close(descriptor_);
      descriptor_ = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
      watched_.clear();
    }
  }

  void watch(const QString& path) {
    if (descriptor_ < 0 || !cacheable || path.startsWith(QStringLiteral(":/"))) {
      return;
    }
    QString directory = QDir(path).absolutePath();
    while (!watched_.contains(directory)) {
      constexpr auto mask = IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_DELETE_SELF | IN_MOVE_SELF |
                            IN_CLOSE_WRITE | IN_ATTRIB;
      if (inotify_add_watch(descriptor_, QFile::encodeName(directory).constData(), mask) >= 0) {
        watched_.insert(directory);
        return;
      }
      const QString parent = QFileInfo(directory).absolutePath();
      if (parent == directory || QFileInfo(directory).isDir()) {
        cacheable = false;
        paths.clear();
        return;
      }
      directory = parent;
    }
  }

  const IconDirectories* indexFor(const QString& path, const QStringList& directories) {
    if (!enabled()) {
      return nullptr;
    }
    if (auto* index = indexes.object(path)) {
      return index;
    }
    auto installed = readInstalledIndex(path, directories);
    auto* index = new IconDirectories{installed ? std::move(*installed) : scanIndex(path, directories)};
    indexes.insert(path, index);
    return index;
  }

  QCache<QStringList, Selection> paths{2048};
  QCache<QString, IconDirectories> indexes{16};
  IconThemeContext context;
  QString working_directory;
  bool cacheable = true;
  std::mutex mutex;

  bool enabled() const { return descriptor_ >= 0 && cacheable; }

 private:
  int descriptor_ = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
  QSet<QString> watched_;
};

struct AssetStamp {
  dev_t device;
  ino_t inode;
  off_t size;
  time_t modified_seconds;
  long modified_ns;
  time_t changed_seconds;
  long changed_ns;
  const uchar* resource_data = nullptr;

  bool operator==(const AssetStamp&) const = default;
};

std::optional<AssetStamp> assetStamp(const QString& path) {
  if (path.startsWith(QStringLiteral(":/"))) {
    const QResource resource{path};
    if (!resource.isValid() || resource.data() == nullptr) {
      return std::nullopt;
    }
    // Resource data is immutable while registered. Include its address so an
    // overlay resource at the same path can supply a different revision.
    return AssetStamp{0, 0, resource.size(), resource.lastModified().toMSecsSinceEpoch(), 0, 0, 0, resource.data()};
  }
  struct stat info{};
  if (stat(QFile::encodeName(path).constData(), &info) != 0 || !S_ISREG(info.st_mode)) {
    return std::nullopt;
  }
  return AssetStamp{info.st_dev,          info.st_ino,         info.st_size,        info.st_mtim.tv_sec,
                    info.st_mtim.tv_nsec, info.st_ctim.tv_sec, info.st_ctim.tv_nsec};
}

struct ThemeDirectory {
  QString name;
  qreal minimum;
  qreal maximum;
  int scale;

  [[nodiscard]] std::pair<bool, qreal> rank(int requested, qreal requested_scale) const {
    const bool exact = requested_scale == scale && requested >= minimum && requested <= maximum;
    const qreal pixels = requested * requested_scale;
    return {!exact, std::max({minimum * scale - pixels, pixels - maximum * scale, qreal{0}})};
  }
};

struct ThemeMetadata {
  QStringList names;
  QList<ThemeDirectory> directories;
  QStringList parents;
};

[[nodiscard]] ThemeDirectory parseDirectory(const QSettings& index, const QString& directory) {
  const QString group = directory.endsWith(QStringLiteral("/.")) ? directory.chopped(2) : directory;
  const int size = index.value(group + QStringLiteral("/Size"), 0).toInt();
  const int scale = std::max(1, index.value(group + QStringLiteral("/Scale"), 1).toInt());
  const QString type = index.value(group + QStringLiteral("/Type"), QStringLiteral("Threshold")).toString();
  qreal minimum = size;
  qreal maximum = size;
  if (type == QStringLiteral("Scalable")) {
    minimum = index.value(group + QStringLiteral("/MinSize"), size).toInt();
    maximum = index.value(group + QStringLiteral("/MaxSize"), size).toInt();
  } else if (type == QStringLiteral("Threshold")) {
    const int threshold = index.value(group + QStringLiteral("/Threshold"), 2).toInt();
    minimum -= threshold;
    maximum += threshold;
  }
  return {directory, minimum, maximum, scale};
}

[[nodiscard]] ThemeMetadata readTheme(const QString& theme, const QStringList& roots, SelectionCache& cache) {
  for (const auto& root : roots) {
    const QString theme_path = root + QLatin1Char('/') + theme;
    cache.watch(theme_path);
    const QString index_path = theme_path + QStringLiteral("/index.theme");
    if (!QFileInfo::exists(index_path)) {
      continue;
    }
    QSettings index(index_path, QSettings::IniFormat);
    // Enumerate slash-delimited INI sections before accessing their nested keys.
    index.allKeys();
    index.beginGroup(QStringLiteral("Icon Theme"));
    ThemeMetadata metadata;
    metadata.names = index.value(QStringLiteral("Directories")).toStringList();
    metadata.names.append(index.value(QStringLiteral("ScaledDirectories")).toStringList());
    metadata.names.removeAll(QString{});
    metadata.names.removeDuplicates();
    metadata.parents = index.value(QStringLiteral("Inherits")).toStringList();
    metadata.parents.removeAll(QString{});
    metadata.parents.removeDuplicates();
    index.endGroup();
    for (const auto& directory : metadata.names) {
      auto parsed = parseDirectory(index, directory);
      if (parsed.maximum > 0 && parsed.minimum <= parsed.maximum) {
        metadata.directories.append(std::move(parsed));
      }
    }
    return metadata;
  }
  return {};
}

// Search every root of a theme before walking its inherited themes.
[[nodiscard]] QString resolvePathInTheme(const QString& name, const QString& theme, const QStringList& roots,
                                         int requested, qreal scale, QSet<QString>& visited, QString& matched_theme,
                                         SelectionCache& cache) {
  if (visited.contains(theme)) {
    return {};
  }
  visited.insert(theme);
  const ThemeMetadata metadata = readTheme(theme, roots, cache);
  QString best_path;
  std::pair<bool, qreal> best_rank{true, std::numeric_limits<qreal>::infinity()};
  for (const auto& root : roots) {
    if (metadata.directories.isEmpty()) {
      break;
    }
    const QString theme_path = root + QLatin1Char('/') + theme;
    cache.watch(theme_path);
    for (const auto& directory : metadata.directories) {
      cache.watch(theme_path + QLatin1Char('/') + directory.name);
    }
    // GTK normalizes some dotted filenames when constructing its name table.
    const auto* candidates = name.contains(QLatin1Char('.')) ? nullptr : cache.indexFor(theme_path, metadata.names);
    const auto matches = candidates != nullptr ? candidates->value(name) : QSet<QString>{};
    for (const auto& directory : metadata.directories) {
      if (candidates != nullptr && !matches.contains(QDir::cleanPath(directory.name))) {
        continue;
      }
      const auto rank = directory.rank(requested, scale);
      if (rank >= best_rank) {
        continue;
      }
      for (const auto& extension : {QStringLiteral(".svg"), QStringLiteral(".png"), QStringLiteral(".xpm")}) {
        const QString path = theme_path + QLatin1Char('/') + directory.name + QLatin1Char('/') + name + extension;
        if (QFileInfo{path}.isFile()) {
          best_path = path;
          best_rank = rank;
          break;
        }
      }
    }
  }
  if (!best_path.isEmpty()) {
    matched_theme = theme;
    return best_path;
  }
  for (const auto& parent : metadata.parents) {
    const QString path = resolvePathInTheme(name, parent, roots, requested, scale, visited, matched_theme, cache);
    if (!path.isEmpty()) {
      return path;
    }
  }
  return {};
}

[[nodiscard]] QString resolveStandaloneIconPath(const QString& name, SelectionCache& cache) {
  if (name.isEmpty()) {
    return {};
  }
  for (const auto& directory : cache.context.fallback_paths) {
    cache.watch(directory);
    for (const auto& extension : {QStringLiteral(".png"), QStringLiteral(".xpm"), QStringLiteral(".svg")}) {
      const QString path = directory + QLatin1Char('/') + name + extension;
      if (QFileInfo{path}.isFile()) {
        return path;
      }
    }
  }
  return {};
}

Selection selectIconPath(const QString& source, QSize size, qreal scale, SelectionCache& cache) {
  const QString direct = directPath(source);
  if (!direct.isEmpty()) {
    const bool exists = QFileInfo{direct}.isFile();
    if (exists) {
      return {direct, QStringLiteral("direct"), {}, {}};
    }
    return {{}, QStringLiteral("miss"), {}, {}};
  }
  if (source.contains(QLatin1Char('/')) || source.contains(QLatin1Char(':'))) {
    return {{}, QStringLiteral("miss"), {}, {}};
  }
  const QString exact_name = source.endsWith(QStringLiteral(".svg")) ? source.chopped(4) : source;
  QString name = exact_name;
  const auto& roots = cache.context.roots;
  const auto& themes = cache.context.themes;
  const int requested = (std::max)(size.width(), size.height());
  while (!name.isEmpty()) {
    for (const auto& theme : themes) {
      QSet<QString> visited;
      QString matched_theme;
      const QString path = resolvePathInTheme(name, theme, roots, requested, scale, visited, matched_theme, cache);
      if (!path.isEmpty()) {
        QString outcome = QStringLiteral("exact");
        if (name != exact_name) {
          outcome = QStringLiteral("shortened");
        } else if (matched_theme != themes.constFirst()) {
          outcome = QStringLiteral("inherited");
        }
        return {path, outcome, matched_theme, name};
      }
    }
    if (name.endsWith(QStringLiteral("-symbolic"))) {
      break;
    }
    const qsizetype separator = name.lastIndexOf(QLatin1Char('-'));
    if (separator < 0) {
      break;
    }
    name.truncate(separator);
  }
  const QString standalone = resolveStandaloneIconPath(exact_name, cache);
  return {standalone, standalone.isEmpty() ? QStringLiteral("miss") : QStringLiteral("standalone"), {}, {}};
}

QString resolveWithContext(const QString& source, QSize size, qreal scale, const IconThemeContext& context) {
  static SelectionCache cache;
  const std::lock_guard lock{cache.mutex};
  cache.refresh();
  const QString cwd = QDir::currentPath();
  if (cache.context != context || cache.working_directory != cwd) {
    cache.paths.clear();
    cache.indexes.clear();
    cache.context = context;
    cache.working_directory = cwd;
  }
  // Direct paths still check existence on demand, including mutable resources
  // and symlinks. The selection cache is for theme names.
  if (source.contains(QLatin1Char('/')) || source.contains(QLatin1Char(':')) || QFileInfo::exists(source)) {
    const auto selected = selectIconPath(source, size, scale, cache);
    traceIconLookup(source, size, scale, selected.outcome);
    return selected.path;
  }
  const QStringList key{source, QString::number(size.width()), QString::number(size.height()),
                        QString::number(scale, 'g', 17)};
  if (auto* cached = cache.paths.object(key);
      cached != nullptr && (cached->path.isEmpty() || QFileInfo(cached->path).isFile())) {
    traceIconLookup(source, size, scale, cached->outcome, cached->theme, cached->matched_name, true);
    return cached->path;
  }
  const auto selected = selectIconPath(source, size, scale, cache);
  traceIconLookup(source, size, scale, selected.outcome, selected.theme, selected.matched_name);
  if (cache.enabled()) {
    cache.paths.insert(key, new Selection{selected});
  }
  return selected.path;
}

}  // namespace

IconThemeContext IconThemeResolver::themeContext() {
  return {iconThemeNames(), iconSearchRoots(), QIcon::fallbackSearchPaths()};
}

QString IconThemeResolver::resolveIconPath(const QString& source, QSize size, qreal scale) {
  return resolveWithContext(source, size, scale, themeContext());
}

IconAsset IconThemeResolver::resolveAsset(const QString& source, QSize size, qreal scale,
                                          const IconThemeContext& context) {
  return assetAt(resolveWithContext(source, size, scale, context));
}

IconAsset IconThemeResolver::resolveAsset(const QString& source, QSize size, qreal scale) {
  return assetAt(resolveIconPath(source, size, scale));
}

IconAsset IconThemeResolver::assetAt(const QString& path) {
  if (path.isEmpty()) {
    return {};
  }
  struct CachedAsset {
    IconAsset asset;
    AssetStamp stamp;
  };
  static std::mutex mutex;
  static QCache<QString, CachedAsset> cache{32 * 1024 * 1024};
  const std::lock_guard lock{mutex};
  const auto stamp = assetStamp(path);
  if (stamp) {
    if (const auto* cached = cache.object(path); cached != nullptr && cached->stamp == *stamp) {
      return cached->asset;
    }
  }
  const QByteArray bytes = readIconBytes(path);
  IconAsset asset{path, bytes, QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()};
  if (stamp && stamp == assetStamp(path) && !bytes.isEmpty()) {
    cache.insert(path, new CachedAsset{asset, *stamp}, bytes.size());
  }
  return asset;
}

QByteArray IconThemeResolver::readIconBytes(const QString& path) {
  return readFile(path,
                  path.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive) ? kMaximumSvgBytes : 8 * 1024 * 1024);
}

}  // namespace Holonight
