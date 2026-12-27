// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

#include <cstdio>
#include <memory>
#include <vector>

namespace {
// Change only the fallback name immediately after a provider poll. The
// next frame with the newly resolved name includes asynchronous image work.
int refresh(QGuiApplication& app, QObject* root) {
  auto* window = qobject_cast<QQuickWindow*>(root);
  auto* provider = root->property("provider").value<QObject*>();
  auto* timer = provider ? provider->findChild<QTimer*>() : nullptr;
  if (!window || !timer || timer->interval() != 200) return 2;
  QObject scope;
  QElapsedTimer elapsed;
  QObject::connect(timer, &QTimer::timeout, &scope, [&] {
    if (!elapsed.isValid() && root->property("selected").toString() == "fixture-0") {
      elapsed.start();
      QIcon::setFallbackThemeName("Late");
    }
  });
  QObject::connect(
      window, &QQuickWindow::frameSwapped, &scope,
      [&] {
        if (elapsed.isValid() && root->property("selected").toString() == "late") {
          printf("%.3f\n", static_cast<double>(elapsed.nsecsElapsed()) / 1e6);
          app.exit(0);
        }
      },
      Qt::QueuedConnection);
  QTimer::singleShot(5000, &scope, [&] { app.exit(3); });
  return app.exec();
}
}  // namespace

int main(int argc, char** argv) {
  QGuiApplication app(argc, argv);
  QIcon::setThemeSearchPaths({qEnvironmentVariable("IDLE_THEME_ROOT")});
  QIcon::setThemeName("Fixture");
  std::vector<std::unique_ptr<QQmlApplicationEngine>> engines;
  const int count = qEnvironmentVariableIntValue("IDLE_ENGINES");
  if (count < 1) return 1;
  for (int i = 0; i < count; ++i) {
    auto& engine = engines.emplace_back(std::make_unique<QQmlApplicationEngine>());
    engine->load(QUrl::fromLocalFile(qEnvironmentVariable("IDLE_PAGE")));
    if (engine->rootObjects().isEmpty()) return 1;
  }
  if (qEnvironmentVariableIsSet("IDLE_REFRESH")) return refresh(app, engines.front()->rootObjects().first());
  return app.exec();
}
