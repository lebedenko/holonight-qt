// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include "hnseparatoralignment.h"
#include "holonight/metrics.h"
#include "holonight/palette.h"
#include "palette_p.h"
#include "themeresolver.h"

#include <QByteArray>
#include <QColor>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QIcon>
#include <QImage>
#include <QMetaObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QString>
#include <QTemporaryDir>
#include <QTest>
#include <QUrlQuery>
#include <QVariant>

#include <array>
#include <cmath>
#include <filesystem>
#include <gtest/gtest.h>
#include <holonight/config/config.h>
#include <limits>
#include <memory>
#include <vector>

namespace SmokeSupport {

inline void writeAppearance(const QString& path, const char* scheme = "holonight-dark", const char* accent = "blue",
                            const char* ui_family = "Inter", int ui_size = 12,
                            HoloNight::Config::ShapeStyle shape_style = HoloNight::Config::ShapeStyle::Inherit,
                            double shape_scale = 1.0) {
  HoloNight::Config::Appearance appearance = HoloNight::Config::defaults();
  appearance.theme.scheme = scheme;
  appearance.theme.accent = accent;
  appearance.typography.ui_family = ui_family;
  appearance.typography.ui_size = ui_size;
  appearance.shape.style = shape_style;
  appearance.shape.scale = shape_scale;
  ASSERT_TRUE(HoloNight::Config::writeAtomically(appearance, std::filesystem::path{path.toStdString()}));
}

inline Holonight::ColorTokens canonicalDefaultTokens() {
  return Holonight::ThemeResolver::resolve(*Holonight::resolveAppearance(HoloNight::Config::defaults()).value);
}

class EnvGuard {
 public:
  explicit EnvGuard(const char* name) : name_{name}, had_value_{qEnvironmentVariableIsSet(name)} {
    if (had_value_) {
      old_value_ = qgetenv(name);
    }
  }
  EnvGuard(const EnvGuard&) = delete;
  EnvGuard& operator=(const EnvGuard&) = delete;
  EnvGuard(EnvGuard&&) = delete;
  EnvGuard& operator=(EnvGuard&&) = delete;

  ~EnvGuard() {
    if (had_value_) {
      qputenv(name_, old_value_);
    } else {
      qunsetenv(name_);
    }
  }

 private:
  const char* name_;
  bool had_value_;
  QByteArray old_value_;
};

inline void writeFile(const QString& path, const QByteArray& contents) {
  QFile file = QFile{path};
  const bool opened = file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text);
  ASSERT_TRUE(opened);
  ASSERT_EQ(file.write(contents), contents.size());
}

inline bool waitForPropertyColor(QObject* object, const char* propertyName, const QColor& expected) {
  QElapsedTimer timer;
  timer.start();
  while (timer.elapsed() < 2000) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    if (object->property(propertyName).value<QColor>() == expected) {
      return true;
    }
  }
  return object->property(propertyName).value<QColor>() == expected;
}

inline bool waitForPropertyInt(QObject* object, const char* propertyName, int expected) {
  QElapsedTimer timer;
  timer.start();
  while (timer.elapsed() < 2000) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    if (object->property(propertyName).toInt() == expected) {
      return true;
    }
  }
  return object->property(propertyName).toInt() == expected;
}

inline void collectColorPickerSwatches(QQuickItem* item, QList<QQuickItem*>& result) {
  for (QQuickItem* child : item->childItems()) {
    if (child->property("index").isValid() && child->property("modelData").canConvert<QColor>()) {
      result.append(child);
    }
    collectColorPickerSwatches(child, result);
  }
}

inline QList<QQuickItem*> colorPickerSwatches(QObject* picker) {
  QList<QQuickItem*> result;
  auto* item = qobject_cast<QQuickItem*>(picker);
  if (item != nullptr) {
    collectColorPickerSwatches(item, result);
  }
  return result;
}

inline QQuickItem* colorPickerSwatchAt(const QList<QQuickItem*>& swatches, int index) {
  for (QQuickItem* swatch : swatches) {
    if (swatch->property("index").toInt() == index) {
      return swatch;
    }
  }
  return nullptr;
}

inline void expectAllSwatchesDisabled(const QList<QQuickItem*>& swatches) {
  for (QQuickItem* swatch : swatches) {
    EXPECT_FALSE(swatch->property("enabled").toBool());
  }
}

}  // namespace SmokeSupport

class QmlSmoke : public ::testing::Test {
 protected:
  void SetUp() override {
    engine_.addImportPath(qEnvironmentVariable("UQC_IMPORT_PATH", QStringLiteral(HOLONIGHT_QML_IMPORT_PATH)));
  }

  // GTest-derived tests intentionally share protected fixture state.
  // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes)
  QQmlEngine engine_;
};

inline void checkComponent(QQmlEngine& engine, const char* qml) {
  QQmlComponent comp = QQmlComponent{&engine};
  comp.setData(qml, QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
}
