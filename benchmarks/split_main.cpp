// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "split_probe.h"

#include <QGuiApplication>
#include <QLibrary>
#include <QResource>
#include <QScreen>
#ifdef QT_WIDGETS_LIB
#include <QApplication>
#endif

#ifdef Q_OS_LINUX
#include <sched.h>
#include <sys/resource.h>

namespace {
QJsonObject scheduling() {
  rusage usage{};
  timespec time{};
  const int cpu = sched_getcpu();
  if (cpu < 0 || clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time) || getrusage(RUSAGE_THREAD, &usage))
    qFatal("Cannot sample construction thread");
  return {{"cpu", cpu},
          {"thread_ns", qint64(time.tv_sec) * 1000000000 + time.tv_nsec},
          {"voluntary", qint64(usage.ru_nvcsw)},
          {"involuntary", qint64(usage.ru_nivcsw)},
          {"policy", sched_getscheduler(0)}};
}
}  // namespace
#endif

int main(int argc, char** argv) {
  const auto resource = qEnvironmentVariable("PERF_SPLIT_RESOURCE");
  if (!resource.isEmpty() && !QResource::registerResource(resource)) qFatal("Invalid application resource");
  if (qEnvironmentVariableIsSet("PERF_PLUGIN_APPLICATION")) QCoreApplication::setAttribute(Qt::AA_PluginApplication);
#ifdef Q_OS_LINUX
  const bool diagnose = argc == 2 && qstrcmp(argv[1], "--scheduling") == 0;
  const auto before = diagnose ? scheduling() : QJsonObject{};
#endif
  QElapsedTimer timer;
  timer.start();
#ifdef QT_WIDGETS_LIB
  QApplication app(argc, argv);
#else
  QGuiApplication app(argc, argv);
#endif
  QJsonObject result{{"app_us", timer.nsecsElapsed() / 1000}, {"platform", app.platformName()}, {"qt", qVersion()}};
#ifdef Q_OS_LINUX
  if (diagnose) {
    result["schedule_end"] = scheduling();
    result["schedule_start"] = before;
  }
#endif
  result["hz"] = app.primaryScreen()->refreshRate();
  result["scale"] = app.devicePixelRatio();
  if (qEnvironmentVariableIsSet("PERF_SPLIT_INSPECT")) result["before"] = controlsConfig();
#ifdef PROFILE_LATE
  if (qEnvironmentVariableIsSet("PERF_SPLIT_INSPECT")) {
    std::cout << "before" << std::endl;
    std::cin.get();
  }
  if (qEnvironmentVariableIsSet("PERF_LATE_RESOURCE") &&
      !QResource::registerResource(qEnvironmentVariable("PERF_LATE_RESOURCE")))
    qFatal("Invalid late application resource");
  // Some launchers restore their environment after application construction.
  if (qEnvironmentVariableIsSet("PERF_RESTORE_STYLE")) qunsetenv("QT_QUICK_CONTROLS_STYLE");
  const auto start = timer.nsecsElapsed();
  QLibrary module(app.applicationDirPath() + "/libsplit_scene.so");
  module.setLoadHints(QLibrary::PreventUnloadHint);
  auto render = reinterpret_cast<decltype(&renderSplitScene)>(module.resolve("renderSplitScene"));
  if (!render) qFatal("%s", qPrintable(module.errorString()));
  result["load_us"] = (timer.nsecsElapsed() - start) / 1000;
  result["load_start_us"] = start / 1000;
  render(result, timer);
#elif defined(PROFILE_IMMEDIATE)
  renderSplitScene(result, timer);
#else
  app.processEvents();
  publish(result);
#endif
}
