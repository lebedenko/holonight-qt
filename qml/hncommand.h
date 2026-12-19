// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
#pragma once
#include <QAbstractListModel>
#include <QQmlListProperty>
#include <QtQml/qqmlregistration.h>

class HnCommand : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(QString commandId READ commandId WRITE setCommandId NOTIFY idChanged REQUIRED)
  Q_PROPERTY(QString title MEMBER title_ NOTIFY changed REQUIRED)
  Q_PROPERTY(QString category MEMBER category_ NOTIFY changed)
  Q_PROPERTY(QStringList aliases MEMBER aliases_ NOTIFY changed)
  Q_PROPERTY(QStringList keywords MEMBER keywords_ NOTIFY changed)
  Q_PROPERTY(QString shortcut MEMBER shortcut_ NOTIFY changed)
  Q_PROPERTY(bool enabled MEMBER enabled_ NOTIFY changed)
  Q_PROPERTY(bool visible MEMBER visible_ NOTIFY changed)
 public:
  [[nodiscard]] QString commandId() const { return id_; }
  void setCommandId(const QString& identifier) {
    if (id_.isEmpty() && !identifier.isEmpty()) {
      id_ = identifier;
      emit idChanged();
    }
  }
  [[nodiscard]] const QString& title() const { return title_; }
  [[nodiscard]] const QString& category() const { return category_; }
  [[nodiscard]] const QString& shortcut() const { return shortcut_; }
  [[nodiscard]] const QStringList& keywords() const { return keywords_; }
  [[nodiscard]] const QStringList& aliases() const { return aliases_; }
  [[nodiscard]] bool enabled() const { return enabled_; }
  [[nodiscard]] bool visible() const { return visible_; }
 signals:
  void changed();
  void idChanged();
  void triggered();

 private:
  QString id_;
  bool visible_ = true;
  bool enabled_ = true;
  QStringList aliases_;
  QStringList keywords_;
  QString shortcut_;
  QString category_;
  QString title_;
};

class HnCommandModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_CLASSINFO("DefaultProperty", "commands")
  Q_PROPERTY(QQmlListProperty<HnCommand> commands READ commands CONSTANT)
  Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
  Q_PROPERTY(int count READ count NOTIFY resultsChanged)
  Q_PROPERTY(int currentIndex READ currentIndex NOTIFY selectionChanged)
  Q_PROPERTY(QString currentCommandId READ currentCommandId NOTIFY selectionChanged)
 public:
  QQmlListProperty<HnCommand> commands();
  Q_INVOKABLE bool registerCommand(HnCommand* command);
  Q_INVOKABLE void unregisterCommand(HnCommand* command);
  Q_INVOKABLE void moveSelection(int delta);
  Q_INVOKABLE bool activateCurrent() { return activate(currentCommandId()); }
  Q_INVOKABLE bool activate(const QString& identifier);
  Q_INVOKABLE void reset();
  [[nodiscard]] QString query() const { return query_; }
  void setQuery(const QString& query);
  [[nodiscard]] int count() const { return static_cast<int>(rows_.size()); }
  [[nodiscard]] int currentIndex() const { return current_; }
  [[nodiscard]] QString currentCommandId() const;
  [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : count(); }
  [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
 signals:
  void queryChanged();
  void resultsChanged();
  void selectionChanged();

 private:
  struct Row {
    HnCommand* command;
    int score;
    QList<int> positions;
  };
  void rebuild(bool preserve = true);
  QList<HnCommand*> catalog_;
  QList<Row> rows_;
  QString query_;
  QString selected_id_;
  int current_ = -1;
};
