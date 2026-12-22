// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include <QIconEngine>

namespace Holonight {

struct ResolvedIcon;

class HnIconEngine final : public QIconEngine {
 public:
  explicit HnIconEngine(QString name);
  // Prefer artwork for this logical extent while rendering at the requested pixel size.
  HnIconEngine(QString name, int logical_extent);
  // Synchronize independent appearance watchers before rendering a new cache generation.
  static void refreshAppearance();
  [[nodiscard]] QIconEngine* clone() const override;
  void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override;
  [[nodiscard]] QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override;
  [[nodiscard]] QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override;
  [[nodiscard]] QString iconName() override;
  [[nodiscard]] bool isNull() override;

 private:
  [[nodiscard]] ResolvedIcon resolve(QSize size, qreal scale) const;
  QString name_;
  int logical_extent_ = 0;
};

}  // namespace Holonight
