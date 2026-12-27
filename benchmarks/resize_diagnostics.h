// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
#pragma once

#include <QJsonObject>
#include <QMetaProperty>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QtQuick/private/qquickitem_p.h>

#include <map>
#include <memory>

namespace QuickResize {
// Only constructed in separate diagnostic processes. Geometry notifications
// are observable effects of layout, not a count of internal layout passes.
class Diagnostics final : public QObject {
 public:
  explicit Diagnostics(QQuickWindow* window) : window_(window) {
    observe(window->contentItem());
    initial_ = objects();
    peak_ = initial_;
  }

  void requested() {
    for (const auto& item : items_) {
      if (item && QQuickItemPrivate::get(item)->polishScheduled) ++polish_;
    }
  }

  void settled(int step) {
    peak_ = qMax(peak_, objects());
    const auto prefix = qEnvironmentVariable("RESIZE_CAPTURE");
    if (!prefix.isEmpty() && (step == 10 || step == 20 || step == 40)) {
      if (!window_->grabWindow().save(prefix + QString::number(step) + ".png")) qFatal("Resize capture failed");
    }
  }

  QJsonObject report() const {
    QJsonObject counts{{"initial", initial_}, {"peak", peak_}, {"final", objects()}, {"pendingPolish", polish_},
                       {"loads", 0},          {"unloads", 0},  {"wrapped", 0},       {"layoutGeometry", 0},
                       {"hiddenGeometry", 0}};
    for (const auto& [key, spy] : counters_) counts[key] = counts[key].toInteger() + spy->size();
    for (const auto& item : items_) {
      if (item && item->property("lineCount").toInt() > 1) counts["wrapped"] = counts["wrapped"].toInt() + 1;
    }
    return counts;
  }

 private:
  qsizetype objects() const { return window_->findChildren<QObject*>().size(); }
  void observe(QQuickItem* item) {
    items_.append(item);
    auto watch = [&](const QString& key, const QMetaMethod& signal) {
      auto spy = std::make_unique<QSignalSpy>(item, signal);
      if (!spy->isValid()) qFatal("Invalid resize counter");
      counters_.emplace(key, std::move(spy));
    };
    const auto* meta = item->metaObject();
    for (const auto* name :
         {"width", "height", "implicitWidth", "implicitHeight", "lineCount", "pathData", "resolvedShape"}) {
      const int index = meta->indexOfProperty(name);
      if (index < 0 || !meta->property(index).hasNotifySignal()) continue;
      const auto signal = meta->property(index).notifySignal();
      watch(name, signal);
      if (qstrcmp(name, "width") && qstrcmp(name, "height")) continue;
      if (item->inherits("QQuickLayout")) watch("layoutGeometry", signal);
      if (!item->isVisible()) watch("hiddenGeometry", signal);
    }
    if (item->inherits("QQuickLoader")) {
      watch("loads", meta->method(meta->indexOfSignal("loaded()")));
      if (auto* loaded = item->property("item").value<QObject*>())
        counters_.emplace("unloads", std::make_unique<QSignalSpy>(loaded, &QObject::destroyed));
    }
    for (auto* child : item->childItems()) observe(child);
  }
  QQuickWindow* window_;
  QList<QPointer<QQuickItem>> items_;
  std::multimap<QString, std::unique_ptr<QSignalSpy>> counters_;
  qsizetype initial_ = 0;
  qsizetype peak_ = 0;
  int polish_ = 0;
};
}  // namespace QuickResize
