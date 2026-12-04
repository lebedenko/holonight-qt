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

#include <algorithm>
#include <cerrno>
#include <dirent.h>
#include <filesystem>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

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

std::optional<std::pair<time_t, long>> modificationTime(const QString& path) {
  struct stat info{};
  if (stat(QFile::encodeName(path).constData(), &info) != 0) {
    return std::nullopt;
  }
  return std::pair{info.st_mtim.tv_sec, info.st_mtim.tv_nsec};
}

// GTK's version 1 cache stores big-endian offsets to a hash table of names
// and to a directory table. Only the name and directory records affect selection.
std::optional<IconDirectories> readInstalledIndex(const QString& path, const QStringList& directories) {
  constexpr qsizetype maximum_cache_bytes = 32 * 1024 * 1024;
  const QString cache_path = path + QStringLiteral("/icon-theme.cache");
  const auto cache_time = modificationTime(cache_path);
  if (!cache_time || cache_time < modificationTime(path + QStringLiteral("/index.theme")) ||
      cache_time < modificationTime(path)) {
    return std::nullopt;
  }
  for (const auto& directory : directories) {
    if (cache_time < modificationTime(path + QLatin1Char('/') + directory)) {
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

bool scanIndex(const QString& path, const QStringList& directories, IconDirectories& result) {
  const auto close_directory = [](DIR* entries) { closedir(entries); };
  for (const auto& directory : directories) {
    const QByteArray full_path = QFile::encodeName(path + QLatin1Char('/') + directory);
    const std::unique_ptr<DIR, decltype(close_directory)> entries{opendir(full_path.constData()), close_directory};
    if (!entries) {
      if (errno == ENOENT || errno == ENOTDIR) {
        continue;
      }
      return false;
    }
    const QString key = QDir::cleanPath(directory);
    for (;;) {
      errno = 0;
      const auto* entry = readdir(entries.get());
      if (entry == nullptr) {
        if (errno != 0) {
          return false;
        }
        break;
      }
      if (entry->d_type == DT_DIR) {
        continue;
      }
      const QString file = QFile::decodeName(entry->d_name);
      if (!file.endsWith(QStringLiteral(".svg")) && !file.endsWith(QStringLiteral(".png")) &&
          !file.endsWith(QStringLiteral(".xpm"))) {
        continue;
      }
      result[file.chopped(4)].insert(key);
    }
  }
  return true;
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

const QStringList& themedExtensions() {
  static const QStringList extensions{QStringLiteral(".svg"), QStringLiteral(".png"), QStringLiteral(".xpm")};
  return extensions;
}

struct LookupDependencies {
  QSet<QString> watched_directories;
  QSet<int> watches;
  QSet<QString> paths;
  QSet<QString> listings;
  QSet<QString> missing_resources;
  bool valid = true;

  [[nodiscard]] bool current() const {
    // Missing resource paths can appear if a new resource bundle is registered.
    return valid && std::ranges::none_of(missing_resources, [](const auto& path) { return QFileInfo::exists(path); });
  }
};

using Dependency = std::shared_ptr<LookupDependencies>;
using Dependencies = QList<Dependency>;

struct Selection {
  QString path;
  QString outcome;
  QString theme;
  QString matched_name;
};

struct CachedSelection {
  Selection selection;
  Dependencies dependencies;
};

struct CachedTheme {
  ThemeMetadata metadata;
  Dependency dependencies;
};

struct CachedIndex {
  Dependency dependencies;
  Dependency theme;
  IconDirectories names;
  bool installed = false;
  QHash<QString, QString> resolved_directories;
  QCache<QString, QHash<QString, bool>> probed_names{256};
};

// Drain notifications synchronously so lookups also work outside a Qt event loop.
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
    QSet<QString> changed_paths;
    QSet<QString> changed_listings;
    alignas(inotify_event) char events[4096];
    for (;;) {
      const auto count = read(descriptor_, events, sizeof(events));
      if (count < 0 && errno == EINTR) {
        continue;
      }
      if (count < 0 && errno == EAGAIN) {
        break;
      }
      if (count <= 0) {
        reset();
        return;
      }
      for (qsizetype offset = 0; offset < count;) {
        const auto& event = *reinterpret_cast<const inotify_event*>(events + offset);
        offset += sizeof(event) + event.len;
        if ((event.mask & IN_Q_OVERFLOW) != 0) {
          reset();
          return;
        }
        const auto directories = (event.mask & IN_IGNORED) != 0 ? watched_.take(event.wd) : watched_.value(event.wd);
        for (const auto& directory : directories) {
          if (event.len == 0) {
            changed_paths.insert(directory);
            continue;
          }
          const QString name = QFile::decodeName(event.name);
          changed_paths.insert(QDir(directory).filePath(name));
          if ((event.mask & (IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_ATTRIB)) != 0) {
            changed_listings.insert(directory);
          }
        }
      }
    }
    if (changed_paths.isEmpty() && changed_listings.isEmpty()) {
      return;
    }
    std::erase_if(dependencies_, [&](const auto& weak) {
      const auto dependency = weak.lock();
      if (!dependency) {
        return true;
      }
      dependency->valid = dependency->valid && !dependency->paths.intersects(changed_paths) &&
                          !dependency->listings.intersects(changed_listings);
      return !dependency->valid;
    });
    pruneWatches();
  }

  [[nodiscard]] Dependency track() {
    if (++registrations_ == 256) {
      pruneWatches();
      registrations_ = 0;
    }
    auto dependency = std::make_shared<LookupDependencies>();
    dependency->valid = descriptor_ >= 0;
    dependencies_.push_back(dependency);
    return dependency;
  }

  QString watchFile(const QString& path, LookupDependencies& dependency) {
    const auto resolved = resolveWatchedPath(path, dependency);
    return resolved.empty() ? path : QFile::decodeName(resolved.c_str());
  }

  QString watchListing(const QString& path, LookupDependencies& dependency) {
    const auto resolved = resolveWatchedPath(path, dependency);
    if (resolved.empty()) {
      return {};
    }
    const QString directory = QFile::decodeName(resolved.c_str());
    if (!watchResolvedDirectory(directory, dependency)) {
      return {};
    }
    dependency.listings.insert(directory);
    return directory;
  }

  std::shared_ptr<CachedIndex> rootIndex(const QStringList& key, const QString& path, const ThemeMetadata& metadata,
                                         const Dependency& theme_dependency, Dependencies& consulted) {
    if (const auto* index = indexes_.object(key);
        index != nullptr && (*index)->dependencies->current() && (*index)->theme->current()) {
      consulted.append((*index)->dependencies);
      return *index;
    }

    auto entry = std::make_shared<CachedIndex>();
    entry->dependencies = track();
    entry->theme = theme_dependency;
    consulted.append(entry->dependencies);
    watchFile(path + QStringLiteral("/icon-theme.cache"), *entry->dependencies);
    watchFile(path + QStringLiteral("/index.theme"), *entry->dependencies);
    if (!watchListing(path, *entry->dependencies).isEmpty()) {
      for (const auto& directory : metadata.names) {
        const QString resolved = watchListing(path + QLatin1Char('/') + directory, *entry->dependencies);
        if (!resolved.isEmpty()) {
          entry->resolved_directories.insert(directory, resolved);
        }
      }
      if (entry->dependencies->valid && theme_dependency->valid) {
        if (auto installed = readInstalledIndex(path, metadata.names)) {
          entry->installed = true;
          entry->names = std::move(*installed);
        } else if (!scanIndex(path, metadata.names, entry->names)) {
          entry->dependencies->valid = false;
        }
      }
    }
    if (!entry->dependencies->valid || !theme_dependency->valid) {
      return {};
    }
    indexes_.insert(key, new std::shared_ptr<CachedIndex>{entry});
    return entry;
  }

  QString findThemedArtwork(CachedIndex* index, const QString& theme_path, const QString& directory,
                            const QString& name, Dependencies& consulted) {
    const auto artwork = [&](bool* present = nullptr) {
      return findArtwork(theme_path + QLatin1Char('/') + directory, name, themedExtensions(), consulted, present);
    };
    if (index == nullptr) {
      return artwork();
    }
    const auto resolved = index->resolved_directories.constFind(directory);
    if (resolved == index->resolved_directories.cend()) {
      return {};
    }
    const auto hinted = index->names.constFind(name);
    if (hinted != index->names.cend() && hinted->contains(QDir::cleanPath(directory))) {
      return artwork();
    }
    if (!index->installed) {
      return {};
    }

    // GTK can omit dangling aliases and normalize literal .symbolic names.
    // Multiple declared sizes can link to the same watched directory.
    auto* probes = index->probed_names.object(name);
    if (probes == nullptr) {
      probes = new QHash<QString, bool>;
      index->probed_names.insert(name, probes);
    }
    if (const auto probe = probes->constFind(*resolved); probe != probes->cend()) {
      return *probe ? artwork() : QString{};
    }
    bool present = false;
    const QString path = artwork(&present);
    probes->insert(*resolved, present);
    return path;
  }

  QString findArtwork(const QString& directory, const QString& name, const QStringList& extensions,
                      Dependencies& consulted, bool* present = nullptr) {
    for (const auto& extension : extensions) {
      const QString path = directory + QLatin1Char('/') + name + extension;
      if (path.startsWith(QStringLiteral(":/"))) {
        if (QFileInfo{path}.isFile()) {
          return path;
        }
        continue;
      }
      struct stat info{};
      if (lstat(QFile::encodeName(path).constData(), &info) != 0) {
        continue;
      }
      if (S_ISREG(info.st_mode)) {
        if (present != nullptr) {
          *present = true;
        }
        return path;
      }
      if (S_ISLNK(info.st_mode)) {
        if (present != nullptr) {
          *present = true;
        }
        auto dependency = track();
        watchFile(path, *dependency);
        consulted.append(std::move(dependency));
        // The target may have appeared while the watches were being registered.
        if (QFileInfo{path}.isFile()) {
          return path;
        }
      }
    }
    return {};
  }

  QCache<QStringList, CachedSelection> paths{2048};
  QCache<QStringList, CachedTheme> themes{16};
  std::mutex mutex;

 private:
  std::filesystem::path resolveWatchedPath(const QString& path, LookupDependencies& dependency) {
    if (!watchablePath(path, dependency)) {
      return {};
    }
    int links_left = 40;  // Linux caps pathname resolution at 40 symlink traversals.
    return watchAlias(QFile::encodeName(path).constData(), dependency, links_left);
  }

  // Walk one component at a time to retain dependencies on intermediate links and
  // stop at the first missing component. Its parent is already watched.
  std::filesystem::path watchAlias(std::filesystem::path path, LookupDependencies& dependency, int& links_left) {
    namespace fs = std::filesystem;
    if (!dependency.valid) {
      return {};
    }
    if (path.is_relative()) {
      path = fs::path(QFile::encodeName(QDir::currentPath()).constData()) / path;
    }
    auto resolved = path.root_path();
    for (const auto& component : path.relative_path()) {
      if (component.empty() || component == ".") {
        continue;
      }
      if (component == "..") {
        resolved = resolved.parent_path();
        continue;
      }
      const QString parent = QFile::decodeName(resolved.c_str());
      if (!watchResolvedDirectory(parent, dependency)) {
        return {};
      }
      const auto candidate = resolved / component;
      const QString candidate_path = QFile::decodeName(candidate.c_str());
      if (dependency.watched_directories.contains(candidate_path)) {
        resolved = candidate;
        continue;
      }
      dependency.paths.insert(candidate_path);
      std::error_code error;
      const auto status = fs::symlink_status(candidate, error);
      if (status.type() == fs::file_type::not_found) {
        return {};
      }
      if (error) {
        dependency.valid = false;
        return {};
      }
      if (fs::is_symlink(status)) {
        if (links_left-- == 0) {
          dependency.valid = false;
          return {};
        }
        const auto target = fs::read_symlink(candidate, error);
        if (error) {
          dependency.valid = false;
          return {};
        }
        resolved = watchAlias(resolved / target, dependency, links_left);
        if (resolved.empty()) {
          return {};
        }
      } else {
        resolved = candidate;
      }
    }
    return resolved;
  }

  void pruneWatches() {
    QSet<int> used;
    std::erase_if(dependencies_, [&](const auto& weak) {
      if (const auto dependency = weak.lock(); dependency && dependency->valid) {
        used.unite(dependency->watches);
        return false;
      }
      return true;
    });
    watched_.removeIf([&](QHash<int, QSet<QString>>::iterator entry) {
      if (used.contains(entry.key())) {
        return false;
      }
      inotify_rm_watch(descriptor_, entry.key());
      return true;
    });
  }

  void reset() {
    paths.clear();
    themes.clear();
    indexes_.clear();
    dependencies_.clear();
    watched_.clear();
    close(descriptor_);
    descriptor_ = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
  }

  static bool watchablePath(const QString& path, LookupDependencies& dependency) {
    if (path.startsWith(QStringLiteral(":/"))) {
      if (QFileInfo::exists(path)) {
        dependency.valid = false;
      } else {
        dependency.missing_resources.insert(path);
      }
      return false;
    }
    return dependency.valid;
  }

  bool watchResolvedDirectory(const QString& directory, LookupDependencies& dependency) {
    if (dependency.watched_directories.contains(directory)) {
      return true;
    }
    constexpr auto mask = IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_DELETE_SELF | IN_MOVE_SELF |
                          IN_CLOSE_WRITE | IN_ATTRIB | IN_ONLYDIR | IN_DONT_FOLLOW;
    const int watch = inotify_add_watch(descriptor_, QFile::encodeName(directory).constData(), mask);
    if (watch < 0) {
      if (errno != ENOTDIR && errno != ENOENT) {
        dependency.valid = false;
      }
      return false;
    }
    watched_[watch].insert(directory);
    dependency.watches.insert(watch);
    dependency.watched_directories.insert(directory);
    return true;
  }

  int descriptor_ = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
  QHash<int, QSet<QString>> watched_;
  QCache<QStringList, std::shared_ptr<CachedIndex>> indexes_{32};
  std::vector<std::weak_ptr<LookupDependencies>> dependencies_;
  int registrations_ = 0;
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

[[nodiscard]] std::optional<ThemeDirectory> parseDirectory(const QSettings& index, const QString& directory) {
  const QString group = directory.endsWith(QStringLiteral("/.")) ? directory.chopped(2) : directory;
  const int size = index.value(group + QStringLiteral("/Size"), 0).toInt();
  if (size <= 0) {
    return std::nullopt;
  }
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
  return ThemeDirectory{directory, minimum, maximum, scale};
}

[[nodiscard]] ThemeMetadata readTheme(const QString& theme, const QStringList& roots, SelectionCache& cache,
                                      LookupDependencies& dependency) {
  for (const auto& root : roots) {
    const QString theme_path = root + QLatin1Char('/') + theme;
    const QString index_path = theme_path + QStringLiteral("/index.theme");
    // QSettings caches parsed files by path, size and modification time. Use
    // the watched target so retargeting to a different file also changes its key.
    const QString watched_index = cache.watchFile(index_path, dependency);
    if (!QFileInfo::exists(watched_index)) {
      continue;
    }
    QSettings index(watched_index, QSettings::IniFormat);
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
      if (auto parsed = parseDirectory(index, directory); parsed && parsed->minimum <= parsed->maximum) {
        metadata.directories.append(std::move(*parsed));
      }
    }
    return metadata;
  }
  return {};
}

// Search every root of a theme before walking its inherited themes.
[[nodiscard]] QString resolvePathInTheme(const QString& name, const QString& theme, const QStringList& roots,
                                         int requested, qreal scale, QSet<QString>& visited, QString& matched_theme,
                                         SelectionCache& cache, Dependencies& consulted) {
  if (visited.contains(theme)) {
    return {};
  }
  visited.insert(theme);
  const bool relative_roots = std::ranges::any_of(roots, [](const auto& root) { return QDir::isRelativePath(root); });
  QStringList key{theme, relative_roots ? QDir::currentPath() : QString{}};
  key.append(roots);
  const auto* cached = cache.themes.object(key);
  CachedTheme loaded;
  if (cached == nullptr || !cached->dependencies->current()) {
    loaded.dependencies = cache.track();
    loaded.metadata = readTheme(theme, roots, cache, *loaded.dependencies);
    if (loaded.dependencies->valid) {
      cache.themes.insert(key, new CachedTheme{loaded});
    }
    cached = &loaded;
  }
  const auto& [metadata, dependency] = *cached;
  consulted.append(dependency);
  using RankedDirectory = std::pair<std::pair<bool, qreal>, const ThemeDirectory*>;
  std::vector<RankedDirectory> ranked;
  ranked.reserve(metadata.directories.size());
  for (const auto& directory : metadata.directories) {
    ranked.emplace_back(directory.rank(requested, scale), &directory);
  }
  std::stable_sort(ranked.begin(), ranked.end(),
                   [](const auto& left, const auto& right) { return left.first < right.first; });
  struct RootLookup {
    QString path;
    std::shared_ptr<CachedIndex> index;
  };
  QList<RootLookup> root_lookups;
  for (auto first = ranked.begin(); first != ranked.end();) {
    const auto last =
        std::find_if(first, ranked.end(), [&](const auto& candidate) { return candidate.first != first->first; });
    for (qsizetype i = 0; i < roots.size(); ++i) {
      if (i == root_lookups.size()) {
        const auto& root = roots[i];
        const QString theme_path = root + QLatin1Char('/') + theme;
        // The authoritative index can differ when the same root is queried in a different order.
        QStringList index_key{root};
        index_key.append(key);
        root_lookups.append({theme_path, cache.rootIndex(index_key, theme_path, metadata, dependency, consulted)});
      }
      const auto& [theme_path, index] = root_lookups[i];
      for (auto candidate = first; candidate != last; ++candidate) {
        const QString path = cache.findThemedArtwork(index.get(), theme_path, candidate->second->name, name, consulted);
        if (!path.isEmpty()) {
          matched_theme = theme;
          return path;
        }
      }
    }
    first = last;
  }
  for (const auto& parent : metadata.parents) {
    const QString path =
        resolvePathInTheme(name, parent, roots, requested, scale, visited, matched_theme, cache, consulted);
    if (!path.isEmpty()) {
      return path;
    }
  }
  return {};
}

[[nodiscard]] QString resolveStandaloneIconPath(const QString& name, const QStringList& directories,
                                                SelectionCache& cache, Dependencies& consulted) {
  if (name.isEmpty() || directories.isEmpty()) {
    return {};
  }
  const auto dependency = cache.track();
  consulted.append(dependency);
  const QStringList extensions{QStringLiteral(".png"), QStringLiteral(".xpm"), QStringLiteral(".svg")};
  for (const auto& directory : directories) {
    cache.watchListing(directory, *dependency);
    const QString path = cache.findArtwork(directory, name, extensions, consulted);
    if (!path.isEmpty()) {
      return path;
    }
  }
  return {};
}

Selection selectIconPath(const QString& source, QSize size, qreal scale, const IconThemeContext& context,
                         SelectionCache& cache, Dependencies& consulted) {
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
  const auto& roots = context.roots;
  const auto& themes = context.themes;
  const int requested = (std::max)(size.width(), size.height());
  while (!name.isEmpty()) {
    for (const auto& theme : themes) {
      QSet<QString> visited;
      QString matched_theme;
      const QString path =
          resolvePathInTheme(name, theme, roots, requested, scale, visited, matched_theme, cache, consulted);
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
  const QString standalone = resolveStandaloneIconPath(exact_name, context.fallback_paths, cache, consulted);
  return {standalone, standalone.isEmpty() ? QStringLiteral("miss") : QStringLiteral("standalone"), {}, {}};
}

QString resolveWithContext(const QString& source, QSize size, qreal scale, const IconThemeContext& context) {
  static SelectionCache cache;
  const std::lock_guard lock{cache.mutex};
  cache.refresh();
  Dependencies consulted;
  // Direct paths still check existence on demand, including mutable resources and symlinks.
  if (source.contains(QLatin1Char('/')) || source.contains(QLatin1Char(':')) || QFileInfo::exists(source)) {
    const auto selected = selectIconPath(source, size, scale, context, cache, consulted);
    traceIconLookup(source, size, scale, selected.outcome);
    return selected.path;
  }
  const auto relative = [](const QString& path) { return QDir::isRelativePath(path); };
  const bool relative_paths =
      std::ranges::any_of(context.roots, relative) || std::ranges::any_of(context.fallback_paths, relative);
  const QString cwd = relative_paths ? QDir::currentPath() : QString{};
  QStringList key{source,
                  QString::number(size.width()),
                  QString::number(size.height()),
                  QString::number(scale, 'g', 17),
                  QString::number(context.themes.size()),
                  QString::number(context.roots.size()),
                  cwd};
  key.append(context.themes);
  key.append(context.roots);
  key.append(context.fallback_paths);
  const auto valid = [](const Dependencies& dependencies) {
    return std::ranges::all_of(dependencies, [](const auto& dependency) { return dependency->current(); });
  };
  if (auto* cached = cache.paths.object(key);
      cached != nullptr && valid(cached->dependencies) &&
      (cached->selection.path.isEmpty() || QFileInfo(cached->selection.path).isFile())) {
    const auto& selected = cached->selection;
    traceIconLookup(source, size, scale, selected.outcome, selected.theme, selected.matched_name, true);
    return selected.path;
  }
  const auto selected = selectIconPath(source, size, scale, context, cache, consulted);
  traceIconLookup(source, size, scale, selected.outcome, selected.theme, selected.matched_name);
  if (valid(consulted)) {
    cache.paths.insert(key, new CachedSelection{selected, std::move(consulted)});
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
