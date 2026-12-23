// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

#include <iostream>

extern "C" void renderSplitScene(QJsonObject&, const QElapsedTimer&);

inline QJsonValue controlsConfig() {
  QFile file(":/qtquickcontrols2.conf");
  return file.open(QIODevice::ReadOnly) ? QJsonValue(QString::fromUtf8(file.readAll())) : QJsonValue();
}

inline void publish(QJsonObject& result) {
  if (qEnvironmentVariableIsSet("PERF_SPLIT_INSPECT")) result["after"] = controlsConfig();
  std::cout << QJsonDocument(result).toJson(QJsonDocument::Compact).constData() << std::endl;
  std::cin.get();
}
