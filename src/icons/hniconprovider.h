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
  Q_PROPERTY(bool asynchronousByDefault READ asynchronousByDefault CONSTANT)
  Q_PROPERTY(int themeRevision READ themeRevision NOTIFY themeRevisionChanged)

 public:
  explicit HnIconProvider(QObject* parent = nullptr);
  ~HnIconProvider() override = default;
  Q_DISABLE_COPY_MOVE(HnIconProvider)

  Q_INVOKABLE QString sourceUrl(const QUrl& source, int size, const QColor& color, const QColor& highlight,
                                const QColor& positive, const QColor& neutral, const QColor& negative,
                                int palette_revision = 0, bool semantic = true);

  [[nodiscard]] static bool asynchronousByDefault();
  [[nodiscard]] int themeRevision() const { return theme_revision_; }

  Q_INVOKABLE QString sourceUrlWithOptions(const QUrl& source, int size, const QVariantMap& options);

  Q_INVOKABLE static QString resolve(const QString& name, int size = 24, qreal dpr = 1);
  Q_INVOKABLE static QString resolve(const QStringList& names, int size = 24, qreal dpr = 1);
  Q_INVOKABLE QVariantMap request(const QUrl& source, int size, const QVariantMap& options);
 Q_SIGNALS:
  void resolved(const QString& request, const QString& name);
  void themeRevisionChanged();

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  quint64 next_request_ = 0;
  int theme_revision_ = 0;
  bool theme_change_pending_ = false;
  QString buildSourceUrl(const QUrl& source, int size, qreal dpr, const QColor& color, const QColor& highlight,
                         const QColor& positive, const QColor& neutral, const QColor& negative, int palette_revision,
                         bool semantic, bool asynchronous = false, const QStringList& names = {});
  void ensureProviderRegistered();
};
