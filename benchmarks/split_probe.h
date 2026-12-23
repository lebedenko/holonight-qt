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
  const auto readDecision = [] {
    const auto path = qEnvironmentVariable("PERF_DISCOVERY_PLUGIN");
    auto decision = reinterpret_cast<const char* (*)()>(QLibrary::resolve(path, "discoveryDecision"));
    if (!decision) qFatal("Missing discovery decision");
    return decision();
  };
  const bool matched = qEnvironmentVariableIsSet("PERF_MATCHED");
  if (!matched && qEnvironmentVariableIsSet("PERF_DISCOVERY_PLUGIN")) {
    result["decision"] = readDecision();
  }
  std::cout << QJsonDocument(result).toJson(QJsonDocument::Compact).constData() << std::endl;
  // Only resolve the symbol on request after the driver has sampled /proc.
  if (std::cin.get() == 'd' && matched) std::cout << readDecision() << std::endl;
}
