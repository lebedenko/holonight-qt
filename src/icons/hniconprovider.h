// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include <QColor>
#include <QObject>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqml.h>

class HnIconProvider : public QObject {
  Q_OBJECT
  QML_SINGLETON
  QML_NAMED_ELEMENT(HnIconProvider)

 public:
  explicit HnIconProvider(QObject* parent = nullptr);
  ~HnIconProvider() override = default;
  Q_DISABLE_COPY_MOVE(HnIconProvider)

  Q_INVOKABLE QString sourceUrl(const QUrl& source, int size, const QColor& color, const QColor& highlight,
                                const QColor& positive, const QColor& neutral, const QColor& negative,
                                int palette_revision = 0, bool semantic = true);

  Q_INVOKABLE QString sourceUrlWithOptions(const QUrl& source, int size, const QVariantMap& options);

 private:
  QString buildSourceUrl(const QUrl& source, int size, qreal dpr, const QColor& color, const QColor& highlight,
                         const QColor& positive, const QColor& neutral, const QColor& negative, int palette_revision,
                         bool semantic);
  void ensureProviderRegistered();
};
