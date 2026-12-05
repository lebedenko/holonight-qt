// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "iconthemeresolver.h"

#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QTextStream>

#include <cstdio>

namespace {

using Holonight::IconThemeContext;
using Holonight::IconThemeResolver;

constexpr int kSelections = 128;
constexpr int kDirectories = 4;

QString iconName(int number) { return QStringLiteral("icon%1").arg(number); }

QString iconPath(int number) {
  return QStringLiteral("/main/%1/%2.svg").arg(number % kDirectories).arg(iconName(number));
}

void lookup(const IconThemeContext& context, const QString& name, const QString& expected, int size = 24,
            qreal dpr = 1) {
  if (IconThemeResolver::resolveAsset(name, QSize{size, size}, dpr, context).path != expected) {
    qFatal("Unexpected path for %s", qPrintable(name));
  }
}

template <typename Work>
void measure(const char* phase, int requests, Work work) {
  QTextStream output(stdout);
  output << "BEGIN " << phase << Qt::endl;
  QElapsedTimer timer;
  timer.start();
  work();
  const double milliseconds = static_cast<double>(timer.nsecsElapsed()) / 1e6;
  output.setRealNumberNotation(QTextStream::FixedNotation);
  output.setRealNumberPrecision(3);
  output << "END " << phase << ' ' << requests << ' ' << milliseconds << Qt::endl;
}

void measureFixture(const QString& root, int added) {
  const IconThemeContext main{.themes = {QStringLiteral("main")}, .roots = {root}, .fallback_paths = {}};
  const IconThemeContext control{.themes = {QStringLiteral("control")}, .roots = {root}, .fallback_paths = {}};
  const auto one = [&](int number, int size = 24, qreal dpr = 1) {
    lookup(main, iconName(number), root + iconPath(number), size, dpr);
  };
  const auto unrelated = [&] {
    lookup(control, QStringLiteral("control"), root + QStringLiteral("/control/0/control.svg"));
  };
  const auto all = [&] {
    for (int number = 0; number < kSelections; ++number) {
      one(number);
    }
  };

  measure("cold", 1, [&] { one(0); });
  measure("new-name", 1, [&] { one(1); });
  measure("new-size", 1, [&] { one(0, 32); });
  measure("new-dpr", 1, [&] { one(0, 24, 1.5); });
  measure("warm-variants", 4, [&] {
    one(0);
    one(1);
    one(0, 32);
    one(0, 24, 1.5);
  });
  measure("prime", kSelections + 1, [&] {
    all();
    unrelated();
  });
  measure("warm", kSelections, all);

  for (int number = kSelections; number < kSelections + added; ++number) {
    QFile file{root + iconPath(number)};
    if (!file.open(QIODevice::WriteOnly) || file.write("added") != 5) {
      qFatal("Could not add %s", qPrintable(file.fileName()));
    }
  }

  measure("first-replay", kSelections, all);
  measure("control", 1, unrelated);
  measure("second-replay", kSelections, all);
  measure("added", added, [&] {
    for (int number = kSelections; number < kSelections + added; ++number) {
      one(number);
    }
  });
}

void replayInstalled(const QString& theme) {
  QIcon::setThemeSearchPaths({QStringLiteral("/usr/share/icons")});
  QIcon::setFallbackSearchPaths({QStringLiteral("/usr/share/pixmaps")});
  QIcon::setFallbackThemeName(QStringLiteral("Papirus-Dark"));
  QIcon::setThemeName(theme);
  const auto context = IconThemeResolver::themeContext();
  QTextStream input(stdin);
  QTextStream output(stdout);
  while (!input.atEnd()) {
    const auto fields = input.readLine().split(QLatin1Char('\t'));
    if (fields.size() != 3) {
      qFatal("Expected name, size and DPR separated by tabs");
    }
    bool size_ok = false;
    bool dpr_ok = false;
    const int size = fields[1].toInt(&size_ok);
    const qreal dpr = fields[2].toDouble(&dpr_ok);
    if (!size_ok || !dpr_ok || size <= 0 || dpr <= 0) {
      qFatal("Invalid size or DPR in replay request");
    }
    output << IconThemeResolver::resolveAsset(fields[0], QSize{size, size}, dpr, context).path << '\n';
  }
}

}  // namespace

int main(int argc, char** argv) {
  const QGuiApplication app(argc, argv);
  const auto args = QGuiApplication::arguments();
  if (args.size() == 3 && args[1] == QStringLiteral("--installed")) {
    replayInstalled(args[2]);
  } else if (args.size() == 4 && args[1] == QStringLiteral("--fixture") &&
             (args[3] == QStringLiteral("1") || args[3] == QStringLiteral("32"))) {
    measureFixture(args[2], args[3].toInt());
  } else {
    qFatal("Usage: icon_lookup_probe --fixture ROOT {1|32} or --installed THEME < requests.tsv");
  }
}
