// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "gtkiconcache.h"
#include "iconlookuptrace.h"
#include "iconrenderer.h"
#include "iconthemeresolver_p.h"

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
#include <QThread>
#include <QThreadPool>
#include <QUrl>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <tuple>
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

std::optional<std::pair<time_t, long>> modificationTime(const QString& path) {
  struct stat info{};
  if (stat(QFile::encodeName(path).constData(), &info) != 0) {
    return std::nullopt;
  }
  return std::pair{info.st_mtim.tv_sec, info.st_mtim.tv_nsec};
}

std::optional<GtkIconCache> readInstalledIndex(const QString& path, const QStringList& directories) {
  constexpr qsizetype maximum_cache_bytes = 32 * 1024 * 1024;
  const QString cache_path = path + QStringLiteral("/icon-theme.cache");
  const auto cache_time = modificationTime(cache_path);
  if (!cache_time || cache_time < modificationTime(path + QStringLiteral("/index.theme")) ||
      cache_time < modificationTime(path)) {
    return {};
  }
  for (const auto& directory : directories) {
    if (cache_time < modificationTime(path + QLatin1Char('/') + directory)) {
      return {};
    }
  }

  return GtkIconCache::open(readFile(cache_path, maximum_cache_bytes));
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
      const QString file = QFile::decodeName(std::data(entry->d_name));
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
  bool exact_only;

  [[nodiscard]] std::tuple<qreal, bool, qreal> rank(int requested, qreal requested_scale, int logical_extent) const {
    const qreal pixels = requested * requested_scale;
    const qreal physical_distance = std::max({(minimum * scale) - pixels, pixels - (maximum * scale), qreal{0}});
    if (logical_extent > 0) {
      const qreal logical_distance = std::max({minimum - logical_extent, logical_extent - maximum, qreal{0}});
      return {logical_distance, false, physical_distance};
    }
    const bool exact = requested_scale == scale && requested >= minimum && requested <= maximum;
    return {0, !exact, physical_distance};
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

std::atomic<quint64> artwork_revision{0};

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
  std::optional<GtkIconCache> installed;
  QString last_name;
  QSet<QString> last_hints;
  bool malformed = false;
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
    std::array<char, 4096> events{};
    for (;;) {
      // The descriptor is opened with IN_NONBLOCK, including after reset.
      // NOLINTNEXTLINE(clang-analyzer-unix.BlockInCriticalSection)
      const auto count = read(descriptor_, events.data(), events.size());
      if (count < 0 && errno == EINTR) {
        continue;
      }
      if (count < 0 && errno == EAGAIN) {
        break;
      }
      if (count <= 0 || !decodeEvents(QByteArrayView{events.data(), count}, changed_paths, changed_listings)) {
        ++artwork_revision;
        reset();
        return;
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
      if (!dependency->valid) {
        ++artwork_revision;
      }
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

  QString watchListing(const QString& path, LookupDependencies& dependency, qsizetype watched_prefix_length = 0) {
    const auto resolved = resolveWatchedPath(path, dependency, watched_prefix_length);
    if (resolved.empty()) {
      return {};
    }
    QString directory = QFile::decodeName(resolved.c_str());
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
    const QString watched_root = watchListing(path, *entry->dependencies);
    if (!watched_root.isEmpty()) {
      const qsizetype prefix_length = watched_root == path ? path.size() : 0;
      for (const auto& directory : metadata.names) {
        const QString resolved = watchListing(path + QLatin1Char('/') + directory, *entry->dependencies, prefix_length);
        if (!resolved.isEmpty()) {
          entry->resolved_directories.insert(directory, resolved);
        }
      }
      if (entry->dependencies->valid && theme_dependency->valid) {
        entry->installed = readInstalledIndex(path, metadata.names);
        if (!entry->installed && !scanIndex(path, metadata.names, entry->names)) {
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
    const auto key = QDir::cleanPath(directory);
    if (!index->installed) {
      const auto hinted = index->names.constFind(name);
      return hinted != index->names.cend() && hinted->contains(key) ? artwork() : QString{};
    }
    if (index->malformed) {
      return artwork();
    }
    if (index->last_name != name) {
      auto hints = index->installed->directoriesFor(name);
      if (!hints) {
        index->malformed = true;
        return artwork();
      }
      index->last_name = name;
      index->last_hints = std::move(*hints);
    }
    if (index->last_hints.contains(key)) {
      return artwork();
    }

    // GTK can omit dangling aliases and normalize literal .symbolic names.
    // Multiple declared sizes can link to the same watched directory.
    auto* probes = index->probed_names.object(name);
    if (probes != nullptr) {
      if (const auto probe = probes->constFind(*resolved); probe != probes->cend()) {
        return *probe ? artwork() : QString{};
      }
    }
    bool present = false;
    const QString path = artwork(&present);
    if (probes != nullptr) {
      probes->insert(*resolved, present);
    } else {
      auto new_probes = std::make_unique<QHash<QString, bool>>();
      new_probes->insert(*resolved, present);
      index->probed_names.insert(name, new_probes.release());
    }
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

  auto& paths() { return paths_; }
  auto& themes() { return themes_; }
  auto& mutex() { return mutex_; }

 private:
  bool decodeEvents(QByteArrayView events, QSet<QString>& changed_paths, QSet<QString>& changed_listings) {
    constexpr qsizetype kHeaderSize = sizeof(inotify_event);
    while (events.size() >= kHeaderSize) {
      inotify_event event{};
      std::memcpy(&event, events.data(), kHeaderSize);
      events = events.sliced(kHeaderSize);
      const qsizetype length = event.len;
      if (length > events.size() || (event.mask & IN_Q_OVERFLOW) != 0) {
        return false;
      }
      const auto name_bytes = events.first(length);
      const auto terminator = name_bytes.indexOf('\0');
      if (length != 0 && terminator < 0) {
        return false;
      }
      const auto directories = (event.mask & IN_IGNORED) != 0 ? watched_.take(event.wd) : watched_.value(event.wd);
      const QString name = length == 0 ? QString{} : QFile::decodeName(name_bytes.data());
      for (const auto& directory : directories) {
        if (length == 0) {
          changed_paths.insert(directory);
          continue;
        }
        changed_paths.insert(QDir(directory).filePath(name));
        if ((event.mask & (IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_ATTRIB)) != 0) {
          changed_listings.insert(directory);
        }
      }
      events = events.sliced(length);
    }
    return events.isEmpty();
  }

  std::filesystem::path resolveWatchedPath(const QString& path, LookupDependencies& dependency,
                                           qsizetype watched_prefix_length = 0) {
    if (!watchablePath(path, dependency)) {
      return {};
    }
    int links_left = 40;  // Linux caps pathname resolution at 40 symlink traversals.
    if (watched_prefix_length > 0) {
      // Reuse only exact, resolved directory spellings already watched by this
      // dependency. Any unrecognized component still goes through the walker.
      qsizetype prefix_length = path.size();
      while (prefix_length > watched_prefix_length) {
        if (dependency.watched_directories.contains(path.first(prefix_length))) {
          break;
        }
        prefix_length = path.lastIndexOf(QLatin1Char('/'), prefix_length - 1);
      }
      std::filesystem::path prefix{QFile::encodeName(path.first(prefix_length)).constData()};
      if (prefix_length == path.size()) {
        return prefix;
      }
      const std::filesystem::path suffix{QFile::encodeName(path.sliced(prefix_length + 1)).constData()};
      return watchComponents(std::move(prefix), suffix, dependency, links_left);
    }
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
    return watchComponents(path.root_path(), path, dependency, links_left);
  }

  std::filesystem::path watchComponents(std::filesystem::path resolved, const std::filesystem::path& suffix,
                                        LookupDependencies& dependency, int& links_left) {
    namespace fs = std::filesystem;
    for (const auto& component : suffix.relative_path()) {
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
      if (!fs::is_symlink(status)) {
        resolved = candidate;
        continue;
      }
      resolved = followLink(resolved, candidate, dependency, links_left);
      if (resolved.empty()) {
        return {};
      }
    }
    return resolved;
  }

  std::filesystem::path followLink(const std::filesystem::path& parent, const std::filesystem::path& link,
                                   LookupDependencies& dependency, int& links_left) {
    if (links_left-- == 0) {
      dependency.valid = false;
      return {};
    }
    std::error_code error;
    const auto target = std::filesystem::read_symlink(link, error);
    if (error) {
      dependency.valid = false;
      return {};
    }
    return watchAlias(parent / target, dependency, links_left);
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
    paths_.clear();
    themes_.clear();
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

  QCache<QStringList, const CachedSelection> paths_{2048};
  QCache<QStringList, CachedTheme> themes_{16};
  std::mutex mutex_;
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
    return AssetStamp{
        .device = 0,
        .inode = 0,
        .size = resource.size(),
        .modified_seconds = resource.lastModified().toMSecsSinceEpoch(),
        .modified_ns = 0,
        .changed_seconds = 0,
        .changed_ns = 0,
        .resource_data = resource.data(),
    };
  }
  struct stat info{};
  if (stat(QFile::encodeName(path).constData(), &info) != 0 || !S_ISREG(info.st_mode)) {
    return std::nullopt;
  }
  return AssetStamp{
      .device = info.st_dev,
      .inode = info.st_ino,
      .size = info.st_size,
      .modified_seconds = info.st_mtim.tv_sec,
      .modified_ns = info.st_mtim.tv_nsec,
      .changed_seconds = info.st_ctim.tv_sec,
      .changed_ns = info.st_ctim.tv_nsec,
  };
}

[[nodiscard]] std::optional<ThemeDirectory> parseDirectory(const QSettings& index, const QString& directory) {
  // Legacy scale entries share an artwork path but have distinct INI sections.
  const int size = index.value(directory + QStringLiteral("/Size"), 0).toInt();
  if (size <= 0) {
    return std::nullopt;
  }
  const int scale = std::max(1, index.value(directory + QStringLiteral("/Scale"), 1).toInt());
  const QString type = index.value(directory + QStringLiteral("/Type"), QStringLiteral("Threshold")).toString();
  qreal minimum = size;
  qreal maximum = size;
  if (type == QStringLiteral("Scalable")) {
    minimum = index.value(directory + QStringLiteral("/MinSize"), size).toInt();
    maximum = index.value(directory + QStringLiteral("/MaxSize"), size).toInt();
  } else if (type == QStringLiteral("Threshold")) {
    const int threshold = index.value(directory + QStringLiteral("/Threshold"), 2).toInt();
    minimum -= threshold;
    maximum += threshold;
  }
  const auto context = index.value(directory + QStringLiteral("/Context")).toString();
  return ThemeDirectory{
      .name = directory,
      .minimum = minimum,
      .maximum = maximum,
      .scale = scale,
      .exact_only = context == QStringLiteral("Applications") || context == QStringLiteral("MimeTypes"),
  };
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

auto rankDirectories(const ThemeMetadata& metadata, int requested, qreal scale, int logical_extent, bool shortened) {
  using RankedDirectory = std::pair<std::tuple<qreal, bool, qreal>, const ThemeDirectory*>;
  std::vector<RankedDirectory> ranked;
  ranked.reserve(metadata.directories.size());
  for (const auto& directory : metadata.directories) {
    if (shortened && directory.exact_only) {
      continue;
    }
    ranked.emplace_back(directory.rank(requested, scale, logical_extent), &directory);
  }
  std::ranges::stable_sort(ranked, {}, &RankedDirectory::first);
  return ranked;
}

// Search every root of a theme before walking its inherited themes.
[[nodiscard]] QString resolvePathInTheme(const QString& name, const QString& theme, const QStringList& roots,
                                         int requested, qreal scale, int logical_extent, QSet<QString>& visited,
                                         QString& matched_theme, SelectionCache& cache, Dependencies& consulted,
                                         bool shortened) {
  if (visited.contains(theme)) {
    return {};
  }
  visited.insert(theme);
  const bool relative_roots = std::ranges::any_of(roots, [](const auto& root) { return QDir::isRelativePath(root); });
  QStringList key{theme, relative_roots ? QDir::currentPath() : QString{}};
  key.append(roots);
  const auto* cached = cache.themes().object(key);
  CachedTheme loaded;
  if (cached == nullptr || !cached->dependencies->current()) {
    loaded.dependencies = cache.track();
    loaded.metadata = readTheme(theme, roots, cache, *loaded.dependencies);
    if (loaded.dependencies->valid) {
      cache.themes().insert(key, new CachedTheme{loaded});
    }
    cached = &loaded;
  }
  const auto& [metadata, dependency] = *cached;
  consulted.append(dependency);
  const auto ranked = rankDirectories(metadata, requested, scale, logical_extent, shortened);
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
        root_lookups.append(
            {.path = theme_path, .index = cache.rootIndex(index_key, theme_path, metadata, dependency, consulted)});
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
    const QString path = resolvePathInTheme(name, parent, roots, requested, scale, logical_extent, visited,
                                            matched_theme, cache, consulted, shortened);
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

// Synchronous platform icon engines must never queue behind a Quick image
// worker. Each lane owns its indexes and inotify stream, including misses.
SelectionCache& selections(bool main_thread) {
  static SelectionCache caches[2];
  return caches[static_cast<int>(main_thread)];
}

struct Candidate {
  QString name;
  bool shortened;
};

Selection selectExact(const Candidate& candidate, QSize size, qreal scale, const IconThemeContext& context,
                      SelectionCache& cache, Dependencies& consulted, int logical_extent) {
  QSet<QString> visited;
  QString theme;
  QString path;
  QString outcome = QStringLiteral("miss");
  for (const auto& current : context.themes) {
    path = resolvePathInTheme(candidate.name, current, context.roots, std::max(size.width(), size.height()), scale,
                              logical_extent, visited, theme, cache, consulted, candidate.shortened);
    if (!path.isEmpty()) {
      outcome = theme == context.themes.first() ? QStringLiteral("exact") : QStringLiteral("inherited");
      break;
    }
  }
  if (path.isEmpty()) {
    path = resolveStandaloneIconPath(candidate.name, context.fallback_paths, cache, consulted);
    if (!path.isEmpty()) {
      outcome = QStringLiteral("standalone");
    }
  }
  if (path.isEmpty()) {
    return {.path = {}, .outcome = outcome, .theme = {}, .matched_name = {}};
  }
  auto file = cache.track();
  cache.watchFile(path, *file);
  consulted.append(file);
  return {
      .path = path,
      .outcome = candidate.shortened ? QStringLiteral("shortened") : outcome,
      .theme = theme,
      .matched_name = candidate.name,
  };
}

// Cache each exact search independently. Replaying the ordered candidates preserves
// priority even when a higher-priority miss becomes available.
Selection exactSelection(const Candidate& candidate, QSize size, qreal scale, const IconThemeContext& context,
                         int logical_extent, bool& all_cached) {
  const auto& source = candidate.name;
  Dependencies consulted;
  const auto relative = [](const QString& path) { return QDir::isRelativePath(path); };
  const bool relative_paths =
      std::ranges::any_of(context.roots, relative) || std::ranges::any_of(context.fallback_paths, relative);
  const QString cwd = relative_paths ? QDir::currentPath() : QString{};
  QStringList key{
      source,
      QString::number(static_cast<int>(candidate.shortened)),
      QString::number(size.width()),
      QString::number(size.height()),
      QString::number(scale, 'g', 17),
      QString::number(logical_extent),
      QString::number(context.themes.size()),
      QString::number(context.roots.size()),
      cwd,
  };
  key.append(context.themes);
  key.append(context.roots);
  key.append(context.fallback_paths);
  const auto valid = [](const Dependencies& dependencies) {
    return std::ranges::all_of(dependencies, [](const auto& dependency) { return dependency->current(); });
  };
  auto& cache = selections(QThread::isMainThread());
  const std::scoped_lock lock{cache.mutex()};
  cache.refresh();
  if (const auto* cached = cache.paths().object(key);
      cached != nullptr && valid(cached->dependencies) &&
      (cached->selection.path.isEmpty() || QFileInfo(cached->selection.path).isFile())) {
    return cached->selection;
  }
  all_cached = false;
  const auto selected = selectExact(candidate, size, scale, context, cache, consulted, logical_extent);
  // Drain changes that raced discovery before publishing the snapshot.
  cache.refresh();
  if (valid(consulted)) {
    cache.paths().insert(key, new CachedSelection{.selection = selected, .dependencies = std::move(consulted)});
  }
  return selected;
}

ResolvedIcon resolveCandidates(const QList<Candidate>& candidates, QSize size, qreal scale,
                               const IconThemeContext& context, int logical_extent = 0) {
  if (candidates.isEmpty() || size.isEmpty() || !qIsFinite(scale) || scale <= 0) {
    return {};
  }
  bool all_cached = true;
  for (const auto& candidate : candidates) {
    if (candidate.name.isEmpty() || candidate.name.contains(QLatin1Char('/')) ||
        candidate.name.contains(QLatin1Char(':'))) {
      continue;
    }
    const auto selected = exactSelection(candidate, size, scale, context, logical_extent, all_cached);
    auto asset = assetAt(selected.path);
    if (asset.isValid()) {
      asset.name = selected.matched_name;
      traceIconLookup(candidates.first().name, size, scale, selected.outcome, selected.theme, asset.name, all_cached);
      return asset;
    }
  }
  traceIconLookup(candidates.first().name, size, scale, QStringLiteral("miss"), {}, {}, all_cached);
  return {};
}

bool visibleArtwork(const ResolvedIcon& asset) {
  const auto image = IconRenderer::renderImage(asset.path, asset.bytes, {64, 64}, {}, false, false);
  for (int row = 0; row < image.height(); ++row) {
    for (int column = 0; column < image.width(); ++column) {
      if (qAlpha(image.pixel(column, row)) != 0) {
        return true;
      }
    }
  }
  return false;
}

}  // namespace

IconThemeContext IconThemeContext::current() {
  return {.themes = iconThemeNames(), .roots = iconSearchRoots(), .fallback_paths = QIcon::fallbackSearchPaths()};
}

quint64 artworkRevision() {
  return artwork_revision.load();
}

void requestArtworkRefresh() {
  // All engines share one outstanding drain. A busy lane drains its own
  // descriptor on lookup. Never queue a worker waiting for that lane.
  static std::atomic_flag pending;
  if (!pending.test_and_set()) {
    QThreadPool::globalInstance()->start([] {
      for (bool main_thread : {false, true}) {
        auto& cache = selections(main_thread);
        const std::unique_lock lock{cache.mutex(), std::try_to_lock};
        if (lock) {
          cache.refresh();
        }
      }
      pending.clear();
    });
  }
}

ResolvedIcon IconThemeResolver::resolve(const QString& name, QSize size, qreal dpr) {
  return IconThemeContext::current().resolve(name, size, dpr);
}

ResolvedIcon IconThemeResolver::resolve(const QStringList& names, QSize size, qreal dpr) {
  return IconThemeContext::current().resolve(names, size, dpr);
}

ResolvedIcon IconThemeContext::resolve(const QString& source, QSize size, qreal scale, int logical_extent) const {
  if (source.contains(QLatin1Char('/')) || source.contains(QLatin1Char(':'))) {
    return {};
  }
  QList<Candidate> candidates;
  QString name = source;
  while (!name.isEmpty()) {
    candidates.append({.name = name, .shortened = !candidates.empty()});
    const auto separator = name.lastIndexOf(QLatin1Char('-'));
    if (separator < 0) {
      break;
    }
    name.truncate(separator);
  }
  return resolveCandidates(candidates, size, scale, *this, logical_extent);
}

ResolvedIcon IconThemeContext::resolve(const QStringList& names, QSize size, qreal scale) const {
  QList<Candidate> candidates;
  for (const auto& name : names) {
    candidates.append({.name = name, .shortened = false});
  }
  return resolveCandidates(candidates, size, scale, *this);
}

ResolvedIcon sourceAsset(const QString& source) {
  auto asset = assetAt(directPath(source));
  traceIconLookup(source, {}, 1, QStringLiteral("direct"));
  return asset;
}

ResolvedIcon assetAt(const QString& path) {
  if (path.isEmpty()) {
    return {};
  }
  struct CachedAsset {
    ResolvedIcon asset;
    AssetStamp stamp;
  };
  static std::mutex mutex;
  static QCache<QString, CachedAsset> cache{32 * 1024 * 1024};
  const auto stamp = assetStamp(path);
  if (stamp) {
    const std::scoped_lock lock{mutex};
    if (const auto* cached = cache.object(path); cached != nullptr && cached->stamp == *stamp) {
      return cached->asset;
    }
  }
  if (!stamp) {
    return {};
  }
  const bool svg = path.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive);
  QByteArray bytes = readFile(path, svg ? kMaximumSvgBytes : 8 * 1024 * 1024);
  if (bytes.isEmpty() && svg) {
    return {};
  }
  if (svg) {
    // The bounded read can reserve megabytes for a tiny SVG. Release the
    // unused capacity before the cache and callers share the buffer.
    bytes.squeeze();
  }
  QCryptographicHash hash(QCryptographicHash::Sha256);
  if (bytes.isEmpty()) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) {
      return {};
    }
  } else {
    hash.addData(bytes);
  }
  ResolvedIcon asset{
      .name = {},
      .path = path,
      .bytes = bytes,
      .revision = hash.result().toHex(),
  };
  if (!visibleArtwork(asset)) {
    asset = {};
  }
  if (stamp == assetStamp(path) && !bytes.isEmpty()) {
    const std::scoped_lock lock{mutex};
    cache.insert(path, new CachedAsset{.asset = asset, .stamp = *stamp}, bytes.size());
  }
  return asset;
}

}  // namespace Holonight
