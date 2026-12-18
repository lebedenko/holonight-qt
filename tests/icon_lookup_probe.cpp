// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "iconthemeresolver.h"

#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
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

struct Request {
  QString name;
  QSize size;
  qreal dpr;
};

QList<Request> readRequests() {
  QList<Request> requests;
  QTextStream input(stdin);
  while (!input.atEnd()) {
    const auto fields = input.readLine().split(QLatin1Char('\t'));
    if (fields.size() != 3 && fields.size() != 4) {
      qFatal("Expected name, width, optional height and DPR separated by tabs");
    }
    bool width_ok = false;
    bool height_ok = true;
    bool dpr_ok = false;
    const int width = fields[1].toInt(&width_ok);
    const int height = fields.size() == 4 ? fields[2].toInt(&height_ok) : width;
    const qreal dpr = fields.last().toDouble(&dpr_ok);
    if (!width_ok || !height_ok || !dpr_ok || width <= 0 || height <= 0 || !(dpr > 0)) {
      qFatal("Invalid size or DPR in replay request");
    }
    requests.append({.name = fields[0], .size = QSize{width, height}, .dpr = dpr});
  }
  return requests;
}

void replayInstalled(const QString& theme) {
  QIcon::setThemeSearchPaths({QStringLiteral("/usr/share/icons")});
  QIcon::setFallbackSearchPaths({QStringLiteral("/usr/share/pixmaps")});
  QIcon::setFallbackThemeName(QStringLiteral("Papirus-Dark"));
  QIcon::setThemeName(theme);
  const auto context = IconThemeResolver::themeContext();
  QTextStream output(stdout);
  for (const auto& request : readRequests()) {
    output << IconThemeResolver::resolveAsset(request.name, request.size, request.dpr, context).path << '\n';
  }
}

void writeContext() {
  const auto context = IconThemeResolver::themeContext();
  const QJsonObject document{
      {QStringLiteral("themes"), QJsonArray::fromStringList(context.themes)},
      {QStringLiteral("roots"), QJsonArray::fromStringList(context.roots)},
      {QStringLiteral("fallback_paths"), QJsonArray::fromStringList(context.fallback_paths)},
  };
  QTextStream(stdout) << QJsonDocument(document).toJson(QJsonDocument::Compact) << Qt::endl;
}

void timedReplay(const QString& context_path, bool first_only) {
  QFile config{context_path};
  if (!config.open(QIODevice::ReadOnly)) {
    qFatal("Could not open replay context");
  }
  const auto document = QJsonDocument::fromJson(config.readAll()).object();
  const auto list = [&](const QString& key) {
    if (!document.value(key).isArray()) {
      qFatal("Expected a replay context array for %s", qPrintable(key));
    }
    QStringList values;
    for (const auto& value : document.value(key).toArray()) {
      if (!value.isString()) {
        qFatal("Expected a string in replay context array");
      }
      values.append(value.toString());
    }
    return values;
  };
  const IconThemeContext context{
      .themes = list(QStringLiteral("themes")),
      .roots = list(QStringLiteral("roots")),
      .fallback_paths = list(QStringLiteral("fallback_paths")),
  };
  const auto requests = readRequests();
  if (requests.isEmpty()) {
    qFatal("Empty replay workload");
  }
  const qsizetype count = first_only ? 1 : requests.size();
  QStringList paths;
  paths.resize(count);
  const auto run = [&] {
    QElapsedTimer timer;
    timer.start();
    for (qsizetype i = 0; i < count; ++i) {
      const auto& [name, size, dpr] = requests[i];
      paths[i] = IconThemeResolver::resolveAsset(name, size, dpr, context).path;
    }
    return timer.nsecsElapsed();
  };
  const auto first_ns = run();
  const auto first_paths = paths;
  const auto warm_ns = first_only ? 0 : run();
  if (paths != first_paths) {
    qFatal("Selections changed during warm replay");
  }
  const QJsonObject result{
      {QStringLiteral("first_ns"), first_ns},
      {QStringLiteral("warm_ns"), warm_ns},
      {QStringLiteral("paths"), QJsonArray::fromStringList(paths)},
  };
  QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Compact) << Qt::endl;
}

}  // namespace

int main(int argc, char** argv) {
  const QGuiApplication app(argc, argv);
  const auto args = QGuiApplication::arguments();
  if (args.size() == 2 && args[1] == QStringLiteral("--context")) {
    writeContext();
  } else if (args.size() == 3 && (args[1] == QStringLiteral("--replay") || args[1] == QStringLiteral("--first"))) {
    timedReplay(args[2], args[1] == QStringLiteral("--first"));
  } else if (args.size() == 3 && args[1] == QStringLiteral("--installed")) {
    replayInstalled(args[2]);
  } else if (args.size() == 4 && args[1] == QStringLiteral("--fixture") &&
             (args[3] == QStringLiteral("1") || args[3] == QStringLiteral("32"))) {
    measureFixture(args[2], args[3].toInt());
  } else {
    qFatal(
        "Usage: icon_lookup_probe --fixture ROOT {1|32} or --context or --{installed,replay,first} THEME_OR_CONTEXT < "
        "requests.tsv");
  }
}
