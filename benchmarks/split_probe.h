// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibrary>

#include <iostream>

extern "C" void renderSplitScene(QJsonObject&, const QElapsedTimer&);

inline QJsonValue controlsConfig() {
  QFile file(":/qtquickcontrols2.conf");
  return file.open(QIODevice::ReadOnly) ? QJsonValue(QString::fromUtf8(file.readAll())) : QJsonValue();
}

inline void publish(QJsonObject& result) {
  if (qEnvironmentVariableIsSet("PERF_SPLIT_INSPECT")) result["after"] = controlsConfig();
  if (qEnvironmentVariableIsSet("PERF_DISCOVERY_PLUGIN")) {
    const auto path = qEnvironmentVariable("PERF_DISCOVERY_PLUGIN");
    auto decision = reinterpret_cast<const char* (*)()>(QLibrary::resolve(path, "discoveryDecision"));
    if (!decision) qFatal("Missing discovery decision");
    result["decision"] = decision();
  }
  std::cout << QJsonDocument(result).toJson(QJsonDocument::Compact).constData() << std::endl;
  std::cin.get();
}
