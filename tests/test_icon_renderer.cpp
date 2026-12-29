// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "gtkiconcache.h"
#include "hniconengine.h"
#include "hniconimageprovider.h"
#include "holonight/appearance_reader.h"
#include "holonight/palette.h"
#include "iconrenderer.h"
#include "iconthemeresolver_p.h"
#include "themeresolver.h"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QPalette>
#include <QSaveFile>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QUrl>
#include <QUrlQuery>

#include <array>
#include <barrier>
#include <gtest/gtest.h>
#include <thread>
#include <unistd.h>

namespace {

constexpr auto kSemanticSvg = R"(
<svg xmlns=")"
                              "http:"
                              R"(//www.w3.org/2000/svg" width="50" height="10" viewBox="0 0 50 10">
  <style type="text/css" id="current-color-scheme">
    .ColorScheme-Text { color:#111111; }
    .ColorScheme-Highlight { color:#222222; }
    .ColorScheme-PositiveText { color:#333333; }
    .ColorScheme-NeutralText { color:#444444; }
    .ColorScheme-NegativeText { color:#555555; }
  </style>
  <rect class="ColorScheme-Text" fill="currentColor" x="0" y="0" width="10" height="10"/>
  <rect class="ColorScheme-Highlight" fill="currentColor" x="10" y="0" width="10" height="10"/>
  <rect class="ColorScheme-PositiveText" fill="currentColor" x="20" y="0" width="10" height="10"/>
  <rect class="ColorScheme-NeutralText" fill="currentColor" x="30" y="0" width="10" height="10"/>
  <rect class="ColorScheme-NegativeText" fill="currentColor" x="40" y="0" width="10" height="10"/>
</svg>
)";

constexpr auto kHardcodedMonochromeSvg = R"(
<svg xmlns=")"
                                         "http:"
                                         R"(//www.w3.org/2000/svg" width="30" height="10" viewBox="0 0 30 10">
  <rect style="opacity:0;fill:#808080;" x="0" y="0" width="30" height="10"/>
  <rect style="fill:#c0caf5;" x="0" y="0" width="10" height="10"/>
  <rect fill="#112233" x="10" y="0" width="10" height="10"/>
  <line x1="20" y1="5" x2="30" y2="5" stroke="#445566" stroke-width="10"/>
</svg>
)";

[[nodiscard]] Holonight::IconSemanticColors semanticColors(const QColor& text = QColor{QStringLiteral("#ff0000")}) {
  return {
      .text = text,
      .highlight = QColor{QStringLiteral("#00ff00")},
      .positive = QColor{QStringLiteral("#0000ff")},
      .neutral = QColor{QStringLiteral("#ffff00")},
      .negative = QColor{QStringLiteral("#ff00ff")},
  };
}

QByteArray rasterFixture() {
  QByteArray data;
  QBuffer buffer(&data);
  buffer.open(QIODevice::WriteOnly);
  QImage image(8, 8, QImage::Format_ARGB32);
  image.fill(Qt::red);
  image.save(&buffer, "PNG");
  return data;
}
void writeFile(const QString& path, const QByteArray& contents) {
  QFile file = QFile{path};
  const bool opened = file.open(QIODevice::WriteOnly | QIODevice::Truncate);
  ASSERT_TRUE(opened);
  ASSERT_EQ(file.write(contents), contents.size());
}

[[nodiscard]] QString providerId(const QString& source, int size, const QColor& color) {
  QUrlQuery query;
  query.addQueryItem(QStringLiteral("size"), QString::number(size));
  query.addQueryItem(QStringLiteral("color"), color.name(QColor::HexArgb));
  query.addQueryItem(QStringLiteral("highlight"), QStringLiteral("#ff00ff00"));
  query.addQueryItem(QStringLiteral("positive"), QStringLiteral("#ff0000ff"));
  query.addQueryItem(QStringLiteral("neutral"), QStringLiteral("#ffffff00"));
  query.addQueryItem(QStringLiteral("negative"), QStringLiteral("#ffff00ff"));
  query.addQueryItem(QStringLiteral("palette"), QStringLiteral("test"));
  return QString::fromLatin1(QUrl::toPercentEncoding(source)) + QLatin1Char('?') + query.toString(QUrl::FullyEncoded);
}

}  // namespace

TEST(IconRenderer, RendersExactSemanticClassColors) {
  const QImage image = Holonight::IconRenderer::renderSvg(QByteArray{kSemanticSvg}, QSize{50, 10}, semanticColors());
  ASSERT_FALSE(image.isNull());

  EXPECT_EQ(image.pixelColor(5, 5), QColor(QStringLiteral("#ff0000")));
  EXPECT_EQ(image.pixelColor(15, 5), QColor(QStringLiteral("#00ff00")));
  EXPECT_EQ(image.pixelColor(25, 5), QColor(QStringLiteral("#0000ff")));
  EXPECT_EQ(image.pixelColor(35, 5), QColor(QStringLiteral("#ffff00")));
  EXPECT_EQ(image.pixelColor(45, 5), QColor(QStringLiteral("#ff00ff")));
}

TEST(IconRenderer, PreservesOrdinaryPaintAndRecolorsSymbolicMask) {
  const auto colors = semanticColors(QColor{QStringLiteral("#123456")});
  const QImage image = Holonight::IconRenderer::renderSvg(QByteArray{kHardcodedMonochromeSvg}, QSize{30, 10}, colors);
  ASSERT_FALSE(image.isNull());
  EXPECT_EQ(image.pixelColor(5, 5), QColor(QStringLiteral("#c0caf5")));
  EXPECT_EQ(image.pixelColor(15, 5), QColor(QStringLiteral("#112233")));
  EXPECT_EQ(image.pixelColor(25, 5), QColor(QStringLiteral("#445566")));
  const QImage symbolic =
      Holonight::IconRenderer::renderSvg(QByteArray{kHardcodedMonochromeSvg}, QSize{30, 10}, colors, true);
  EXPECT_EQ(symbolic.pixelColor(5, 5), colors.text);
  EXPECT_EQ(symbolic.pixelColor(15, 5), colors.text);
  EXPECT_EQ(symbolic.pixelColor(25, 5), colors.text);
}

TEST(IconRenderer, RendersAtRequestedImageSize) {
  const QImage image = Holonight::IconRenderer::renderSvg(QByteArray{kSemanticSvg}, QSize{25, 5}, semanticColors());
  ASSERT_FALSE(image.isNull());
  EXPECT_EQ(image.size(), QSize(25, 5));
  EXPECT_EQ(image.devicePixelRatio(), 1.0);
}

TEST(IconRenderer, KeepsFixedPaintAlongsideSemanticRoles) {
  const QByteArray svg = R"(<svg xmlns='http://www.w3.org/2000/svg' width='20' height='10'>
    <style id="current-color-scheme">.ColorScheme-Text{color:#111111}</style>
    <rect class='ColorScheme-Text' fill='currentColor' width='10' height='10'/>
    <rect x='10' width='10' height='10' fill='#123456'/>
  </svg>)";
  const QImage image = Holonight::IconRenderer::renderSvg(svg, QSize{20, 10}, semanticColors());
  ASSERT_FALSE(image.isNull());
  EXPECT_EQ(image.pixelColor(5, 5), Qt::red);
  EXPECT_EQ(image.pixelColor(15, 5), QColor{QStringLiteral("#123456")});
}

TEST(HnIconImageProvider, CachesBySourceSizeAndColor) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("icon.svg"));
  writeFile(path, QByteArray{kSemanticSvg});
  const QByteArray resolved_svg = Holonight::sourceAsset(path).bytes;
  ASSERT_FALSE(resolved_svg.isEmpty());
  ASSERT_FALSE(Holonight::IconRenderer::renderSvg(resolved_svg, QSize{50, 50}, semanticColors()).isNull());

  Holonight::HnIconImageProvider provider;
  QSize image_size;

  const QImage first = provider.requestImage(providerId(path, 50, QColor{QStringLiteral("#ff0000")}), &image_size, {});
  ASSERT_FALSE(first.isNull());
  EXPECT_EQ(provider.cacheSize(), 1);

  const QImage same = provider.requestImage(providerId(path, 50, QColor{QStringLiteral("#ff0000")}), &image_size, {});
  ASSERT_FALSE(same.isNull());
  EXPECT_EQ(provider.cacheSize(), 1);

  const QImage other_color =
      provider.requestImage(providerId(path, 50, QColor{QStringLiteral("#00ffff")}), &image_size, {});
  ASSERT_FALSE(other_color.isNull());
  EXPECT_EQ(provider.cacheSize(), 2);

  const QImage other_size =
      provider.requestImage(providerId(path, 24, QColor{QStringLiteral("#00ffff")}), &image_size, {});
  ASSERT_FALSE(other_size.isNull());
  EXPECT_EQ(provider.cacheSize(), 3);
}

TEST(HnIconImageProvider, RejectsOversizedRenderDimensions) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("icon.svg"));
  writeFile(path, QByteArray{kSemanticSvg});

  Holonight::HnIconImageProvider provider;
  QSize image_size = QSize{1, 1};
  const QImage image =
      provider.requestImage(providerId(path, 24, QColor{QStringLiteral("#ff0000")}), &image_size, QSize{1025, 1});

  EXPECT_TRUE(image.isNull());
  EXPECT_TRUE(image_size.isEmpty());
  EXPECT_EQ(provider.cacheSize(), 0);
}

TEST(IconThemeResolver, CachedSvgRetainsOnlyPayloadCapacity) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const auto path = dir.filePath(QStringLiteral("small.svg"));
  const QByteArray payload{kSemanticSvg};
  writeFile(path, payload);

  const auto first = Holonight::assetAt(path);
  const auto cached = Holonight::assetAt(path);
  ASSERT_TRUE(first.isValid());
  EXPECT_EQ(first.bytes, payload);
  EXPECT_EQ(cached.bytes, payload);
  EXPECT_EQ(cached.revision, first.revision);
  EXPECT_EQ(cached.bytes.capacity(), cached.bytes.size());
}

TEST(HnIconImageProvider, RejectsOversizedSvgSource) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("icon.svg"));
  writeFile(path, QByteArray((1024 * 1024) + 1, ' '));

  Holonight::HnIconImageProvider provider;
  const QImage image = provider.requestImage(providerId(path, 24, QColor{QStringLiteral("#ff0000")}), nullptr, {});

  EXPECT_TRUE(image.isNull());
  EXPECT_EQ(provider.cacheSize(), 0);
}

TEST(HnIconImageProvider, EvictsImagesWhenCacheCostLimitIsReached) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("icon.svg"));
  writeFile(path, QByteArray{kSemanticSvg});

  Holonight::HnIconImageProvider provider;
  for (int channel = 1; channel <= 6; ++channel) {
    const QColor color{channel, 0, 0};
    const QImage image = provider.requestImage(providerId(path, 1024, color), nullptr, {});
    ASSERT_FALSE(image.isNull());
  }

  EXPECT_LE(provider.cacheSize(), 4);
}

TEST(HnIconImageProvider, InheritedThemeAndSourceChangesInvalidateImages) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const auto old_paths = QIcon::themeSearchPaths();
  const auto old_theme = QIcon::themeName();
  // This local aggregate restores Qt global state and is never copied.
  // NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
  struct Restore {
    QStringList paths;
    QString theme;
    ~Restore() {
      QIcon::setThemeSearchPaths(paths);
      QIcon::setThemeName(theme);
    }
  } restore{.paths = old_paths, .theme = old_theme};
  for (const auto* theme : {"child", "parent", "other"}) {
    ASSERT_TRUE(QDir(dir.path()).mkpath(QString(theme) + "/16x16/actions"));
    writeFile(dir.filePath(QString(theme) + "/index.theme"),
              "[Icon Theme]\nName=Fixture\nInherits=" +
                  QByteArray(theme == std::string("child") ? "missing,parent" : "child") +
                  "\nDirectories=16x16/actions\n[16x16/actions]\nSize=16\nType=Fixed\nContext=Actions\n");
  }
  const auto path = dir.filePath("parent/16x16/actions/uqc-inherited.svg");
  writeFile(path, QByteArray{kSemanticSvg});
  QIcon::setThemeSearchPaths({dir.path()});
  QIcon::setThemeName("child");
  ASSERT_TRUE(QIcon::hasThemeIcon("uqc-inherited"));
  Holonight::HnIconImageProvider provider;
  const auto request_id = providerId("uqc-inherited", 50, QColor("#ff0000"));
  const auto first = provider.requestImage(request_id, nullptr, {});
  EXPECT_FALSE(first.isNull());
  writeFile(path, QByteArray(kSemanticSvg).replace("width=\"10\"", "width=\"1\""));
  const auto changed = provider.requestImage(request_id, nullptr, {});
  EXPECT_NE(first, changed);
  writeFile(dir.filePath("other/16x16/actions/uqc-inherited.svg"), QByteArray{kHardcodedMonochromeSvg});
  QIcon::setThemeName("other");
  EXPECT_NE(changed, provider.requestImage(request_id, nullptr, {}));
  EXPECT_TRUE(provider.requestImage(providerId("uqc-missing", 24, Qt::white), nullptr, {}).isNull());
  writeFile(dir.filePath("other/16x16/actions/uqc-missing.svg"), QByteArray{kSemanticSvg});
  EXPECT_FALSE(provider.requestImage(providerId("uqc-missing", 24, Qt::white), nullptr, {}).isNull());
}

TEST(IconThemeResolver, SearchesIndexlessOverlayAndUsesOnlyFirstThemeMetadata) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  ASSERT_TRUE(QDir(dir.path()).mkpath("user/fixture/24"));
  ASSERT_TRUE(QDir(dir.path()).mkpath("system/fixture/24"));
  ASSERT_TRUE(QDir(dir.path()).mkpath("system/fixture/48"));
  ASSERT_TRUE(QDir(dir.path()).mkpath("system/parent/24"));
  const QString overlay = dir.filePath("user/fixture/24/app.png");
  writeFile(overlay, rasterFixture());
  writeFile(dir.filePath("system/fixture/24/app.svg"), kSemanticSvg);
  writeFile(dir.filePath("system/fixture/48/app.svg"), kSemanticSvg);
  writeFile(dir.filePath("system/parent/24/parent-only.svg"), kSemanticSvg);
  writeFile(dir.filePath("system/parent/index.theme"), "[Icon Theme]\nDirectories=24\n[24]\nSize=24\nType=Fixed\n");
  writeFile(dir.filePath("system/fixture/index.theme"),
            "[Icon Theme]\nDirectories=24,48\nInherits=parent\n[24]\nSize=24\nType=Fixed\n"
            "[48]\nSize=48\nType=Fixed\n");
  const Holonight::IconThemeContext context{
      .themes = {"fixture"},
      .roots = {dir.filePath("user"), dir.filePath("system")},
      .fallback_paths = {},
  };
  const auto path = [&](const QString& name, qreal dpr) { return context.resolve(name, QSize{24, 24}, dpr).path; };
  EXPECT_EQ(path("app", 1), overlay);
  EXPECT_EQ(path("app", 2), dir.filePath("system/fixture/48/app.svg"));
  EXPECT_EQ(path("parent-only", 1), dir.filePath("system/parent/24/parent-only.svg"));

  writeFile(dir.filePath("user/fixture/index.theme"), "[Icon Theme]\nDirectories=24\n[24]\nSize=24\nType=Fixed\n");
  EXPECT_EQ(path("app", 2), overlay);
  EXPECT_TRUE(path("parent-only", 1).isEmpty());
}

TEST(IconThemeResolver, RanksExactScaleThenPhysicalDistanceWithinCurrentTheme) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  for (const auto& subdir : {"fixture/24", "fixture/40", "fixture/48", "fixture/24@2", "parent/24@2"}) {
    ASSERT_TRUE(QDir(dir.path()).mkpath(subdir));
  }
  writeFile(dir.filePath("fixture/index.theme"),
            "[Icon Theme]\nDirectories=24,40,48\nScaledDirectories=24@2\nInherits=parent\n"
            "[24]\nSize=24\nType=Fixed\n[40]\nSize=40\nType=Fixed\n[48]\nSize=48\nType=Fixed\n"
            "[24@2]\nSize=24\nType=Fixed\nScale=2\n");
  writeFile(dir.filePath("parent/index.theme"),
            "[Icon Theme]\nScaledDirectories=24@2\n[24@2]\nSize=24\nType=Fixed\nScale=2\n");
  for (const auto& file : {
           "fixture/24/app.png",
           "fixture/40/app.png",
           "fixture/48/app.png",
           "fixture/48/exact.png",
           "fixture/24@2/exact.png",
           "parent/24@2/app.png",
       }) {
    writeFile(dir.filePath(file), rasterFixture());
  }
  const Holonight::IconThemeContext context{.themes = {"fixture"}, .roots = {dir.path()}, .fallback_paths = {}};
  const auto path = [&](const QString& name, qreal dpr) { return context.resolve(name, QSize{24, 24}, dpr).path; };
  EXPECT_EQ(path("app", 1), dir.filePath("fixture/24/app.png"));
  EXPECT_EQ(path("app", 1.5), dir.filePath("fixture/40/app.png"));
  EXPECT_EQ(path("app", 2), dir.filePath("fixture/48/app.png"));
  EXPECT_EQ(path("exact", 2), dir.filePath("fixture/24@2/exact.png"));
}

TEST(IconThemeResolver, RanksLegacyScaledDirectoryWithAndWithoutGtkCache) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  ASSERT_TRUE(QDir(dir.path()).mkpath("fixture/devices/16"));
  ASSERT_TRUE(QDir(dir.path()).mkpath("fixture/devices/32"));
  writeFile(dir.filePath("fixture/index.theme"),
            "[Icon Theme]\nDirectories=devices/16,devices/32\nScaledDirectories=devices/16/.\n"
            "[devices/16]\nSize=16\nType=Fixed\n[devices/32]\nSize=32\nType=Fixed\n"
            "[devices/16/.]\nSize=16\nType=Fixed\nScale=2\n");
  const auto small = dir.filePath("fixture/devices/16/input-keyboard.svg");
  const auto large = dir.filePath("fixture/devices/32/input-keyboard.svg");
  writeFile(small, kHardcodedMonochromeSvg);
  writeFile(large, kSemanticSvg);
  const Holonight::IconThemeContext context{.themes = {"fixture"}, .roots = {dir.path()}, .fallback_paths = {}};
  const auto path = [&](int size, qreal scale) {
    const auto asset = context.resolve("input-keyboard", QSize{size, size}, scale);
    return QFileInfo(asset.path).canonicalFilePath();
  };
  EXPECT_EQ(path(16, 2), small);
  EXPECT_EQ(path(32, 1), large);

  // gtk-update-icon-cache -t indexes the real directories, including devices/16.
  writeFile(dir.filePath("fixture/icon-theme.cache"),
            QByteArray::fromHex("000100000000000c0000006c0000000bffffffff0000003cffffffffffffffff"
                                "ffffffffffffffffffffffffffffffffffffffffffffffffffffffff0000004800000058"
                                "696e7075742d6b6579626f617264000000000002000100020000000000000002"
                                "00000000000000020000007800000084646576696365732f31360000646576696365732f33320000"));
  EXPECT_EQ(path(16, 2), small);
  EXPECT_EQ(path(32, 1), large);
}

namespace {

QByteArray collidingGtkCache() {
  // Five buckets: Aa and BB share bucket 2, and signed UTF-8 hashes é to
  // bucket 3. The records reference directories "24", "48", and "24".
  return QByteArray::fromHex(
      "000100000000000c0000002400000005ffffffffffffffff0000003c00000048ffffffff00000002"
      "0000007a0000007dffffffff0000008000000054000000300000008300000060ffffffff00000086"
      "0000006c000000010000000000000000000000010001000000000000000000010000000000000000"
      "0000323400343800416100424200c3a900");
}

}  // namespace

TEST(GtkIconCache, ResolvesCollisionsAndSignedUtf8Names) {
  const auto cache = Holonight::GtkIconCache::open(collidingGtkCache());
  ASSERT_TRUE(cache);
  EXPECT_EQ(cache->directoriesFor(QStringLiteral("Aa")), QSet<QString>{QStringLiteral("24")});
  EXPECT_EQ(cache->directoriesFor(QStringLiteral("BB")), QSet<QString>{QStringLiteral("48")});
  EXPECT_EQ(cache->directoriesFor(QStringLiteral("é")), QSet<QString>{QStringLiteral("24")});
  EXPECT_EQ(cache->directoriesFor(QStringLiteral("missing")), QSet<QString>{});
}

TEST(GtkIconCache, RejectsCyclesAndOutOfBoundsLinksInQueriedBucket) {
  for (const auto* link : {"0000003c", "fffffffe"}) {
    auto bytes = collidingGtkCache();
    bytes.replace(60, 4, QByteArray::fromHex(link));
    const auto cache = Holonight::GtkIconCache::open(std::move(bytes));
    ASSERT_TRUE(cache);
    EXPECT_FALSE(cache->directoriesFor(QStringLiteral("BB")));
    EXPECT_EQ(cache->directoriesFor(QStringLiteral("é")), QSet<QString>{QStringLiteral("24")});
  }
}

TEST(IconThemeResolver, ResolvesLiteralDottedNamesWithEveryInstalledIndexState) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  ASSERT_TRUE(QDir(dir.path()).mkpath("fixture/24"));
  const QString theme = dir.filePath("fixture/index.theme");
  const QString cache_path = dir.filePath("fixture/icon-theme.cache");
  const QString app = dir.filePath("fixture/24/org.example.App.svg");
  const QString literal = dir.filePath("fixture/24/org.example.App.symbolic.png");
  writeFile(theme, "[Icon Theme]\nDirectories=24\n[24]\nSize=24\nType=Fixed\n");
  writeFile(app, kSemanticSvg);
  writeFile(literal, rasterFixture());

  // A GTK v1 name table with one directory and a single bucket. The .symbolic
  // variant shares the base name instead of getting a literal filename key.
  const QByteArray installed = QByteArray::fromHex(
                                   "000100000000000c00000014000000010000001c0000000100000034"
                                   "ffffffff0000003700000028000000010000000c00000000323400") +
                               QByteArray("org.example.App\0", 16);
  const Holonight::IconThemeContext context{.themes = {"fixture"}, .roots = {dir.path()}, .fallback_paths = {}};
  const auto verify = [&] {
    const auto lookup = [&](const QString& name, QSize size) { return context.resolve(name, size, 1).path; };
    EXPECT_EQ(lookup("org.example.App", QSize{24, 24}), app);
    EXPECT_EQ(lookup("org.example.App.symbolic", QSize{24, 24}), literal);
    EXPECT_EQ(lookup("org.example.App.symbolic", QSize{32, 32}), literal);
  };
  const auto setCacheTime = [&](const QDateTime& time) {
    QFile cache{cache_path};
    ASSERT_TRUE(cache.open(QIODevice::ReadOnly));
    ASSERT_TRUE(cache.setFileTime(time, QFileDevice::FileModificationTime));
  };
  const QDateTime theme_time = QFileInfo(theme).lastModified();
  writeFile(cache_path, installed);
  setCacheTime(theme_time.addDays(1));
  verify();
  setCacheTime(theme_time.addDays(-1));
  verify();
  {
    QSaveFile replacement{cache_path};
    ASSERT_TRUE(replacement.open(QIODevice::WriteOnly));
    const QByteArray other_name = QByteArray(installed).replace("org.example.App", "org.example.New");
    ASSERT_EQ(replacement.write(other_name), other_name.size());
    ASSERT_TRUE(replacement.commit());
  }
  setCacheTime(theme_time.addDays(1));
  verify();
  auto cyclic = installed;
  cyclic.replace(28, 4, QByteArray::fromHex("0000001c"));
  writeFile(cache_path, cyclic);
  setCacheTime(theme_time.addDays(1));
  verify();
  writeFile(cache_path, "invalid GTK cache");
  setCacheTime(theme_time.addDays(1));
  verify();
  writeFile(cache_path, installed);
  setCacheTime(theme_time.addDays(1));
  verify();
  ASSERT_TRUE(QFile::remove(cache_path));
  verify();
}

TEST(IconThemeResolver, NewHigherPriorityDirectoriesSupersedeMissesAndInheritedHits) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  for (const auto& subdir : {"user", "system/child", "system/parent/24", "system/other/24"}) {
    ASSERT_TRUE(QDir(dir.path()).mkpath(subdir));
  }
  const QByteArray metadata = "[Icon Theme]\nDirectories=24\n[24]\nSize=24\nType=Fixed\n";
  writeFile(dir.filePath("system/child/index.theme"),
            "[Icon Theme]\nInherits=parent\nDirectories=24\n[24]\nSize=24\nType=Fixed\n");
  writeFile(dir.filePath("system/parent/index.theme"), metadata);
  writeFile(dir.filePath("system/other/index.theme"), metadata);
  const QString inherited = dir.filePath("system/parent/24/inherited.svg");
  const QString other = dir.filePath("system/other/24/other.svg");
  writeFile(inherited, kSemanticSvg);
  writeFile(other, kSemanticSvg);
  const QStringList roots{dir.filePath("user"), dir.filePath("system")};
  const auto path = [&](const QString& theme, const QString& name) {
    const Holonight::IconThemeContext context{
        .themes = {theme},
        .roots = roots,
        .fallback_paths = {dir.filePath("standalone")},
    };
    return context.resolve(name, QSize{24, 24}, 1).path;
  };
  EXPECT_TRUE(path("child", "missing").isEmpty());
  EXPECT_EQ(path("child", "inherited"), inherited);
  EXPECT_EQ(path("other", "other"), other);
  EXPECT_TRUE(path("child", "standalone").isEmpty());

  ASSERT_TRUE(QDir(dir.path()).mkpath("user/child/24"));
  ASSERT_TRUE(QDir(dir.path()).mkpath("standalone"));
  const QString new_icon = dir.filePath("user/child/24/missing.svg");
  const QString override_icon = dir.filePath("user/child/24/inherited.svg");
  const QString standalone = dir.filePath("standalone/standalone.svg");
  writeFile(new_icon, kSemanticSvg);
  writeFile(override_icon, kSemanticSvg);
  writeFile(standalone, kSemanticSvg);
  EXPECT_EQ(path("child", "missing"), new_icon);
  EXPECT_EQ(path("child", "inherited"), override_icon);
  EXPECT_EQ(path("child", "standalone"), standalone);
  EXPECT_EQ(path("other", "other"), other);
}

TEST(IconThemeResolver, RecoversCachedMissAndReplacedArtworkWithInvalidOrStaleIndex) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const auto old_paths = QIcon::themeSearchPaths();
  const auto old_theme = QIcon::themeName();
  const auto restore = qScopeGuard([&] {
    QIcon::setThemeSearchPaths(old_paths);
    QIcon::setThemeName(old_theme);
  });
  QIcon::setThemeSearchPaths({dir.path()});
  QIcon::setThemeName(QStringLiteral("fixture"));
  ASSERT_TRUE(QDir(dir.path()).mkpath(QStringLiteral("fixture/24x24")));
  writeFile(dir.filePath(QStringLiteral("fixture/index.theme")),
            "[Icon Theme]\nName=Fixture\nDirectories=24x24\n[24x24]\nSize=24\nType=Fixed\n");
  const auto cache_path = dir.filePath(QStringLiteral("fixture/icon-theme.cache"));
  writeFile(cache_path, QByteArray::fromHex("00010000ffffffff0000000c00000000"));

  Holonight::HnIconImageProvider provider;
  const auto request = providerId(QStringLiteral("fixture-new-symbolic"), 24, Qt::red);
  EXPECT_TRUE(provider.requestImage(request, nullptr, {}).isNull());
  EXPECT_TRUE(provider.requestImage(request, nullptr, {}).isNull());

  QFile cache{cache_path};
  ASSERT_TRUE(cache.open(QIODevice::ReadWrite));
  // A structurally valid empty GTK cache, left behind by an older installation.
  ASSERT_EQ(cache.write(QByteArray::fromHex("000100000000000c0000001400000001ffffffff00000000")), 24);
  ASSERT_TRUE(cache.flush());
  ASSERT_TRUE(cache.setFileTime(QDateTime::fromSecsSinceEpoch(1), QFileDevice::FileModificationTime));
  cache.close();
  const auto path = dir.filePath(QStringLiteral("fixture/24x24/fixture-new-symbolic.svg"));
  writeFile(path, kSemanticSvg);
  const auto first = provider.requestImage(request, nullptr, {});
  ASSERT_FALSE(first.isNull());

  QSaveFile replacement{path};
  ASSERT_TRUE(replacement.open(QIODevice::WriteOnly));
  const QByteArray bytes{kHardcodedMonochromeSvg};
  ASSERT_EQ(replacement.write(bytes), bytes.size());
  ASSERT_TRUE(replacement.commit());
  const auto updated = provider.requestImage(request, nullptr, {});
  ASSERT_FALSE(updated.isNull());
  EXPECT_NE(first, updated);
}

TEST(IconThemeResolver, ExternalTargetsSupersedeCachedInheritedHitsAndMisses) {
  for (const bool installed : {false, true}) {
    SCOPED_TRACE(installed);
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    for (const auto* subdir : {"icons/child/24", "icons/parent/24", "external"}) {
      ASSERT_TRUE(QDir(dir.path()).mkpath(subdir));
    }
    writeFile(dir.filePath("icons/child/index.theme"),
              "[Icon Theme]\nInherits=parent\nDirectories=24\n[24]\nSize=24\nType=Fixed\n");
    writeFile(dir.filePath("icons/parent/index.theme"), "[Icon Theme]\nDirectories=24\n[24]\nSize=24\nType=Fixed\n");

    const QString inherited = dir.filePath("icons/parent/24/inherited.svg");
    writeFile(inherited, kSemanticSvg);
    const QString target = dir.filePath("external/new/target.svg");
    const QString link = dir.filePath("external/hop.svg");
    ASSERT_TRUE(QFile::link(target, link));
    const QString override_icon = dir.filePath("icons/child/24/inherited.svg");
    const QString missing = dir.filePath("icons/child/24/missing.svg");
    const QString symbolic = dir.filePath("icons/child/24/literal.symbolic.svg");
    for (const auto& alias : {override_icon, missing, symbolic}) {
      ASSERT_TRUE(QFile::link(link, alias));
    }
    if (installed) {
      // A fresh, valid GTK v1 index with an empty name table omits every dangling alias.
      const QString path = dir.filePath("icons/child/icon-theme.cache");
      writeFile(path, QByteArray::fromHex("000100000000000c0000001400000001ffffffff00000000"));
      QFile cache{path};
      ASSERT_TRUE(cache.open(QIODevice::ReadOnly));
      ASSERT_TRUE(cache.setFileTime(QDateTime::currentDateTime().addDays(1), QFileDevice::FileModificationTime));
    }
    const Holonight::IconThemeContext context{
        .themes = {"child"},
        .roots = {dir.filePath("icons")},
        .fallback_paths = {},
    };
    const auto verify = [&](bool available) {
      for (int repeat = 0; repeat < 2; ++repeat) {
        EXPECT_EQ(context.resolve("inherited", QSize{24, 24}, 1.5).path, available ? override_icon : inherited);
        EXPECT_EQ(context.resolve("missing", QSize{24, 24}, 1.5).path, available ? missing : QString{});
        EXPECT_EQ(context.resolve("literal.symbolic", QSize{24, 24}, 1.5).path, available ? symbolic : QString{});
      }
    };

    verify(false);
    ASSERT_TRUE(QDir(dir.path()).mkpath("external/new"));
    verify(false);
    writeFile(target, kSemanticSvg);
    verify(true);
    ASSERT_TRUE(QFile::remove(target));
    verify(false);
    writeFile(target, kSemanticSvg);
    verify(true);
  }
}

TEST(IconThemeResolver, RetargetedIntermediateDirectorySupersedesInheritedHitAndMiss) {
  for (const bool installed : {false, true}) {
    SCOPED_TRACE(installed);
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    for (const auto* subdir : {"icons/child", "icons/parent/24", "external/old/24", "external/new/24"}) {
      ASSERT_TRUE(QDir(dir.path()).mkpath(subdir));
    }
    writeFile(dir.filePath("icons/child/index.theme"),
              "[Icon Theme]\nInherits=parent\nDirectories=24\n[24]\nSize=24\nType=Fixed\n");
    writeFile(dir.filePath("icons/parent/index.theme"), "[Icon Theme]\nDirectories=24\n[24]\nSize=24\nType=Fixed\n");
    const QString inherited = dir.filePath("icons/parent/24/inherited.svg");
    writeFile(inherited, kSemanticSvg);
    writeFile(dir.filePath("external/new/24/inherited.svg"), kSemanticSvg);
    writeFile(dir.filePath("external/new/24/missing.svg"), kSemanticSvg);

    const QString hop = dir.filePath("external/hop");
    const QString replacement = dir.filePath("external/replacement");
    ASSERT_EQ(symlink("old", QFile::encodeName(hop).constData()), 0);
    ASSERT_EQ(symlink("new", QFile::encodeName(replacement).constData()), 0);
    ASSERT_TRUE(QFile::link(dir.filePath("external/hop/24"), dir.filePath("icons/child/24")));
    if (installed) {
      const QString path = dir.filePath("icons/child/icon-theme.cache");
      writeFile(path, QByteArray::fromHex("000100000000000c0000001400000001ffffffff00000000"));
      QFile cache{path};
      ASSERT_TRUE(cache.open(QIODevice::ReadOnly));
      ASSERT_TRUE(cache.setFileTime(QDateTime::currentDateTime().addDays(1), QFileDevice::FileModificationTime));
    }

    const Holonight::IconThemeContext context{
        .themes = {"child"},
        .roots = {dir.filePath("icons")},
        .fallback_paths = {},
    };
    const auto lookup = [&](const QString& name) { return context.resolve(name, QSize{24, 24}, 1).path; };
    for (int repeat = 0; repeat < 2; ++repeat) {
      EXPECT_EQ(lookup("inherited"), inherited);
      EXPECT_TRUE(lookup("missing").isEmpty());
    }
    ASSERT_EQ(rename(QFile::encodeName(replacement).constData(), QFile::encodeName(hop).constData()), 0);
    EXPECT_EQ(lookup("inherited"), dir.filePath("icons/child/24/inherited.svg"));
    EXPECT_EQ(lookup("missing"), dir.filePath("icons/child/24/missing.svg"));
  }
}

TEST(IconThemeResolver, RetargetedThemeReloadsMetadataWithMatchingSizeAndTimestamp) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  for (const auto* subdir : {"icons", "external/old/24", "external/new/48"}) {
    ASSERT_TRUE(QDir(dir.path()).mkpath(subdir));
  }
  const auto stamp = QDateTime::fromSecsSinceEpoch(1);
  const auto write_index = [&](const QString& theme_path, const QByteArray& size) {
    const QString path = dir.filePath(theme_path + "/index.theme");
    writeFile(path, "[Icon Theme]\nDirectories=" + size + "\n[" + size + "]\nSize=" + size + "\nType=Fixed\n");
    QFile index{path};
    ASSERT_TRUE(index.open(QIODevice::ReadOnly));
    ASSERT_TRUE(index.setFileTime(stamp, QFileDevice::FileModificationTime));
  };
  write_index("external/old", "24");
  write_index("external/new", "48");
  writeFile(dir.filePath("external/old/24/icon.svg"), kSemanticSvg);
  writeFile(dir.filePath("external/new/48/icon.svg"), kSemanticSvg);

  const QString hop = dir.filePath("external/hop");
  const QString replacement = dir.filePath("external/replacement");
  ASSERT_EQ(symlink("old", QFile::encodeName(hop).constData()), 0);
  ASSERT_EQ(symlink("new", QFile::encodeName(replacement).constData()), 0);
  ASSERT_TRUE(QFile::link(hop, dir.filePath("icons/fixture")));

  const Holonight::IconThemeContext context{
      .themes = {"fixture"},
      .roots = {dir.filePath("icons")},
      .fallback_paths = {},
  };
  const auto lookup = [&] { return context.resolve("icon", QSize{24, 24}, 1).path; };
  EXPECT_EQ(lookup(), dir.filePath("icons/fixture/24/icon.svg"));
  ASSERT_EQ(rename(QFile::encodeName(replacement).constData(), QFile::encodeName(hop).constData()), 0);
  EXPECT_EQ(lookup(), dir.filePath("icons/fixture/48/icon.svg"));
}

TEST(IconThemeResolver, StandaloneRelativeAliasCanSupersedeLowerPriorityExtension) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  ASSERT_TRUE(QDir(dir.path()).mkpath("standalone"));
  const QString alias = dir.filePath("standalone/relative.png");
  ASSERT_EQ(symlink("../target.png", QFile::encodeName(alias).constData()), 0);
  const QString fallback = dir.filePath("standalone/relative.svg");
  writeFile(fallback, kSemanticSvg);
  const Holonight::IconThemeContext context{
      .themes = {},
      .roots = {},
      .fallback_paths = {dir.filePath("standalone")},
  };
  const auto lookup = [&] { return context.resolve("relative", QSize{24, 24}, 2).path; };
  EXPECT_EQ(lookup(), fallback);
  EXPECT_EQ(lookup(), fallback);
  writeFile(dir.filePath("target.png"), rasterFixture());
  EXPECT_EQ(lookup(), alias);
  ASSERT_TRUE(QFile::remove(dir.filePath("target.png")));
  EXPECT_EQ(lookup(), fallback);
}

TEST(IconThemeResolver, CyclicAliasFallsBackAndRecoversWhenChainIsRepaired) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  ASSERT_TRUE(QDir(dir.path()).mkpath("standalone"));
  const QString alias = dir.filePath("standalone/cycle.png");
  const QString hop = dir.filePath("hop.png");
  const QString fallback = dir.filePath("standalone/cycle.svg");
  ASSERT_TRUE(QFile::link(hop, alias));
  ASSERT_TRUE(QFile::link(alias, hop));
  writeFile(fallback, kSemanticSvg);
  const Holonight::IconThemeContext context{
      .themes = {},
      .roots = {},
      .fallback_paths = {dir.filePath("standalone")},
  };
  const auto lookup = [&] { return context.resolve("cycle", QSize{24, 24}, 1).path; };
  EXPECT_EQ(lookup(), fallback);
  EXPECT_EQ(lookup(), fallback);
  ASSERT_TRUE(QFile::remove(hop));
  writeFile(hop, rasterFixture());
  EXPECT_EQ(lookup(), alias);
}

TEST(HnIconImageProvider, SeparatesSymbolicMaskFromOrdinaryArtworkWithIdenticalBytes) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const auto old_paths = QIcon::themeSearchPaths();
  const auto old_theme = QIcon::themeName();
  // This local aggregate restores Qt global state and is never copied.
  // NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
  struct Restore {
    QStringList paths;
    QString theme;
    ~Restore() {
      QIcon::setThemeSearchPaths(paths);
      QIcon::setThemeName(theme);
    }
  } restore{.paths = old_paths, .theme = old_theme};
  ASSERT_TRUE(QDir{dir.path()}.mkpath(QStringLiteral("fixture/24x24/actions")));
  writeFile(dir.filePath(QStringLiteral("fixture/index.theme")),
            "[Icon Theme]\nName=Fixture\nDirectories=24x24/actions\n[24x24/actions]\nSize=24\nType=Fixed\n");
  for (const auto* name : {"hn-cache-regular", "hn-cache-regular-symbolic"}) {
    writeFile(
        dir.filePath(QStringLiteral("fixture/24x24/actions/") + QString::fromLatin1(name) + QStringLiteral(".svg")),
        kHardcodedMonochromeSvg);
  }
  QIcon::setThemeSearchPaths({dir.path()});
  QIcon::setThemeName(QStringLiteral("fixture"));
  Holonight::HnIconImageProvider provider;
  const QImage regular =
      provider.requestImage(providerId(QStringLiteral("hn-cache-regular"), 30, Qt::red), nullptr, {});
  const QImage symbolic =
      provider.requestImage(providerId(QStringLiteral("hn-cache-regular-symbolic"), 30, Qt::red), nullptr, {});
  ASSERT_FALSE(regular.isNull());
  ASSERT_FALSE(symbolic.isNull());
  EXPECT_EQ(regular.pixelColor(5, 5), QColor{QStringLiteral("#c0caf5")});
  EXPECT_EQ(symbolic.pixelColor(5, 5), Qt::red);
  EXPECT_EQ(provider.cacheSize(), 2);
}

TEST(HnIconEngine, RepeatedSvgTracksArtworkAndDeviceRatio) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const auto path = dir.filePath("item.svg");
  Holonight::HnIconEngine engine{path};
  for (const auto& color : {QColor{Qt::blue}, QColor{Qt::red}}) {
    writeFile(path, QByteArray{"<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'>"
                               "<rect width='16' height='16' fill='"} +
                        color.name().toUtf8() + "'/></svg>");
    for (int scale : {1, 2, 1}) {
      const auto image = engine.scaledPixmap(QSize{16, 16} / scale, QIcon::Normal, QIcon::Off, scale).toImage();
      EXPECT_EQ(image.size(), QSize(16, 16));
      EXPECT_EQ(image.devicePixelRatio(), scale);
      EXPECT_EQ(image.pixelColor(8, 8), color);
    }
  }
}

TEST(HnIconEngine, SelectsSizeModeAndPaletteFromInheritedTheme) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const auto old_paths = QIcon::themeSearchPaths();
  const auto old_theme = QIcon::themeName();
  const auto old_palette = QGuiApplication::palette();
  // This local aggregate restores Qt global state and is never copied.
  // NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
  struct Restore {
    QStringList paths;
    QString theme;
    QPalette palette;
    ~Restore() {
      QIcon::setThemeSearchPaths(paths);
      QIcon::setThemeName(theme);
      QGuiApplication::setPalette(palette);
    }
  } restore{.paths = old_paths, .theme = old_theme, .palette = old_palette};
  ASSERT_TRUE(QDir{dir.path()}.mkpath(QStringLiteral("child")));
  writeFile(dir.filePath(QStringLiteral("child/index.theme")),
            "[Icon Theme]\nName=Child\nInherits=parent\nDirectories=\n");
  for (const int extent : {16, 24, 32}) {
    const QString directory = QStringLiteral("parent/%1x%1/places").arg(extent);
    ASSERT_TRUE(QDir{dir.path()}.mkpath(directory));
    const QByteArray color = extent == 32 ? "#0000ff" : "#ffffff";
    writeFile(
        dir.filePath(directory + QStringLiteral("/hn-fixture-home.svg")),
        QByteArray{
            "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24'><rect width='24' height='24' fill='"} +
            color + "'/></svg>");
    writeFile(dir.filePath(directory + QStringLiteral("/hn-fixture-home-symbolic.svg")),
              "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24'><rect width='24' height='24' "
              "fill='#000'/></svg>");
  }
  writeFile(dir.filePath(QStringLiteral("parent/index.theme")),
            "[Icon Theme]\nName=Parent\nDirectories=16x16/places,24x24/places,32x32/places\n"
            "[16x16/places]\nSize=16\nType=Fixed\n"
            "[24x24/places]\nSize=24\nType=Fixed\n"
            "[32x32/places]\nSize=32\nType=Fixed\n");
  QImage bitmap{24, 24, QImage::Format_ARGB32};
  bitmap.fill(Qt::magenta);
  ASSERT_TRUE(bitmap.save(dir.filePath(QStringLiteral("parent/24x24/places/hn-fixture-bitmap.png"))));
  QIcon::setThemeSearchPaths({dir.path()});
  QIcon::setThemeName(QStringLiteral("child"));
  QPalette palette = old_palette;
  palette.setColor(QPalette::Active, QPalette::Text, QColor{QStringLiteral("#ff0000")});
  palette.setColor(QPalette::Active, QPalette::HighlightedText, QColor{QStringLiteral("#00ff00")});
  palette.setColor(QPalette::Disabled, QPalette::Text, QColor{QStringLiteral("#777777")});
  QGuiApplication::setPalette(palette);

  Holonight::HnIconEngine regular{QStringLiteral("hn-fixture-home")};
  EXPECT_EQ(regular.pixmap(QSize{16, 16}, QIcon::Normal, QIcon::Off).toImage().pixelColor(8, 8), Qt::white);
  EXPECT_EQ(regular.pixmap(QSize{24, 24}, QIcon::Normal, QIcon::Off).toImage().pixelColor(12, 12), Qt::white);
  EXPECT_EQ(regular.pixmap(QSize{32, 32}, QIcon::Normal, QIcon::Off).toImage().pixelColor(16, 16), Qt::blue);
  Holonight::HnIconEngine bitmap_engine{QStringLiteral("hn-fixture-bitmap")};
  EXPECT_EQ(bitmap_engine.pixmap(QSize{24, 24}, QIcon::Normal, QIcon::Off).toImage().pixelColor(12, 12), Qt::magenta);
  Holonight::HnIconEngine symbolic{QStringLiteral("hn-fixture-home-symbolic")};
  EXPECT_EQ(symbolic.pixmap(QSize{16, 16}, QIcon::Normal, QIcon::Off).toImage().pixelColor(8, 8), Qt::red);
  EXPECT_EQ(symbolic.pixmap(QSize{32, 32}, QIcon::Selected, QIcon::Off).toImage().pixelColor(16, 16), Qt::green);
  EXPECT_EQ(symbolic.pixmap(QSize{24, 24}, QIcon::Disabled, QIcon::Off).toImage().pixelColor(12, 12),
            QColor{QStringLiteral("#777777")});
  // The 32-pixel directory is closest to both 36 and 48 physical pixels.
  const QImage scaled = regular.scaledPixmap(QSize{24, 24}, QIcon::Normal, QIcon::Off, 1.5).toImage();
  EXPECT_EQ(scaled.size(), QSize(36, 36));
  EXPECT_EQ(scaled.pixelColor(18, 18), Qt::blue);
  EXPECT_EQ(regular.scaledPixmap(QSize{24, 24}, QIcon::Normal, QIcon::Off, 2.0).toImage().pixelColor(24, 24), Qt::blue);
  palette.setColor(QPalette::Active, QPalette::Text, QColor{QStringLiteral("#00ffff")});
  QGuiApplication::setPalette(palette);
  EXPECT_EQ(symbolic.pixmap(QSize{16, 16}, QIcon::Normal, QIcon::Off).toImage().pixelColor(8, 8), Qt::cyan);
}

TEST(IconRenderer, RestrictsStylesAndRecognizesExactAssignedRoles) {
  const QByteArray svg = R"(<svg xmlns='http://www.w3.org/2000/svg' width='30' height='10'>
    <style>.ColorScheme-Text{color:#111111}</style>
    <style type='text/css'
      id='current-color-scheme'><![CDATA[
      .ColorScheme-Accent{color:#222222;opacity:0.5}
      .ColorScheme-Background{color:#333333}
      .ColorScheme-HighlightedText{color:#444444}
      .ColorScheme-TextExtra{color:#555555}
    ]]></style>
    <rect class='other ColorScheme-Accent' fill='currentColor' width='10' height='10'/>
    <rect class='ColorScheme-Background' fill='currentColor' x='10' width='10' height='10'/>
    <rect class='ColorScheme-HighlightedText' fill='currentColor' x='20' width='10' height='10'/>
  </svg>)";
  auto colors = semanticColors();
  colors.accent = Qt::cyan;
  colors.background = Qt::yellow;
  colors.highlightedText = Qt::magenta;
  const auto bytes = Holonight::IconRenderer::applySemanticColors(svg, colors);
  EXPECT_TRUE(bytes.contains("<style>.ColorScheme-Text{color:#111111}</style>"));
  EXPECT_TRUE(bytes.contains(".ColorScheme-TextExtra{color:#555555}"));
  EXPECT_TRUE(bytes.contains("color:#00ffff;opacity:0.5"));
  EXPECT_TRUE(Holonight::IconRenderer::hasSemanticRoles(svg));
  EXPECT_FALSE(Holonight::IconRenderer::hasSemanticRoles("<path class='ColorScheme-AccentExtra'/>"));
  auto legacy = semanticColors();
  EXPECT_EQ(Holonight::IconRenderer::applySemanticColors(svg, legacy), svg);
  const auto image = Holonight::IconRenderer::renderSvg(svg, {30, 10}, colors, true);
  ASSERT_FALSE(image.isNull());
  EXPECT_EQ(image.pixelColor(15, 5), Qt::yellow);
  EXPECT_EQ(image.pixelColor(25, 5), Qt::magenta);
}

TEST(IconRenderer, SelectedAndDisabledUseSharedRolePolicy) {
  auto base = semanticColors();
  base.accent = QColor(20, 100, 200, 120);
  base.background = Qt::black;
  base.highlightedText = Qt::white;
  auto disabled = base;
  disabled.text = Qt::gray;
  disabled.accent = Holonight::blendIconColor(base.accent, base.background, 0.5);
  const auto selected = Holonight::resolveIconColors(base, disabled, Holonight::IconState::Selected);
  EXPECT_EQ(selected.text, Qt::white);
  EXPECT_EQ(selected.highlight, Qt::white);
  EXPECT_EQ(selected.positive, Qt::white);
  EXPECT_EQ(selected.background, base.highlight);
  EXPECT_EQ(selected.highlightedText, base.highlight);
  EXPECT_EQ(selected.accent.alpha(), base.accent.alpha());
  EXPECT_NE(selected.accent, selected.text);
  EXPECT_EQ(Holonight::resolveIconColors(base, disabled, Holonight::IconState::Disabled).accent, disabled.accent);
  EXPECT_EQ(Holonight::resolveIconColors(base, disabled, Holonight::IconState::Active).text, base.text);
}

TEST(HnIconImageProvider, AccentOnlyAndAlphaUpdatesPreserveLegacyAndOriginal) {
  QTemporaryDir dir;
  const auto path = dir.filePath("accent.svg");
  const QByteArray svg = R"(<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24'>
    <style id='current-color-scheme'>.ColorScheme-Accent{color:#123456}</style>
    <rect class='ColorScheme-Accent' fill='currentColor' width='12' height='24'/>
    <rect x='12' width='12' height='24' fill='#abcdef'/></svg>)";
  writeFile(path, svg);
  Holonight::HnIconImageProvider provider;
  const auto legacy = providerId(path, 24, Qt::red);
  EXPECT_EQ(provider.requestImage(legacy, nullptr, {}).pixelColor(5, 5), QColor("#123456"));
  for (const auto color : {QColor(Qt::cyan), QColor(Qt::yellow), QColor(0, 255, 255, 128), QColor(Qt::cyan)}) {
    const auto request_id =
        legacy + "&accent=" + QString::fromLatin1(QUrl::toPercentEncoding(color.name(QColor::HexArgb))) + "&dpr=2";
    const auto image = provider.requestImage(request_id, nullptr, {48, 48});
    EXPECT_EQ(image.size(), QSize(48, 48));
    EXPECT_NEAR(image.pixelColor(10, 10).alpha(), color.alpha(), 1);
    EXPECT_NEAR(image.pixelColor(10, 10).green(), color.green(), 1);
    EXPECT_EQ(image.pixelColor(35, 10), QColor("#abcdef"));
  }
  EXPECT_EQ(provider.requestImage(legacy + "&semantic=0&accent=%23ffff0000", nullptr, {}).pixelColor(5, 5),
            QColor("#123456"));
}

// Keep the complete state/provenance matrix together for this scenario.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
TEST(HnIconEngine, AllRolesAcrossPaletteStateSizeAndDpr) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
  const auto saved = QGuiApplication::palette();
  // This local aggregate restores Qt global state and is never copied.
  // NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
  struct Restore {
    QPalette palette;
    ~Restore() { QGuiApplication::setPalette(palette); }
  } restore{saved};
  QTemporaryDir dir;
  const QStringList roles{
      "Text", "Highlight", "PositiveText", "NeutralText", "NegativeText", "Accent", "Background", "HighlightedText",
  };
  QByteArray svg = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 80 10'><style id='current-color-scheme'>";
  for (const auto& role : roles) {
    svg += ".ColorScheme-" + role.toUtf8() + "{color:#123456}";
  }
  svg += "</style>";
  for (int i = 0; i < roles.size(); ++i) {
    svg += "<rect class='ColorScheme-" + roles[i].toUtf8() + "' fill='currentColor' x='" + QByteArray::number(i * 10) +
           "' width='10' height='10'/>";
  }
  svg += "</svg>";
  const auto path = dir.filePath("all-roles.svg");
  writeFile(path, svg);
  Holonight::HnIconEngine engine{path};
  Holonight::HnIconImageProvider provider;
  for (bool light : {false, true}) {
    auto tokens = Holonight::tokensForScheme(light ? Holonight::ThemeSchemeKind::HoloNightLight
                                                   : Holonight::ThemeSchemeKind::HoloNightDark);
    const auto statuses = Holonight::ThemeResolver::resolve(Holonight::AppearanceReader{}.appearance());
    auto palette = Holonight::buildPalette(tokens);
    palette.setColor(QPalette::Active, QPalette::Text, QColor("#eeeeee"));
    palette.setColor(QPalette::Active, QPalette::Accent, QColor("#12bb77"));
    palette.setColor(QPalette::Active, QPalette::Highlight, QColor("#2255bb"));
    QGuiApplication::setPalette(palette);
    const Holonight::IconSemanticColors base{
        .text = palette.color(QPalette::Active, QPalette::Text),
        .highlight = palette.color(QPalette::Active, QPalette::Highlight),
        .positive = statuses.success,
        .neutral = statuses.warning,
        .negative = statuses.error,
        .accent = palette.color(QPalette::Active, QPalette::Accent),
        .background = tokens.background,
        .highlightedText = tokens.onPrimary,
    };
    auto disabled = base;
    disabled.text = tokens.textDisabled;
    disabled.highlight = palette.color(QPalette::Disabled, QPalette::Highlight);
    disabled.highlightedText = palette.color(QPalette::Disabled, QPalette::HighlightedText);
    disabled.accent = palette.color(QPalette::Disabled, QPalette::Accent);
    disabled.positive = Holonight::blendIconColor(statuses.success, tokens.background, 0.5);
    disabled.neutral = Holonight::blendIconColor(statuses.warning, tokens.background, 0.5);
    disabled.negative = Holonight::blendIconColor(statuses.error, tokens.background, 0.5);
    for (const auto mode : {QIcon::Normal, QIcon::Selected, QIcon::Disabled}) {
      auto state = Holonight::IconState::Normal;
      if (mode == QIcon::Selected) {
        state = Holonight::IconState::Selected;
      } else if (mode == QIcon::Disabled) {
        state = Holonight::IconState::Disabled;
      }
      const auto colors = Holonight::resolveIconColors(base, disabled, state);
      const std::array expected{
          colors.text,     colors.highlight, colors.positive,   colors.neutral,
          colors.negative, colors.accent,    colors.background, colors.highlightedText,
      };
      for (int extent : {24, 32}) {
        for (int dpr : {1, 2}) {
          SCOPED_TRACE(
              QString("light=%1 mode=%2 size=%3 dpr=%4").arg(light).arg(mode).arg(extent).arg(dpr).toStdString());
          const QSize pixels{extent * dpr * 8, extent * dpr};
          const auto image = engine.scaledPixmap({extent * 8, extent}, mode, QIcon::On, dpr).toImage();
          ASSERT_EQ(image.size(), pixels);
          for (int i = 0; i < 8; ++i) {
            EXPECT_EQ(image.pixelColor(((i * extent) + (extent / 2)) * dpr, extent * dpr / 2),
                      QColor::fromRgba(expected.at(i).rgba()));
          }
          QUrlQuery query;
          const QStringList keys{
              "color", "highlight", "positive", "neutral", "negative", "accent", "background", "highlightedText",
          };
          for (int i = 0; i < 8; ++i) {
            query.addQueryItem(keys[i], expected.at(i).name(QColor::HexArgb));
          }
          query.addQueryItem("dpr", QString::number(dpr));
          query.addQueryItem("size", QString::number(extent));
          const auto request_id =
              QString::fromLatin1(QUrl::toPercentEncoding(path)) + "?" + query.toString(QUrl::FullyEncoded);
          const auto quick = provider.requestImage(request_id, nullptr, pixels);
          for (int pixel_y = 0; pixel_y < pixels.height(); ++pixel_y) {
            for (int pixel_x = 0; pixel_x < pixels.width(); ++pixel_x) {
              EXPECT_EQ(quick.pixel(pixel_x, pixel_y), image.pixel(pixel_x, pixel_y));
            }
          }
        }
      }
    }
  }
#endif
}

// Keep the complete state/provenance matrix together for this scenario.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
TEST(IconRenderer, PaperGlyphPrototypePreservesShadingGeometryAndSeparation) {
  QFile file(QStringLiteral(HOLONIGHT_ICON_FIXTURE_DIR "/application-xml.svg"));
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  const auto svg = file.readAll();
  for (bool light : {false, true}) {
    auto colors = semanticColors(QColor(light ? "#202630" : "#e7edf5"));
    colors.accent = QColor("#d52be8");
    colors.highlight = QColor("#167345");
    colors.background = QColor(light ? "#f0f3f7" : "#10151c");
    colors.highlightedText = Qt::white;
    auto disabled = colors;
    disabled.text = Holonight::blendIconColor(colors.text, colors.background, 0.5);
    disabled.accent = Holonight::blendIconColor(colors.accent, colors.background, 0.5);
    for (const auto state :
         {Holonight::IconState::Normal, Holonight::IconState::Selected, Holonight::IconState::Disabled}) {
      const auto resolved = Holonight::resolveIconColors(colors, disabled, state);
      for (int size : {24, 32}) {
        for (int dpr : {1, 2}) {
          const QSize pixels{size * dpr, size * dpr};
          const auto image = Holonight::IconRenderer::renderSvg(svg, pixels, resolved, true);
          const auto authored = Holonight::IconRenderer::renderSvg(svg, pixels, {});
          ASSERT_FALSE(image.isNull());
          int paper = 0;
          int glyph = 0;
          const auto expected_paper = QColor::fromRgba(resolved.text.rgba());
          const auto expected_glyph = QColor::fromRgba(resolved.accent.rgba());
          for (int pixel_y = 0; pixel_y < pixels.height(); ++pixel_y) {
            for (int pixel_x = 0; pixel_x < pixels.width(); ++pixel_x) {
              const auto pixel = image.pixelColor(pixel_x, pixel_y);
              EXPECT_EQ(pixel.alpha(), authored.pixelColor(pixel_x, pixel_y).alpha());
              if (pixel == expected_paper) {
                ++paper;
              }
              // At 24 px glyph interiors may include antialiasing against paper.
              const auto distance = [&](const QColor& other) {
                return std::abs(pixel.red() - other.red()) + std::abs(pixel.green() - other.green()) +
                       std::abs(pixel.blue() - other.blue());
              };
              if (pixel.alpha() > 240 && distance(expected_glyph) < distance(expected_paper)) {
                ++glyph;
              }
            }
          }
          EXPECT_GT(paper, 0);
          EXPECT_GT(glyph, 0);
        }
      }
    }
  }
  EXPECT_EQ(Holonight::IconRenderer::applySemanticColors(svg, semanticColors()).count("opacity:0.2;fill:#000000"), 2);
  EXPECT_TRUE(Holonight::IconRenderer::applySemanticColors(svg, semanticColors()).contains("opacity:0.2;fill:#ffffff"));
}

TEST(IconRenderer, ParsedStyleIdAndUntaggedDeclarationsRemainIndependent) {
  const QByteArray svg = R"(<svg xmlns='http://www.w3.org/2000/svg'>
    <!-- <style id='current-color-scheme'>.ColorScheme-Text{color:#010101}</style> -->
    <style data-note='>' id='current-color-&#115;cheme'>
      .ColorScheme-Text{fill:#123456; color : #111111 ; stroke-width:2}
      .ColorScheme-AccentExtra{color:#222222}
    </style>
    <style id='other'>.ColorScheme-Text{color:#333333}</style>
    <style>.ColorScheme-Text{color:#444444}</style>
  </svg>)";
  const auto themed = Holonight::IconRenderer::applySemanticColors(svg, semanticColors());
  EXPECT_EQ(themed, QByteArray(svg).replace("color : #111111", "color : #ff0000"));
  EXPECT_FALSE(Holonight::IconRenderer::hasSemanticRoles("<svg><!-- <path class='ColorScheme-Accent'/> --></svg>"));
}

TEST(IconRenderer, RecolorsAllRolesWithoutChangingOtherCssBytes) {
  const QByteArray svg = R"(<svg><style id='current-color-scheme'><![CDATA[
    /* .ColorScheme-Text{color:#123456} */
    .ColorScheme-Text{color: /* keep */ #111111; fill: #abcdef; color:#222222 !important; opacity:0.7}
    .ColorScheme-Highlight { color:#333333 }
    .ColorScheme-PositiveText{color:#444444}
    .ColorScheme-NeutralText{color:#555555}
    .ColorScheme-NegativeText{color:#666666}
    .ColorScheme-Accent{color:#777777}
    .ColorScheme-Background{color:#888888}
    .ColorScheme-HighlightedText{color:#999999}
  ]]></style></svg>)";
  auto colors = semanticColors();
  colors.accent = Qt::cyan;
  colors.background = Qt::black;
  colors.highlightedText = Qt::white;
  const QByteArray expected = R"(<svg><style id='current-color-scheme'><![CDATA[
    /* .ColorScheme-Text{color:#123456} */
    .ColorScheme-Text{color: /* keep */ #ff0000; fill: #abcdef; color:#ff0000 !important; opacity:0.7}
    .ColorScheme-Highlight { color:#00ff00 }
    .ColorScheme-PositiveText{color:#0000ff}
    .ColorScheme-NeutralText{color:#ffff00}
    .ColorScheme-NegativeText{color:#ff00ff}
    .ColorScheme-Accent{color:#00ffff}
    .ColorScheme-Background{color:#000000}
    .ColorScheme-HighlightedText{color:#ffffff}
  ]]></style></svg>)";
  EXPECT_EQ(Holonight::IconRenderer::applySemanticColors(svg, colors), expected);
}

TEST(IconRenderer, UsesOnlyCurrentPaletteForRepeatedRecoloring) {
  const QByteArray svg = R"(<svg><style id='current-color-scheme'>
    .ColorScheme-Text{color:#111111}.ColorScheme-Accent{color:#222222}
  </style></svg>)";
  auto first = semanticColors();
  auto second = semanticColors(Qt::blue);
  second.accent = Qt::green;
  const auto red = QByteArray(svg).replace("#111111", "#ff0000");
  const auto blue = QByteArray(svg).replace("#111111", "#0000ff").replace("#222222", "#00ff00");
  EXPECT_EQ(Holonight::IconRenderer::applySemanticColors(svg, first), red);
  EXPECT_EQ(Holonight::IconRenderer::applySemanticColors(svg, second), blue);
  EXPECT_EQ(Holonight::IconRenderer::applySemanticColors(svg, first), red);
  EXPECT_EQ(Holonight::IconRenderer::applySemanticColors(svg, {}), svg);
  EXPECT_EQ(Holonight::IconRenderer::applySemanticColors(svg, second), blue);
}

TEST(IconRenderer, ConcurrentRecoloringKeepsPalettesIndependent) {
  const QByteArray svg = R"(<svg><style id='current-color-scheme'>.ColorScheme-Text{color:#111111}</style></svg>)";
  std::barrier start{2};
  const auto check = [&](const QColor& color) {
    const auto colors = semanticColors(color);
    const auto expected = QByteArray(svg).replace("#111111", color.name().toLatin1());
    for (int i = 0; i < 32; ++i) {
      start.arrive_and_wait();
      EXPECT_EQ(Holonight::IconRenderer::applySemanticColors(svg, colors), expected);
    }
  };
  const std::jthread worker{check, Qt::red};
  check(Qt::blue);
}

TEST(IconRenderer, RetainsGradientsAndCombinesSemanticAlphaWithAuthoredOpacity) {
  const QByteArray svg = R"(<svg xmlns='http://www.w3.org/2000/svg' width='30' height='10'>
    <!-- Decorative gradient and semantic glyph -->
    <defs><linearGradient id='paint'><stop stop-color='#123456'/><stop offset='1' stop-color='#abcdef'/></linearGradient></defs>
    <style id='current-color-scheme'>.ColorScheme-Accent{color:#112233}</style>
    <rect class='ColorScheme-Accent' fill='currentColor' fill-opacity='0.5' width='10' height='10'/>
    <rect x='10' width='10' height='10' fill='url(#paint)'/>
    <rect x='20' width='10' height='10' fill='#ffffff' opacity='0.2'/>
  </svg>)";
  auto colors = semanticColors();
  colors.accent = QColor(0, 255, 255, 128);
  EXPECT_EQ(Holonight::IconRenderer::applySemanticColors(svg, colors),
            QByteArray(svg).replace("color:#112233", "color:#8000ffff"));
  const auto image = Holonight::IconRenderer::renderSvg(svg, {30, 10}, colors, true);
  const auto authored = Holonight::IconRenderer::renderSvg(svg, {30, 10}, {});
  EXPECT_NEAR(image.pixelColor(5, 5).alpha(), 64, 1);
  EXPECT_NEAR(image.pixelColor(5, 5).green(), 255, 1);
  for (int pixel_x = 10; pixel_x < 30; ++pixel_x) {
    EXPECT_EQ(image.pixelColor(pixel_x, 5), authored.pixelColor(pixel_x, 5));
  }
}

TEST(IconThemeResolver, CandidatesPreserveSpecificityAndSkipUnrenderableArtwork) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  for (const auto& theme : QStringList{"active", "parent", "fallback", "hicolor"}) {
    for (const auto& sub : QStringList{"devices", "apps", "mime"}) {
      ASSERT_TRUE(QDir(dir.path()).mkpath(theme + "/" + sub));
    }
    QByteArray index = "[Icon Theme]\nDirectories=devices,apps,mime\n";
    if (theme == "active") {
      index += "Inherits=parent\n";
    }
    writeFile(dir.filePath(theme + "/index.theme"), index +
                                                        "[devices]\nSize=24\nContext=Devices\n[apps]\nSize=24\nContext="
                                                        "Applications\n[mime]\nSize=24\nContext=MimeTypes\n");
  }
  for (const auto& file : QStringList{
           "active/devices/drive",
           "parent/devices/drive-fast",
           "active/apps/app",
           "active/mime/document",
           "fallback/devices/other",
           "hicolor/devices/color",
       }) {
    writeFile(dir.filePath(file + ".svg"), kSemanticSvg);
  }
  writeFile(dir.filePath("active/devices/broken.svg"), "bad");
  writeFile(dir.filePath("active/devices/blank.svg"),
            "<svg xmlns='http://www.w3.org/2000/svg'><rect width='24' height='24' opacity='0'/></svg>");
  const Holonight::IconThemeContext context{
      .themes = {"active", "fallback", "hicolor"},
      .roots = {dir.path()},
      .fallback_paths = {},
  };
  const auto lookup = [&](const auto& input) { return context.resolve(input, {24, 24}, 1); };
  EXPECT_EQ(lookup(QString("drive-fast-symbolic")).name, "drive-fast");
  EXPECT_EQ(lookup(QString("drive-fast-ext")).name, "drive-fast");
  EXPECT_EQ(lookup(QString("drive-slow")).name, "drive");
  EXPECT_FALSE(lookup(QStringList{"drive-slow"}).isValid());
  EXPECT_EQ(lookup(QStringList{"broken", "blank", "other", "drive"}).name, "other");
  EXPECT_EQ(lookup(QStringList{"color", "other"}).name, "color");
  EXPECT_FALSE(lookup(QStringList{"broken", "blank"}).isValid());
  for (const QString name : {"app", "document"}) {
    EXPECT_FALSE(lookup(name + "-shortened").isValid());
    EXPECT_EQ(lookup(QStringList{name + "-shortened", name}).name, name);
    EXPECT_EQ(lookup(name).name, name);
  }
}

TEST(HnIconImageProvider, ConcurrentDeferredMissesObserveNewHigherPriorityArtwork) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  ASSERT_TRUE(QDir(directory.path()).mkpath("fixture/24"));
  writeFile(directory.filePath("fixture/index.theme"), "[Icon Theme]\nDirectories=24\n[24]\nSize=24\nType=Fixed\n");
  const QString input = QStringLiteral("candidates?deferred=0&theme=fixture&root=%1&candidate=first&candidate=second"
                                      "&semantic=0&size=24&dpr=1.5&request=")
                            .arg(directory.path());
  auto batch = [&](const QString& expected) {
    std::barrier start{5};
    std::vector<std::jthread> workers;
    for (int i = 0; i < 4; ++i) {
      workers.emplace_back([&, i] {
        Holonight::HnIconImageProvider provider;
        QString matched;
        QObject::connect(&provider, &Holonight::HnIconImageProvider::resolved, &provider,
                         [&](const QString& id, const QString& name) {
                           EXPECT_EQ(id, QString::number(i));
                           matched = name;
                         });
        start.arrive_and_wait();
        const auto image = provider.requestImage(input + QString::number(i), nullptr, {36, 36});
        EXPECT_EQ(image.isNull(), expected.isEmpty());
        EXPECT_EQ(matched, expected);
      });
    }
    start.arrive_and_wait();
    Holonight::requestArtworkRefresh();
    const auto before = Holonight::artworkRevision();
    workers.clear();
    EXPECT_GE(Holonight::artworkRevision(), before);
  };
  batch({});
  writeFile(directory.filePath("fixture/24/second.svg"), kSemanticSvg);
  batch("second");
  writeFile(directory.filePath("fixture/24/first.svg"), kSemanticSvg);
  batch("first");
}
