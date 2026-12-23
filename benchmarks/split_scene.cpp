// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "split_probe.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtQml/private/qqmlcontextdata_p.h>
#include <QtQml/private/qqmldata_p.h>

#include <iostream>

extern "C" Q_DECL_EXPORT void renderSplitScene(QJsonObject& result, const QElapsedTimer& timer) {
  if (qEnvironmentVariableIsSet("PERF_SPLIT_IMPERATIVE")) QQuickStyle::setStyle("Fusion");
  const auto start = timer.nsecsElapsed();
  QQmlEngine engine;
  const auto ready = timer.nsecsElapsed();
  QQmlComponent component(&engine);
  component.setData(R"(
import QtQuick
import QtQuick.Controls as C
Window {
    width: 800
    height: 600
    C.Button { objectName: "Button"; text: "Run" }
    C.TextField { objectName: "TextField"; y: 80 }
})",
                    {});
  const auto compiled = timer.nsecsElapsed();
  std::unique_ptr<QObject> root(component.create());
  auto* window = qobject_cast<QQuickWindow*>(root.get());
  if (!window) qFatal("%s", qPrintable(component.errorString()));
  const auto created = timer.nsecsElapsed();
  QEventLoop loop;
  QObject::connect(window, &QQuickWindow::frameSwapped, &loop, &QEventLoop::quit);
  window->show();
  loop.exec();
  result["first_frame_us"] = timer.nsecsElapsed() / 1000;
  result["engine_us"] = (ready - start) / 1000;
  result["compile_us"] = (compiled - ready) / 1000;
  result["create_us"] = (created - compiled) / 1000;
  result["backend"] = static_cast<int>(window->rendererInterface()->graphicsApi());
  result["style"] = QQuickStyle::name();
  for (const auto* name : {"Button", "TextField"}) {
    auto* data = QQmlData::get(window->findChild<QObject*>(name));
    result[name] = data->context->url().toString();
  }
  if (qEnvironmentVariableIsSet("PERF_SPLIT_INSPECT"))
    result["imports"] = QJsonArray::fromStringList(engine.importPathList());
  // Keep the live engine and window mapped during the driver's /proc snapshot.
  if (result.contains("load_start_us"))
    result["late_us"] = result["first_frame_us"].toInteger() - result.take("load_start_us").toInteger();
  publish(result);
}
