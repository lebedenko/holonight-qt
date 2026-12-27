// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
#pragma once

#include "resize_diagnostics.h"

#include <QElapsedTimer>
#include <QEventLoop>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QThread>
#include <QTimer>

#include <ctime>

namespace QuickResize {
inline double cpuMs() {
  timespec stamp{};
  clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &stamp);
  return stamp.tv_sec * 1000.0 + stamp.tv_nsec / 1e6;
}

// Both probes require the software basic render loop. Only accept a swap
// following synchronization of the outstanding request on the GUI thread.
inline void measure(QQuickWindow* window, QJsonObject& result, QQuickItem* panel = nullptr) {
  std::unique_ptr<Diagnostics> diagnostics;
  if (qEnvironmentVariableIsSet("RESIZE_DIAGNOSTICS")) diagnostics = std::make_unique<Diagnostics>(window);
  QEventLoop loop;
  QTimer deadline;
  deadline.setSingleShot(true);
  QObject::connect(&deadline, &QTimer::timeout, &loop, [] { qFatal("Resize frame timeout"); });
  auto* screen = window->screen();
  const auto hz = screen->refreshRate();
  const auto scale = window->devicePixelRatio();
  QObject::connect(window, &QWindow::screenChanged, &loop, [] { qFatal("Resize screen changed"); });
  QElapsedTimer timer;
  timer.start();
  auto now = [&] { return timer.nsecsElapsed() / 1e6; };
  QSize target;
  int width = 0;
  bool synced = false;
  double swapped = 0;
  auto matches = [&] {
    return window->size() == target && window->contentItem()->size() == QSizeF(target) &&
           (!panel || panel->width() == width);
  };
  QObject::connect(
      window, &QQuickWindow::afterSynchronizing, &loop,
      [&] {
        if (!QThread::isMainThread()) qFatal("Expected basic render loop");
        synced = matches();
      },
      Qt::DirectConnection);
  QObject::connect(window, &QQuickWindow::frameSwapped, &loop, [&] {
    if (!synced || swapped || !matches()) return;
    swapped = now();
    loop.quit();
  });
  QJsonArray steps;
  double start = 0;
  double cpu = 0;
  for (int i = -40; i <= 120; ++i) {
    const int distance = 20 - qAbs(20 - (i + 40) % 40);
    target = panel ? QSize(800, 600) : QSize(1000 - 10 * distance, 660 - 4 * distance);
    width = panel ? 760 - 20 * distance : target.width();
    synced = false;
    const auto previous = swapped;
    swapped = 0;
    deadline.start(3000);
    const auto request = now();
    if (panel)
      panel->setWidth(width);
    else
      window->resize(target);
    const auto call = now() - request;
    if (diagnostics) diagnostics->requested();
    window->update();
    if (!swapped) loop.exec();
    deadline.stop();
    if (!matches() || window->screen() != screen || screen->refreshRate() != hz || window->devicePixelRatio() != scale)
      qFatal("Resize geometry or display changed");
    if (diagnostics) diagnostics->settled(i);
    if (i == 0) {
      cpu = cpuMs();
      start = swapped;
    }
    if (i > 0)
      steps.append(QJsonObject{{"width", width},
                               {"height", target.height()},
                               {"call", call},
                               {"latency", swapped - request},
                               {"interval", swapped - previous}});
  }
  if (diagnostics) result["diagnostics"] = diagnostics->report();
  result["cpu_ms"] = cpuMs() - cpu;
  result["elapsed_ms"] = swapped - start;
  result["steps"] = steps;
  result["hz"] = hz;
  result["dpr"] = scale;
  result["screen"] = screen->name();
  result["platform"] = QGuiApplication::platformName();
  result["renderer"] =
      window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software ? "software" : "other";
}
}  // namespace QuickResize
