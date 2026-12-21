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

int main(int argc, char** argv) {
  QElapsedTimer timer;
  timer.start();
#ifdef QT_WIDGETS_LIB
  QApplication app(argc, argv);
#else
  QGuiApplication app(argc, argv);
#endif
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
  std::cin.get();
}
