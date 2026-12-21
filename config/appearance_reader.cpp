// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonight/appearance_reader.h"

#include "appearance_loader.h"
#include "holonight/document_watcher.h"

#include <QDebug>

#include <holonight/config/config.h>
#include <tuple>

namespace Holonight {
namespace {

[[nodiscard]] QString canonicalConfigPath() {
  const HoloNight::Config::Result<std::filesystem::path> result = HoloNight::Config::resolveAppearancePath();
  return result ? QString::fromStdString(result.value->string()) : QString{};
}

[[nodiscard]] QVector<AppearanceDiagnostic> qtDiagnostics(const std::vector<HoloNight::Config::Diagnostic>& source) {
  QVector<AppearanceDiagnostic> result;
  result.reserve(static_cast<qsizetype>(source.size()));
  for (const HoloNight::Config::Diagnostic& diagnostic : source) {
    result.append(qtDiagnostic(diagnostic));
  }
  return result;
}

auto palette(const ResolvedAppearance& value) { return std::tie(value.scheme, value.accent); }
auto typography(const ResolvedAppearance& value) {
  return std::tie(value.ui_font, value.ui_font_size, value.monospace_font, value.monospace_font_size, value.title_font,
                  value.title_font_size, value.display_font, value.display_font_size);
}
auto icons(const ResolvedAppearance& value) {
  return std::tie(value.icon_theme, value.fallback_icon_theme, value.cursor_theme);
}
auto layout(const ResolvedAppearance& value) { return value.layout_scale; }
auto shape(const ResolvedAppearance& value) {
  return std::tie(value.shape_style, value.shape_scale, value.base_radius, value.base_chamfer);
}

}  // namespace

AppearanceResolution loadAppearance(const HoloNight::Config::Result<HoloNight::Config::DocumentSnapshot>& snapshot) {
  if (!snapshot) {
    return {.value = std::nullopt, .diagnostics = qtDiagnostics(snapshot.diagnostics)};
  }
  const auto loaded = HoloNight::Config::decodeAppearanceDocument(*snapshot.value);
  auto diagnostics = qtDiagnostics(loaded.diagnostics);
  if (!loaded) {
    return {.value = std::nullopt, .diagnostics = std::move(diagnostics)};
  }
  auto resolved = resolveAppearance(loaded.value->appearance);
  diagnostics.append(resolved.diagnostics);
  return {.value = std::move(resolved.value), .diagnostics = std::move(diagnostics)};
}

ResolvedAppearance startupAppearance(const AppearanceResolution& loaded) {
  return loaded ? *loaded.value : *resolveAppearance(HoloNight::Config::defaults()).value;
}

AppearanceReader::AppearanceReader(QObject* parent) : AppearanceReader{canonicalConfigPath(), parent} {}

AppearanceReader::AppearanceReader(QString config_file, QObject* parent)
    : QObject{parent}, config_file_{std::move(config_file)} {
  watcher_ = std::make_unique<DocumentWatcher>(config_file_);
  connect(watcher_.get(), &DocumentWatcher::documentChanged, this, &AppearanceReader::reload);
  initialize();
}

AppearanceReader::~AppearanceReader() = default;

void AppearanceReader::initialize() {
  auto loaded = loadAppearance(watcher_->read());
  appearance_ = startupAppearance(loaded);
  publishDiagnostics(std::move(loaded.diagnostics));
}

bool AppearanceReader::reload() {
  auto loaded = loadAppearance(watcher_->read());
  watcher_->refresh();
  publishDiagnostics(std::move(loaded.diagnostics));
  if (!loaded) {
    return false;
  }
  const auto& candidate = *loaded.value;
  if (candidate == appearance_) {
    return true;
  }

  const bool palette_changed = palette(candidate) != palette(appearance_);
  const bool theme_changed = palette_changed || typography(candidate) != typography(appearance_) ||
                             icons(candidate) != icons(appearance_) || layout(candidate) != layout(appearance_);
  const bool shape_changed = shape(candidate) != shape(appearance_);
  appearance_ = candidate;
  ++revision_;
  Q_EMIT appearanceChanged();
  if (palette_changed) {
    Q_EMIT paletteChanged();
  }
  if (theme_changed) {
    Q_EMIT themeChanged();
  }
  if (shape_changed) {
    Q_EMIT shapeChanged();
  }
  return true;
}

void AppearanceReader::publishDiagnostics(QVector<AppearanceDiagnostic> diagnostics) {
  if (diagnostics == diagnostics_) {
    return;
  }
  diagnostics_ = std::move(diagnostics);
  for (const AppearanceDiagnostic& diagnostic : diagnostics_) {
    if (diagnostic.severity == AppearanceDiagnosticSeverity::Error) {
      qWarning().noquote() << diagnostic.message;
    }
  }
  Q_EMIT diagnosticsChanged();
}

}  // namespace Holonight
