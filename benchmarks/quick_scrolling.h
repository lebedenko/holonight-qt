// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
#pragma once

#include "presentation.h"

#include <QFontInfo>
#include <QJSValue>
#include <QJsonArray>
#include <QQuickWindow>
#include <QTest>

#include <private/qquickitem_p.h>

namespace Scrolling {
inline void observe(QQuickWindow* view, Presentation::Probe* probe) {
  // Both synchronization signals block the GUI. After synchronization only
  // the render thread accesses rendering, up to the queued swap notification.
  auto stamp = [view, probe](auto signal, auto field, bool sync) {
    QObject::connect(
        view, signal, view,
        [probe, field, sync] {
          if (auto* step = sync ? probe->pending : probe->rendering) step->*field = Presentation::now();
        },
        Qt::DirectConnection);
  };
  using Step = Presentation::Step;
  stamp(&QQuickWindow::beforeSynchronizing, &Step::syncStart, true);
  stamp(&QQuickWindow::afterSynchronizing, &Step::syncEnd, true);
  stamp(&QQuickWindow::beforeRendering, &Step::renderStart, false);
  stamp(&QQuickWindow::afterRendering, &Step::renderEnd, false);
}

inline void describe(QQuickItem* list, QJsonObject& result) {
  auto* row = list->property("currentItem").value<QQuickItem*>();
  if (!row) qFatal("No current Navigation delegate");
  QFontInfo font(row->property("font").value<QFont>());
  result["family"] = font.family();
  result["points"] = font.pointSizeF();
  result["delegate"] = row->height();
  for (auto key : {"width", "height", "contentHeight", "count", "reuseItems", "cacheBuffer"})
    result[QStringLiteral("list_") + key] = QJsonValue::fromVariant(list->property(key));
}

inline QJsonObject snapshot(QQuickItem* list) {
  QJsonArray visible;
  QJsonArray instantiated;
  const double top = list->property("contentY").toDouble();
  auto* content = list->property("contentItem").value<QQuickItem*>();
  for (auto* row : content->childItems()) {
    if (!row->property("serial").isValid() || row->property("inPool").toBool()) continue;
    const int index = row->property("index").toInt();
    instantiated.append(index);
    if (row->y() < top + list->height() && row->y() + row->height() > top) {
      visible.append(index);
      if (row->property("text") != row->property("modelData") ||
          row->property("highlighted").toBool() != (index == list->property("currentIndex").toInt()))
        qFatal("Wrong Navigation delegate state");
    }
  }
  auto events = list->property("events").value<QJSValue>();
  auto records = QJsonArray::fromVariantList(events.toVariant().toList());
  events.setProperty("length", 0);
  return {{"visible", visible}, {"instantiated", instantiated}, {"events", records}};
}

// Offscreen correctness runs only. Keep captures and synthetic interaction
// outside both the measured loop and the Wayland feedback drain.
inline QJsonArray check(QQuickItem* list, double range, const QString& path, bool stress) {
  auto* window = list->window();
  auto* content = list->property("contentItem").value<QQuickItem*>();
  auto* bar = list->findChild<QQuickItem*>("observedBar");
  if (!bar || !bar->isVisible()) qFatal("Missing Navigation scrollbar");
  const double origin = list->property("originY").toDouble();
  auto move = [&](double offset) {
    list->setProperty("contentY", origin + offset);
    QMetaObject::invokeMethod(list, "forceLayout");
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
  };
  QJsonArray cycles;
  if (stress) {
    for (int cycle = 0; cycle < 100; ++cycle) {
      for (int i = 1; i <= 40; ++i) move(range * (20 - qAbs(20 - i % 40)) / 20);
      QTest::qWait(30);
      cycles.append(snapshot(list));
    }
  }
  for (int i : {0, 1, 2}) {
    move(i * range / 2);
    QTest::qWait(200);
    const double position = bar->property("position").toDouble();
    if (qAbs(position - i * range / 2 / (range + list->height())) > 0.001) qFatal("Scrollbar position");
    auto image = window->grabWindow();
    const auto rect = list->mapRectToScene(list->boundingRect());
    // The offscreen software backend may return an untagged physical image.
    const auto dpr = double(image.width()) / window->width();
    if (!image.copy(QRectF(rect.topLeft() * dpr, rect.size() * dpr).toAlignedRect())
             .save(path + QString::number(i) + ".png"))
      qFatal("Navigation capture failed");
  }
  for (auto* row : content->childItems()) {
    if (!row->property("serial").isValid() || row->property("inPool").toBool() || row->property("index").toInt() != 19)
      continue;
    QTest::mouseClick(window, Qt::LeftButton, {}, row->mapToScene(row->boundingRect().center()).toPoint());
    break;
  }
  auto selected = [list](int index) {
    auto* current = list->property("currentItem").value<QQuickItem*>();
    return list->property("currentIndex").toInt() == index && current && current->property("highlighted").toBool() &&
           current->property("index").toInt() == index && current->property("text") == current->property("modelData");
  };
  if (!selected(19)) qFatal("Navigation pointer selection");
  list->forceActiveFocus();
  QTest::keyClick(window, Qt::Key_Down);
  if (!selected(20)) qFatal("Navigation keyboard selection");
  return cycles;
}
}  // namespace Scrolling
