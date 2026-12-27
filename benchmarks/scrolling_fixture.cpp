// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char** argv) {
  QGuiApplication app(argc, argv);
  QQmlApplicationEngine engine;
  engine.load(QUrl::fromLocalFile(qEnvironmentVariable("SCROLL_FIXTURE")));
  if (engine.rootObjects().isEmpty()) return 1;
  return app.exec();
}
