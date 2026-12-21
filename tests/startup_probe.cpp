// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include <QElapsedTimer>
#include <QGuiApplication>
#ifdef QT_WIDGETS_LIB
#include <QApplication>
#endif
#ifdef QT_QUICK_LIB
#include <QQmlComponent>
#include <QQmlEngine>
#endif
#include <iostream>

#ifdef HOLONIGHT_PROFILE
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>
#ifdef QT_QUICK_LIB
void profileScene(QJsonObject& result, QElapsedTimer& timer);
#endif
#endif

int main(int argc, char** argv) {
  QElapsedTimer timer;
  timer.start();
#ifdef QT_WIDGETS_LIB
  QApplication app(argc, argv);
#else
  QGuiApplication app(argc, argv);
#endif
#ifdef HOLONIGHT_PROFILE
  QJsonObject result{{"app_us", timer.nsecsElapsed() / 1000},
                     {"qt", qVersion()},
                     {"hz", app.primaryScreen()->refreshRate()},
                     {"scale", app.devicePixelRatio()},
                     {"platform", app.platformName()}};
#ifdef QT_QUICK_LIB
  profileScene(result, timer);
  return 0;
#endif
  QCoreApplication::processEvents();
  std::cout << QJsonDocument(result).toJson(QJsonDocument::Compact).constData() << std::endl;
#else
#ifdef QT_QUICK_LIB
  QQmlEngine engine;
  QQmlComponent component(&engine);
  component.setData(
      "import QtQuick.Controls; import Holonight.Core; Button { text: HoloniightPalette.primary.toString() }", {});
  std::unique_ptr<QObject> button(component.create());
  if (!button) {
    return 1;
  }
#endif
  QCoreApplication::processEvents();
  std::cout << timer.nsecsElapsed() / 1000 << std::endl;
#endif
  std::cin.get();
}
