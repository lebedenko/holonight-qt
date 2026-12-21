// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonight/appearance.h"
#include "holonight/appearance_reader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <array>
#include <gtest/gtest.h>
#include <holonight/config/config.h>

namespace {

std::filesystem::path path(const QString& value) { return std::filesystem::path{value.toStdString()}; }

void writeInvalid(const QString& file_path) {
  QFile file{file_path};
  ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
  ASSERT_GT(file.write("not = [valid"), 0);
}

}  // namespace

TEST(ResolvedAppearance, MapsCanonicalDefaultsAndDerivesCatalogValues) {
  const Holonight::AppearanceResolution resolution = Holonight::resolveAppearance(HoloNight::Config::defaults());
  ASSERT_TRUE(resolution);
  EXPECT_TRUE(resolution.diagnostics.isEmpty());
  EXPECT_EQ(resolution.value->scheme, QStringLiteral("holonight-dark"));
  EXPECT_EQ(resolution.value->accent, QStringLiteral("blue"));
  EXPECT_EQ(resolution.value->color_mode, Holonight::ColorMode::Dark);
  EXPECT_EQ(resolution.value->ui_font, QStringLiteral("Inter"));
  EXPECT_EQ(resolution.value->ui_font_size, 12);
  EXPECT_EQ(resolution.value->monospace_font, QStringLiteral("JetBrains Mono"));
  EXPECT_EQ(resolution.value->title_font, QStringLiteral("Audiowide"));
  EXPECT_EQ(resolution.value->title_font_size, 10);
  EXPECT_EQ(resolution.value->display_font, QStringLiteral("Rajdhani"));
  EXPECT_EQ(resolution.value->display_font_size, 24);
  EXPECT_EQ(resolution.value->bodySize(), 12);
  EXPECT_EQ(resolution.value->headingSize(), 18);
}

TEST(ResolvedAppearance, RejectsUnsupportedCatalogSelections) {
  HoloNight::Config::Appearance appearance = HoloNight::Config::defaults();
  appearance.theme.scheme = "missing";
  Holonight::AppearanceResolution resolution = Holonight::resolveAppearance(appearance);
  ASSERT_FALSE(resolution);
  ASSERT_EQ(resolution.diagnostics.size(), 1);
  EXPECT_EQ(resolution.diagnostics.front().code, Holonight::AppearanceDiagnosticCode::UnsupportedScheme);

  appearance = HoloNight::Config::defaults();
  appearance.theme.accent = "missing";
  resolution = Holonight::resolveAppearance(appearance);
  ASSERT_FALSE(resolution);
  EXPECT_EQ(resolution.diagnostics.front().code, Holonight::AppearanceDiagnosticCode::UnsupportedAccent);
}

TEST(ResolvedAppearance, MapsOptionalShapeSelectionWithoutSentinels) {
  HoloNight::Config::Appearance appearance = HoloNight::Config::defaults();
  appearance.shape.style = HoloNight::Config::ShapeStyle::Chamfered;
  appearance.shape.scale = 1.5;
  appearance.shape.base_radius = 7.0;
  appearance.shape.base_chamfer = 9.0;
  const Holonight::AppearanceResolution resolution = Holonight::resolveAppearance(appearance);
  ASSERT_TRUE(resolution);
  EXPECT_EQ(resolution.value->shape_style, Holonight::ResolvedShapeStyle::Chamfered);
  EXPECT_EQ(resolution.value->shape_scale, 1.5);
  EXPECT_EQ(resolution.value->base_radius, 7.0);
  EXPECT_EQ(resolution.value->base_chamfer, 9.0);
}

TEST(AppearanceReader, MissingStartupUsesCanonicalDefaults) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  Holonight::AppearanceReader reader{directory.filePath(QStringLiteral("appearance.toml"))};
  EXPECT_EQ(reader.appearance().scheme, QStringLiteral("holonight-dark"));
  EXPECT_EQ(reader.revision(), 0);
}

TEST(AppearanceReader, InvalidStartupReportsDiagnosticAndUsesDefaults) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const QString file_path = directory.filePath(QStringLiteral("appearance.toml"));
  writeInvalid(file_path);
  Holonight::AppearanceReader reader{file_path};
  EXPECT_EQ(reader.appearance().scheme, QStringLiteral("holonight-dark"));
  ASSERT_FALSE(reader.diagnostics().isEmpty());
  EXPECT_EQ(reader.diagnostics().front().code, Holonight::AppearanceDiagnosticCode::Configuration);
}

TEST(AppearanceReader, PublishesValidReloadAndRetainsItAfterInvalidReplacement) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const QString file_path = directory.filePath(QStringLiteral("appearance.toml"));
  Holonight::AppearanceReader reader{file_path};
  QSignalSpy appearance_spy{&reader, &Holonight::AppearanceReader::appearanceChanged};
  QSignalSpy palette_spy{&reader, &Holonight::AppearanceReader::paletteChanged};

  HoloNight::Config::Appearance appearance = HoloNight::Config::defaults();
  appearance.theme.scheme = "holonight-light";
  ASSERT_TRUE(HoloNight::Config::writeAtomically(appearance, path(file_path)));
  EXPECT_TRUE(reader.reload());
  EXPECT_EQ(reader.appearance().scheme, QStringLiteral("holonight-light"));
  EXPECT_EQ(reader.revision(), 1);
  EXPECT_EQ(appearance_spy.count(), 1);
  EXPECT_EQ(palette_spy.count(), 1);

  writeInvalid(file_path);
  EXPECT_FALSE(reader.reload());
  EXPECT_EQ(reader.appearance().scheme, QStringLiteral("holonight-light"));
  EXPECT_EQ(reader.revision(), 1);
  EXPECT_EQ(appearance_spy.count(), 1);
}

TEST(AppearanceReader, WatchesLateCreationAndRepeatedAtomicReplacement) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const QString file_path = directory.filePath(QStringLiteral("nested/appearance.toml"));
  Holonight::AppearanceReader reader{file_path};
  QSignalSpy appearance_spy{&reader, &Holonight::AppearanceReader::appearanceChanged};

  ASSERT_TRUE(QDir{}.mkpath(QFileInfo{file_path}.absolutePath()));
  HoloNight::Config::Appearance appearance = HoloNight::Config::defaults();
  appearance.theme.scheme = "holonight-light";
  ASSERT_TRUE(HoloNight::Config::writeAtomically(appearance, path(file_path)));
  ASSERT_TRUE(
      QTest::qWaitFor([&reader] { return reader.appearance().scheme == QStringLiteral("holonight-light"); }, 2000));

  appearance.theme.scheme = "holonight-storm";
  ASSERT_TRUE(HoloNight::Config::writeAtomically(appearance, path(file_path)));
  ASSERT_TRUE(
      QTest::qWaitFor([&reader] { return reader.appearance().scheme == QStringLiteral("holonight-storm"); }, 2000));
  EXPECT_EQ(reader.revision(), 2);
  EXPECT_EQ(appearance_spy.count(), 2);
}

TEST(AppearanceReader, SemanticallyUnchangedReplacementDoesNotPublishRevision) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const QString file_path = directory.filePath(QStringLiteral("appearance.toml"));
  const HoloNight::Config::Appearance appearance = HoloNight::Config::defaults();
  ASSERT_TRUE(HoloNight::Config::writeAtomically(appearance, path(file_path)));
  Holonight::AppearanceReader reader{file_path};
  QSignalSpy appearance_spy{&reader, &Holonight::AppearanceReader::appearanceChanged};

  ASSERT_TRUE(HoloNight::Config::writeAtomically(appearance, path(file_path)));
  QTest::qWait(100);  // Observe the absence of a revision after replacement.
  EXPECT_EQ(reader.revision(), 0);
  EXPECT_EQ(appearance_spy.count(), 0);
}

TEST(AppearanceReader, SparseV2WarningsArePreservedAndInvalidKnownValuesRetainLastValid) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const auto file_path = directory.filePath(QStringLiteral("appearance.toml"));
  {
    QFile file(file_path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    ASSERT_GT(file.write("version=2\n[theme]\nscheme='holonight-light'\nunknown=7\n"), 0);
  }
  Holonight::AppearanceReader reader{file_path};
  EXPECT_EQ(reader.appearance().scheme, QStringLiteral("holonight-light"));
  ASSERT_EQ(reader.diagnostics().size(), 1);
  EXPECT_EQ(reader.diagnostics().front().severity, Holonight::AppearanceDiagnosticSeverity::Warning);
  QSignalSpy changes{&reader, &Holonight::AppearanceReader::appearanceChanged};
  {
    QFile file(file_path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    ASSERT_GT(file.write("version=2\n[typography]\nui_size=1\n"), 0);
  }
  EXPECT_FALSE(reader.reload());
  EXPECT_EQ(reader.appearance().scheme, QStringLiteral("holonight-light"));
  EXPECT_EQ(changes.count(), 0);
  EXPECT_FALSE(reader.diagnostics().isEmpty());
}

TEST(AppearanceReader, V2DeletionAndNestedParentRecreationRecoverWithoutReadTimeWrites) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const auto file_path = directory.filePath(QStringLiteral("nested/appearance.toml"));
  const auto saved = HoloNight::Config::saveAppearanceDocument(
      path(file_path), {
                           {
                               .key = {"theme", "scheme"},
                               .baseline = std::nullopt,
                               .pending = HoloNight::Config::Value{std::string{"holonight-light"}},
                           },
                       });
  ASSERT_EQ(saved.status, HoloNight::Config::SaveStatus::Success);
  Holonight::AppearanceReader reader{file_path};
  QSignalSpy changes{&reader, &Holonight::AppearanceReader::appearanceChanged};
  ASSERT_TRUE(QFile::remove(file_path));
  ASSERT_TRUE(QDir{QFileInfo{file_path}.absolutePath()}.removeRecursively());
  ASSERT_TRUE(
      QTest::qWaitFor([&reader] { return reader.appearance().scheme == QStringLiteral("holonight-dark"); }, 2000));
  EXPECT_FALSE(QFileInfo::exists(file_path));
  EXPECT_TRUE(reader.diagnostics().isEmpty());
  ASSERT_EQ(HoloNight::Config::saveAppearanceDocument(
                path(file_path),
                {{{"theme", "scheme"}, std::nullopt, HoloNight::Config::Value{std::string{"holonight-storm"}}}})
                .status,
            HoloNight::Config::SaveStatus::Success);
  ASSERT_TRUE(
      QTest::qWaitFor([&reader] { return reader.appearance().scheme == QStringLiteral("holonight-storm"); }, 2000));
  EXPECT_EQ(changes.count(), 2);
}

TEST(AppearanceReader, V1ToV2MetadataUpgradeDoesNotEmitEffectiveChange) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const auto file_path = directory.filePath(QStringLiteral("appearance.toml"));
  ASSERT_TRUE(HoloNight::Config::writeAtomically(HoloNight::Config::defaults(), path(file_path)));
  Holonight::AppearanceReader reader{file_path};
  QSignalSpy changes{&reader, &Holonight::AppearanceReader::appearanceChanged};
  ASSERT_EQ(HoloNight::Config::saveAppearanceDocument(path(file_path), {}).status,
            HoloNight::Config::SaveStatus::Success);
  EXPECT_TRUE(reader.reload());
  EXPECT_EQ(reader.revision(), 0);
  EXPECT_EQ(changes.count(), 0);
}

TEST(AppearanceReader, RecreatedSymlinkTargetInAnotherDirectoryIsObserved) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  ASSERT_TRUE(QDir{directory.path()}.mkdir(QStringLiteral("links")));
  ASSERT_TRUE(QDir{directory.path()}.mkdir(QStringLiteral("targets")));
  const auto target = directory.filePath(QStringLiteral("targets/appearance.toml"));
  const auto link = directory.filePath(QStringLiteral("links/appearance.toml"));
  ASSERT_TRUE(HoloNight::Config::writeAtomically(HoloNight::Config::defaults(), path(target)));
  std::filesystem::create_symlink(path(target), path(link));
  Holonight::AppearanceReader reader{link};
  ASSERT_TRUE(QFile::remove(target));
  ASSERT_TRUE(QTest::qWaitFor([&reader] { return !reader.diagnostics().isEmpty(); }, 2000));
  ASSERT_EQ(
      HoloNight::Config::saveAppearanceDocument(
          path(target), {{{"theme", "scheme"}, std::nullopt, HoloNight::Config::Value{std::string{"holonight-light"}}}})
          .status,
      HoloNight::Config::SaveStatus::Success);
  ASSERT_TRUE(
      QTest::qWaitFor([&reader] { return reader.appearance().scheme == QStringLiteral("holonight-light"); }, 2000));
  EXPECT_TRUE(reader.diagnostics().isEmpty());
}

TEST(AppearanceReader, InitiallyDanglingSymlinkRecoversAfterTargetCreation) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  ASSERT_TRUE(QDir{directory.path()}.mkdir(QStringLiteral("links")));
  const auto target = directory.filePath(QStringLiteral("missing/appearance.toml"));
  const auto link = directory.filePath(QStringLiteral("links/appearance.toml"));
  std::filesystem::create_symlink(path(target), path(link));
  Holonight::AppearanceReader reader{link};
  ASSERT_FALSE(reader.diagnostics().isEmpty());
  ASSERT_EQ(
      HoloNight::Config::saveAppearanceDocument(
          path(target), {{{"theme", "scheme"}, std::nullopt, HoloNight::Config::Value{std::string{"holonight-light"}}}})
          .status,
      HoloNight::Config::SaveStatus::Success);
  ASSERT_TRUE(
      QTest::qWaitFor([&reader] { return reader.appearance().scheme == QStringLiteral("holonight-light"); }, 2000));
  EXPECT_TRUE(reader.diagnostics().isEmpty());
}

namespace {
struct FieldChange {
  const char* name;
  void (*apply)(HoloNight::Config::Appearance&);
  bool palette = false;
  bool shape = false;
};

class AppearanceField : public testing::TestWithParam<FieldChange> {};

TEST_P(AppearanceField, ClassifiesOnlyEffectiveChanges) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const auto file = directory.filePath("appearance.toml");
  auto appearance = HoloNight::Config::defaults();
  ASSERT_TRUE(HoloNight::Config::writeAtomically(appearance, path(file)));
  Holonight::AppearanceReader reader(file);
  QSignalSpy all(&reader, &Holonight::AppearanceReader::appearanceChanged);
  QSignalSpy palette(&reader, &Holonight::AppearanceReader::paletteChanged);
  QSignalSpy theme(&reader, &Holonight::AppearanceReader::themeChanged);
  QSignalSpy shape(&reader, &Holonight::AppearanceReader::shapeChanged);
  QSignalSpy diagnostics(&reader, &Holonight::AppearanceReader::diagnosticsChanged);
  const auto& field = GetParam();
  field.apply(appearance);
  ASSERT_TRUE(HoloNight::Config::writeAtomically(appearance, path(file)));
  ASSERT_TRUE(reader.reload());
  const auto valid = reader.appearance();
  ASSERT_TRUE(reader.reload());
  EXPECT_EQ(diagnostics.size(), 0);
  writeInvalid(file);
  EXPECT_FALSE(reader.reload());
  EXPECT_FALSE(reader.reload());
  EXPECT_EQ(diagnostics.size(), 1);
  EXPECT_EQ(reader.appearance(), valid);
  ASSERT_TRUE(HoloNight::Config::writeAtomically(appearance, path(file)));
  EXPECT_TRUE(reader.reload());
  EXPECT_EQ(diagnostics.size(), 2);
  EXPECT_EQ(reader.revision(), 1);
  EXPECT_EQ(all.size(), 1);
  EXPECT_EQ(palette.size(), int(field.palette));
  EXPECT_EQ(theme.size(), int(!field.shape));
  EXPECT_EQ(shape.size(), int(field.shape));
}

const auto kChanges = std::to_array<FieldChange>({
    {.name = "theme_scheme", .apply = [](auto& value) { value.theme.scheme = "holonight-light"; }, .palette = true},
    {.name = "theme_accent", .apply = [](auto& value) { value.theme.accent = "violet"; }, .palette = true},
    {.name = "typography_ui_family", .apply = [](auto& value) { value.typography.ui_family = "Test Sans"; }},
    {.name = "typography_ui_size", .apply = [](auto& value) { value.typography.ui_size = 17; }},
    {.name = "typography_title_family", .apply = [](auto& value) { value.typography.title_family = "Test Sans"; }},
    {.name = "typography_title_size", .apply = [](auto& value) { value.typography.title_size = 17; }},
    {
        .name = "typography_monospace_family",
        .apply = [](auto& value) { value.typography.monospace_family = "Test Sans"; },
    },
    {.name = "typography_monospace_size", .apply = [](auto& value) { value.typography.monospace_size = 17; }},
    {.name = "typography_display_family", .apply = [](auto& value) { value.typography.display_family = "Test Sans"; }},
    {.name = "typography_display_size", .apply = [](auto& value) { value.typography.display_size = 17; }},
    {.name = "icons_theme", .apply = [](auto& value) { value.icons.theme = "TestIcons"; }},
    {.name = "icons_fallback", .apply = [](auto& value) { value.icons.fallback = "TestIcons"; }},
    {.name = "icons_cursor", .apply = [](auto& value) { value.icons.cursor = "TestIcons"; }},
    {.name = "layout_scale", .apply = [](auto& value) { value.layout.scale = 1.25; }},
    {.name = "shape_scale", .apply = [](auto& value) { value.shape.scale = 1.5; }, .shape = true},
    {
        .name = "shape_style",
        .apply = [](auto& value) { value.shape.style = HoloNight::Config::ShapeStyle::Rounded; },
        .shape = true,
    },
    {.name = "shape_base_radius", .apply = [](auto& value) { value.shape.base_radius = 7.0; }, .shape = true},
    {.name = "shape_base_chamfer", .apply = [](auto& value) { value.shape.base_chamfer = 9.0; }, .shape = true},
});
INSTANTIATE_TEST_SUITE_P(Configuration, AppearanceField, testing::ValuesIn(kChanges),
                         [](const auto& info) { return info.param.name; });
}  // namespace
