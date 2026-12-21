// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "appearance_runtime.h"


#include <QCoreApplication>
#include <QHash>
#include <QPointer>
#include <QThread>

#include <holonight/config/config.h>

namespace Holonight {
namespace {
class Runtime final : public QObject {
 public:
  using QObject::QObject;
  QHash<QString, AppearanceReader*> readers;
};

AppearanceReader* lookupReader(bool create) {
  auto* app = QCoreApplication::instance();
  if (app == nullptr || QCoreApplication::closingDown() || app->thread() != QThread::currentThread()) {
    return nullptr;
  }
  static QPointer<Runtime> runtime;
  if (!runtime && !create) {
    return nullptr;
  }
  if (!runtime) {
    runtime = new Runtime(app);
  }
  const auto resolved = HoloNight::Config::resolveAppearancePath();
  const QString path = resolved ? QString::fromStdString(resolved.value->string()) : QString{};
  if (auto* reader = runtime->readers.value(path)) {
    return reader;
  }
  if (!create) {
    return nullptr;
  }
  auto* reader = new AppearanceReader(path, runtime);
  runtime->readers.insert(path, reader);
  return reader;
}

}  // namespace

AppearanceReader* sharedAppearanceReader() { return lookupReader(true); }

ResolvedAppearance bootstrapAppearance() {
  if (auto* reader = lookupReader(false)) {
    return reader->appearance();
  }
  const auto path = HoloNight::Config::resolveAppearancePath();
  if (path) {
    const auto document = HoloNight::Config::load(*path.value);
    if (document) {
      if (auto resolved = resolveAppearance(document.value->appearance)) {
        return *resolved.value;
      }
    }
  }
  return *resolveAppearance(HoloNight::Config::defaults()).value;
}
}  // namespace Holonight
