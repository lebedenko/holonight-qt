// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include <QDir>
#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QPalette>
#include <QStyleHints>
#include <QTemporaryDir>

#include <cstdio>
#include <print>

namespace {

QImage renderIcon(const QString& name) { return QIcon::fromTheme(name).pixmap(QSize{16, 16}).toImage(); }

int checkThemedIcons(const QTemporaryDir& fixture) {
  const QString primary = QIcon::themeName();
  if (primary.isEmpty() || !QDir{fixture.path()}.mkpath(primary + QStringLiteral("/places/24")) ||
      !QDir{fixture.path()}.mkpath(QStringLiteral("hn-bootstrap-parent/16x16/places"))) {
    return 2;
  }
  const auto write_file = [](const QString& path, const QByteArray& bytes) {
    QFile file{path};
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
  };
  if (!write_file(fixture.filePath(primary + QStringLiteral("/index.theme")),
                  "[Icon Theme]\nName=Fixture\nInherits=hn-bootstrap-parent\nDirectories=places/24\n"
                  "ScaledDirectories=places/24/.\n[places/24]\nSize=24\nType=Scalable\nMinSize=16\nMaxSize=32\n"
                  "[places/24/.]\nSize=24\nScale=2\nType=Scalable\nMinSize=16\nMaxSize=32\n") ||
      !write_file(fixture.filePath(QStringLiteral("hn-bootstrap-parent/index.theme")),
                  "[Icon Theme]\nName=Parent\nDirectories=16x16/places\n[16x16/places]\nSize=16\nType=Fixed\n") ||
      !write_file(fixture.filePath(primary + QStringLiteral("/places/24/folder.svg")),
                  "<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'>"
                  "<rect width='16' height='16' fill='#ff0000'/></svg>") ||
      !write_file(fixture.filePath(QStringLiteral("hn-bootstrap-parent/16x16/places/folder.svg")),
                  "<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'>"
                  "<rect width='16' height='16' fill='#00bcd4'/></svg>") ||
      !write_file(fixture.filePath(QStringLiteral("hn-bootstrap-parent/16x16/places/hn-bootstrap-symbolic.svg")),
                  "<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'>"
                  "<rect width='16' height='16' fill='#000'/></svg>")) {
    return 3;
  }
  QIcon::setThemeSearchPaths({fixture.path()});
  const QImage folder = QIcon::fromTheme(QStringLiteral("folder")).pixmap(QSize{16, 16}).toImage();
  if (folder.isNull() || folder.pixelColor(8, 8) != QColor{Qt::red}) {
    std::println(stderr, "primary theme: {}, folder color: {}", qPrintable(primary),
                 folder.isNull() ? "none" : qPrintable(folder.pixelColor(8, 8).name()));
    return 5;
  }
  const QImage inherited = QIcon::fromTheme(QStringLiteral("hn-bootstrap-symbolic")).pixmap(QSize{16, 16}).toImage();
  if (inherited.isNull()) {
    return 6;
  }
  QPalette test_palette = QGuiApplication::palette();
  test_palette.setColor(QPalette::Active, QPalette::Text, Qt::red);
  QGuiApplication::setPalette(test_palette);
  const QImage icon = QIcon::fromTheme(QStringLiteral("hn-bootstrap-symbolic")).pixmap(QSize{16, 16}).toImage();
  if (icon.isNull() || icon.pixelColor(8, 8) != QColor{Qt::red}) {
    std::println(stderr, "theme icon: null={:d} color={}", static_cast<int>(icon.isNull()),
                 icon.isNull() ? "none" : qPrintable(icon.pixelColor(8, 8).name()));
    return 4;
  }

  return 0;
}

int checkStandaloneIcons(const QTemporaryDir& fixture) {
  const QString pixmaps = fixture.filePath(QStringLiteral("data/pixmaps"));
  QImage standalone{16, 16, QImage::Format_RGB32};
  standalone.fill(Qt::green);
  if (!standalone.save(pixmaps + QStringLiteral("/hn-standalone-app.png"))) {
    return 7;
  }

  const QString standalone_name = QStringLiteral("hn-standalone-app");
  const QImage standalone_icon = renderIcon(standalone_name);
  if (standalone_icon.isNull() || standalone_icon.pixelColor(8, 8) != QColor{Qt::green}) {
    std::println(stderr, "Standalone PNG did not render from the XDG pixmaps directory");
    return 8;
  }

  QIcon::setThemeSearchPaths({fixture.filePath(QStringLiteral("empty-themes"))});
  const QString generic_name = QStringLiteral("application-x-executable");
  const auto default_paths = QIcon::fallbackSearchPaths();
  if (default_paths.isEmpty() || default_paths.first() != pixmaps ||
      default_paths.count(QStringLiteral("/usr/share/pixmaps")) != 1 ||
      default_paths.last() != QStringLiteral(":/holonight/platformtheme/pixmaps") ||
      renderIcon(generic_name).isNull()) {
    std::println(stderr, "Default pixmaps paths or bundled generic icon are missing");
    return 9;
  }

  if (!standalone.save(pixmaps + QLatin1Char('/') + generic_name + QStringLiteral(".png"))) {
    return 7;
  }
  const QImage installed_generic = renderIcon(generic_name);
  if (installed_generic.isNull() || installed_generic.pixelColor(8, 8) != QColor{Qt::green}) {
    std::println(stderr, "Installed generic icon did not take precedence over the bundled icon");
    return 10;
  }
  const auto specific = generic_name + QStringLiteral("-special-symbolic");
  if (!QIcon::hasThemeIcon(generic_name) || QIcon::hasThemeIcon(specific) ||
      QIcon::fromTheme(specific).name() != generic_name || renderIcon(specific).pixelColor(8, 8) != QColor(Qt::green)) {
    std::println(stderr, "Shortened icon did not retain the matched name and ordinary colors");
    return 13;
  }
  const QString missing_name = QStringLiteral("hn-absent-app");
  if (!QIcon::fromTheme(missing_name).isNull() ||
      QIcon::fromTheme(missing_name, QIcon::fromTheme(generic_name)).pixmap(QSize{16, 16}).isNull()) {
    std::println(stderr, "Missing icon lookup did not respect the caller's explicit fallback");
    return 11;
  }

  const QString override_path = fixture.filePath(QStringLiteral("override-pixmaps"));
  standalone.fill(Qt::blue);
  if (!standalone.save(override_path + QStringLiteral("/hn-standalone-app.png"))) {
    return 7;
  }
  QIcon::setFallbackSearchPaths({override_path});
  const QImage overridden_icon = renderIcon(standalone_name);
  if (overridden_icon.isNull() || overridden_icon.pixelColor(8, 8) != QColor{Qt::blue} ||
      !QIcon::fromTheme(generic_name).isNull()) {
    std::println(stderr, "Explicit paths did not replace the default standalone icon paths");
    return 12;
  }

  return 0;
}

}  // namespace

int main(int argc, char* argv[]) {
  QTemporaryDir fixture;
  if (!fixture.isValid() || !QDir{fixture.path()}.mkpath(QStringLiteral("data/pixmaps")) ||
      !QDir{fixture.path()}.mkpath(QStringLiteral("empty-themes")) ||
      !QDir{fixture.path()}.mkpath(QStringLiteral("override-pixmaps"))) {
    return 2;
  }
  qputenv("XDG_DATA_HOME", QFile::encodeName(fixture.filePath(QStringLiteral("data"))));
  qputenv("XDG_DATA_DIRS", QFile::encodeName(fixture.filePath(QStringLiteral("system-data"))));

  QGuiApplication application{argc, argv};

  const QPalette palette = QGuiApplication::palette();
  if (!palette.color(QPalette::Window).isValid() || QGuiApplication::font().family().isEmpty() ||
      QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Unknown) {
    return 1;
  }

  QImage competing_icon{16, 16, QImage::Format_RGB32};
  competing_icon.fill(Qt::green);
  if (!competing_icon.save(fixture.filePath(QStringLiteral("data/pixmaps/folder.png")))) {
    return 7;
  }
  const int theme_result = checkThemedIcons(fixture);
  return theme_result != 0 ? theme_result : checkStandaloneIcons(fixture);
}
