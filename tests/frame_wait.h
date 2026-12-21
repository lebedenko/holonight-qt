// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include <QQuickWindow>
#include <QSignalSpy>

inline bool waitForFrame(QQuickWindow* window) {
  QSignalSpy frames(window, &QQuickWindow::frameSwapped);
  window->update();
  return !frames.isEmpty() || frames.wait(1000);
}
