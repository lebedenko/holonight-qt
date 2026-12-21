// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QPixmapCache>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSaveFile>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <array>
#include <memory>
#include <span>

namespace {
QByteArray document(const QByteArray& scheme, const QByteArray& accent) {
  return "version = 1\n[theme]\nscheme = \"" + scheme + "\"\naccent = \"" + accent +
         "\"\n"
         "[typography]\nui_family = \"Inter\"\nui_size = 12\nmonospace_family = \"JetBrains Mono\"\n"
         "monospace_size = 12\ntitle_family = \"Audiowide\"\ntitle_size = 10\ndisplay_family = "
         "\"Rajdhani\"\ndisplay_size = 24\n"
         "[icons]\ntheme = \"HoloNight\"\nfallback = \"Papirus\"\ncursor = \"default\"\n"
         "[layout]\nscale = 1.0\n[shape]\nstyle = \"inherit\"\nscale = 1.0\n";
}
bool replace(const QString& path, const QByteArray& bytes) {
  QSaveFile file(path);
  return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}
QByteArray colors(const QPalette& palette) {
  QByteArray result;
  for (auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
    for (auto role : {QPalette::Window, QPalette::Base, QPalette::Text, QPalette::Highlight, QPalette::Link}) {
      result += palette.color(group, role).name(QColor::HexArgb).toUtf8() + '\n';
    }
  }
  return result;
}
class Events : public QObject {
 public:
  int changes = 0;
  bool eventFilter(QObject* watched, QEvent* event) override {
    if (watched == qGuiApp && event->type() == QEvent::ApplicationPaletteChange) {
      ++changes;
    }
    return false;
  }
};
}  // namespace

// Keep the process-level scenarios in execution order for failure diagnosis.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
int main(int argc, char** argv) {
  // root, mode, optional snapshot scheme/accent
  if (argc < 3) {
    return 1;
  }
  const std::span<char*> arguments(argv, static_cast<std::size_t>(argc));
  const QByteArray root(arguments[1]);
  const QByteArray mode(arguments[2]);
  const bool snapshot = argc == 5;
  QTemporaryDir directory;
  const QString path = directory.filePath(QStringLiteral("appearance.toml"));
  if (!replace(path, document(snapshot ? QByteArray(arguments[3]) : "holonight-dark",
                              snapshot ? QByteArray(arguments[4]) : "blue"))) {
    return 2;
  }
  const QString icons = directory.filePath("icons");
  QDir().mkpath(icons + "/HoloNight/scalable/places");
  if (!replace(icons + "/HoloNight/index.theme",
               "[Icon Theme]\nName=HoloNight\nDirectories=scalable/places\n"
               "[scalable/places]\nSize=32\nType=Scalable\nMinSize=1\nMaxSize=256\nContext=Places\n") ||
      !replace(
          icons + "/HoloNight/scalable/places/folder.svg",
          "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"32\" height=\"32\">"
          "<style id=\"current-color-scheme\">.ColorScheme-Highlight{color:#ff0000;}"
          ".ColorScheme-Accent{color:#ff0000;}</style>"
          "<rect class=\"ColorScheme-Highlight\" fill=\"currentColor\" width=\"16\" height=\"32\"/>"
          "<rect class=\"ColorScheme-Accent\" fill=\"currentColor\" x=\"16\" width=\"16\" height=\"32\"/></svg>")) {
    return 14;
  }
  QIcon::setThemeSearchPaths({icons});
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toUtf8());
  qputenv("QT_QPA_PLATFORMTHEME", "holonight");
  qputenv("QT_PLUGIN_PATH", root);
  qputenv("QT_STYLE_OVERRIDE", mode == "holonight" ? "Holonight" : "Fusion");
  qputenv("QT_QUICK_CONTROLS_STYLE", "Holonight");
  std::unique_ptr<QGuiApplication> app;
  if (mode == "gui" || mode == "quick") {
    app = std::make_unique<QGuiApplication>(argc, argv);
  } else {
    app = std::make_unique<QApplication>(argc, argv);
  }
  QFile maps(QStringLiteral("/proc/self/maps"));
  if (!maps.open(QIODevice::ReadOnly) || !maps.readAll().contains(root + "/platformthemes/libqholonight.so")) {
    qCritical("Requested platform plugin was not mapped");
    return 3;
  }
  if (snapshot) {
    QFile output;
    if (!output.open(stdout, QIODevice::WriteOnly)) {
      return 11;
    }
    output.write(colors(QGuiApplication::palette()));
    return 0;
  }
  const QIcon retained = QIcon::fromTheme("folder");
  auto iconMatches = [&] {
    const auto expected = QGuiApplication::palette().color(QPalette::Highlight);
    const auto accent = QGuiApplication::palette().color(QPalette::Accent);
    const std::array icons{retained, QIcon::fromTheme("folder")};
    return std::ranges::all_of(icons, [&expected, &accent](const QIcon& icon) {
      const auto image = icon.pixmap(32).toImage();
      return image.pixelColor(8, 16) == expected && image.pixelColor(24, 16) == accent;
    });
  };
  if (!iconMatches()) {
    return 15;
  }
  QQmlEngine engine;
  QQmlComponent component(&engine);
  component.setData(mode == "quick"
                        ? "import QtQuick\nimport QtQuick.Controls as Controls\n"
                          "Controls.ApplicationWindow { property color observed: button.palette.window; property color "
                          "observedAccent: button.palette.highlight; Controls.Button { id: button } }"
                        : "import QtQuick\nSystemPalette { property color observedAccent: highlight }",
                    QUrl());
  std::unique_ptr<QObject> object(component.create());
  if (!object) {
    qCritical() << component.errors();
    return 4;
  }
  Events events;
  app->installEventFilter(&events);
  QSignalSpy schemes(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged);
  QPalette explicit_palette;
  if (mode == "override") {
    explicit_palette.setColor(QPalette::Active, QPalette::Text, QColor("#123456"));
    explicit_palette.setColor(QPalette::Active, QPalette::Accent, QColor("#ab34cd"));
    QGuiApplication::setPalette(explicit_palette);
  }
  const auto mask = QGuiApplication::palette().resolveMask();
  QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);  // Attach the deferred watcher.
  // These accents differ semantically but produce the same effective QPalette.
  QPixmap sentinel(1, 1);
  sentinel.fill(Qt::red);
  QPixmapCache::insert("holonight-noop-probe", sentinel);
  const int unchanged_events = events.changes;
  for (const QByteArray& accent : {QByteArray("default"), QByteArray("blue")}) {
    if (!replace(path, document("holonight-dark", accent))) {
      return 12;
    }
    QTest::qWait(300);  // Observe absence of effective palette changes.
    if (events.changes != unchanged_events || !schemes.isEmpty() ||
        !QPixmapCache::find("holonight-noop-probe", &sentinel)) {
      qCritical("Effective palette did not change but the platform notified Qt");
      return 13;
    }
  }
  for (const auto& selection : {
           qMakePair(QByteArray("holonight-light"), QByteArray("blue")),
           qMakePair(QByteArray("holonight-dark"), QByteArray("blue")),
           qMakePair(QByteArray("holonight-mocha"), QByteArray("blue")),
           qMakePair(QByteArray("holonight-mocha"), QByteArray("cyan")),
           qMakePair(QByteArray("holonight-mocha"), QByteArray("blue")),
           qMakePair(QByteArray("holonight-mocha"), QByteArray("cyan")),
           qMakePair(QByteArray("holonight-mocha"), QByteArray("violet")),
       }) {
    QProcess reference;
    reference.start(QCoreApplication::applicationFilePath(), {
                                                                 QString::fromUtf8(root),
                                                                 QString::fromUtf8(mode),
                                                                 QString::fromUtf8(selection.first),
                                                                 QString::fromUtf8(selection.second),
                                                             });
    if (!reference.waitForFinished(10000) || reference.exitCode() != 0) {
      qCritical() << reference.readAllStandardError();
      return 5;
    }
    QByteArray expected = reference.readAllStandardOutput();
    if (mode == "override") {
      auto lines = expected.split('\n');
      lines[2] = "#ff123456";
      expected = lines.join('\n');
    }
    QPixmapCache::insert("holonight-stale-icon-probe", sentinel);
    const int before = events.changes;
    const auto scheme_signals = schemes.count();
    if (!replace(path, document(selection.first, selection.second)) ||
        !QTest::qWaitFor([&] { return colors(QGuiApplication::palette()) == expected; }, 5000)) {
      qCritical() << "Palette did not converge" << mode << selection << colors(QGuiApplication::palette()) << expected;
      return 6;
    }
    if (!QTest::qWaitFor(
            [&] {
              return events.changes > before && iconMatches() &&
                     object->property("observedAccent").value<QColor>() ==
                         QGuiApplication::palette().color(QPalette::Highlight);
            },
            200) ||
        QPixmapCache::find("holonight-stale-icon-probe", &sentinel)) {
      return 16;
    }
    if (events.changes <= before ||
        schemes.count() - scheme_signals != (selection.first == "holonight-mocha" ? 0 : 1) ||
        object->property(mode == "quick" ? "observed" : "window").value<QColor>() !=
            QGuiApplication::palette().color(QPalette::Window) ||
        object->property("observedAccent").value<QColor>() != QGuiApplication::palette().color(QPalette::Highlight) ||
        (mode == "override" && QGuiApplication::palette().resolveMask() != mask)) {
      qCritical() << "Notification, QML observation, or resolve mask mismatch" << selection << events.changes << before
                  << schemes.count() << scheme_signals << object->property(mode == "quick" ? "observed" : "window")
                  << expected;
      return 7;
    }
  }
  const auto stable = colors(QGuiApplication::palette());
  const int count = events.changes;
  for (const auto& bytes : {
           QByteArray("version = ["),
           document("unsupported", "blue"),
           document("holonight-mocha", "violet") + "\n# equivalent replacement\n",
       }) {
    if (!replace(path, bytes)) {
      return 8;
    }
    QTest::qWait(400);  // Observe absence of further notifications.
    if (colors(QGuiApplication::palette()) != stable || events.changes != count) {
      return 9;
    }
  }
  // Recover after rejected documents, then leave a replacement pending during teardown.
  replace(path, document("holonight-light", "blue"));
  if (!QTest::qWaitFor([&] { return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Light; }, 5000)) {
    return 10;
  }
  replace(path, document("holonight-dark", "blue"));
  return 0;
}
