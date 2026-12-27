// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once
#include "qml_smoke_support.h"

#include <QQuickWindow>

namespace RenderingMatrix {
inline bool matchingPixels(const QImage& image, const QImage& reference, bool threaded, int max_differences = 64) {
  if (image == reference) {
    return true;
  }
  if (!threaded || image.size() != reference.size()) {
    return false;
  }
  // Mesa can round a few antialiased corner samples differently across batches.
  int differences = 0;
  for (int line = 0; line < image.height(); ++line) {
    for (int column = 0; column < image.width(); ++column) {
      const auto actual = image.pixel(column, line);
      const auto expected = reference.pixel(column, line);
      if (actual == expected) {
        continue;
      }
      ++differences;
      if (differences > max_differences || qAlpha(actual) != qAlpha(expected) ||
          std::abs(qRed(actual) - qRed(expected)) > 1 || std::abs(qGreen(actual) - qGreen(expected)) > 1 ||
          std::abs(qBlue(actual) - qBlue(expected)) > 1) {
        return false;
      }
    }
  }
  return true;
}

template <typename Check>
void run(Check check) {
  // Keep glyph rasterization independent of scene graph batching on threaded OpenGL.
  const auto text = QQuickWindow::textRenderType();
  if (qEnvironmentVariable("QT_QUICK_BACKEND") == "rhi") {
    QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
  }
  const auto direction = QGuiApplication::layoutDirection();
  const auto font = QGuiApplication::font();
  const auto restore = qScopeGuard([&] {
    QQuickWindow::setTextRenderType(text);
    QGuiApplication::setLayoutDirection(direction);
    QGuiApplication::setFont(font);
  });
  SmokeSupport::EnvGuard guard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir temp;
  ASSERT_TRUE(temp.isValid());
  for (const auto* scheme : {"holonight-dark", "holonight-light", "holonight-frost"}) {
    SCOPED_TRACE(scheme);
    for (int size : {10, 16}) {
      SCOPED_TRACE(size);
      const auto path = temp.filePath(QStringLiteral("%1-%2.toml").arg(scheme).arg(size));
      qputenv("HOLONIGHT_APPEARANCE_FILE", path.toUtf8());
      SmokeSupport::writeAppearance(path, scheme, "blue", "Inter", size);
      QGuiApplication::setFont(QFont("Inter", size));
      for (auto layout : {Qt::LeftToRight, Qt::RightToLeft}) {
        SCOPED_TRACE(layout);
        QGuiApplication::setLayoutDirection(layout);
        ASSERT_NO_FATAL_FAILURE(check());
      }
    }
  }
}
}  // namespace RenderingMatrix
