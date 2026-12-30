// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
#include "hncommand.h"

#include <algorithm>
#ifdef HOLONIGHT_COMMAND_SEARCH
#include <holonight/search/index.h>
#endif

namespace {
constexpr int CommandId = Qt::UserRole + 1;
constexpr int Title = Qt::UserRole + 2;
constexpr int Category = Qt::UserRole + 3;
constexpr int Aliases = Qt::UserRole + 4;
constexpr int Shortcut = Qt::UserRole + 5;
constexpr int Available = Qt::UserRole + 6;
constexpr int Positions = Qt::UserRole + 7;
constexpr int Keywords = Qt::UserRole + 8;
#ifdef HOLONIGHT_COMMAND_SEARCH
QHash<QString, HolonightSearch::Result> commandMatches(const QList<HnCommand*>& catalog, const QString& query) {
  if (query.isEmpty()) {
    return {};
  }
  QVector<HolonightSearch::Record> records;
  for (const auto* command : catalog) {
    if (!command->visible()) {
      continue;
    }
    HolonightSearch::Record record{
        command->commandId(),
        {{"title", command->title(), 40}, {"category", command->category()}, {"id", command->commandId(), 5}}};
    for (const auto& alias : command->aliases()) {
      record.fields.append({"alias", alias, 25});
    }
    for (const auto& keyword : command->keywords()) {
      record.fields.append({"keyword", keyword, 10});
    }
    records.append(std::move(record));
  }
  HolonightSearch::Index index;
  index.replace("commands", std::move(records));
  QHash<QString, HolonightSearch::Result> matches;
  for (const auto& result : index.search(query.toLower(), {.limit = static_cast<int>(index.size())})) {
    matches.insert(result.id, result);
  }
  return matches;
}
#endif

int scoreCommand(const HnCommand& command, const QString& query, QList<int>& positions) {
  if (query.isEmpty()) {
    return 0;
  }
  const auto& title = command.title();
  const bool exact = command.aliases().contains(query, Qt::CaseInsensitive);
  const bool prefix = std::ranges::any_of(
      command.aliases(), [&](const QString& alias) { return alias.startsWith(query, Qt::CaseInsensitive); });
  const int start = static_cast<int>(title.indexOf(query, 0, Qt::CaseInsensitive));
  int cursor = std::max(start, 0);
  int bonus = 0;
  for (const auto character : query) {
    const int position = static_cast<int>(title.indexOf(character, cursor, Qt::CaseInsensitive));
    if (position < 0) {
      positions.clear();
      break;
    }
    if (position == cursor) {
      bonus += 10;
    }
    if (position == 0 || !title.at(position - 1).isLetterOrNumber()) {
      bonus += 15;
    }
    bonus -= position - cursor;
    positions.append(position);
    cursor = position + 1;
  }
  if (exact) {
    return 6000;
  }
  if (start == 0 && title.size() == query.size()) {
    return 5000;
  }
  if (prefix || start == 0) {
    return 4000;
  }
  if (start > 0 && !title.at(start - 1).isLetterOrNumber()) {
    return 3000;
  }
  if (!positions.isEmpty()) {
    return 2000 + std::clamp(bonus, -499, 499);
  }
  if (command.category().contains(query, Qt::CaseInsensitive) ||
      std::ranges::any_of(command.keywords(),
                          [&](const QString& keyword) { return keyword.contains(query, Qt::CaseInsensitive); })) {
    return 1000;
  }
  return -1;
}
}  // namespace
QQmlListProperty<HnCommand> HnCommandModel::commands() {
  return {this,
          this,
          [](QQmlListProperty<HnCommand>* list, HnCommand* command) {
            static_cast<HnCommandModel*>(list->data)->registerCommand(command);
          },
          [](QQmlListProperty<HnCommand>* list) { return static_cast<HnCommandModel*>(list->data)->catalog_.size(); },
          [](QQmlListProperty<HnCommand>* list, qsizetype index) {
            return static_cast<HnCommandModel*>(list->data)->catalog_.at(index);
          },
          nullptr};
}
bool HnCommandModel::registerCommand(HnCommand* command) {
  if ((command == nullptr) || command->commandId().trimmed().isEmpty() ||
      std::ranges::any_of(catalog_, [&](auto* entry) { return entry->commandId() == command->commandId(); })) {
    qWarning("HnCommandModel: missing or duplicate command ID");
    return false;
  }
  catalog_.append(command);
  connect(command, &HnCommand::changed, this, [this] { rebuild(); });
  connect(command, &QObject::destroyed, this, [this, command] {
    catalog_.removeOne(command);
    rebuild();
  });
  rebuild();
  return true;
}
void HnCommandModel::unregisterCommand(HnCommand* command) {
  if (catalog_.removeOne(command)) {
    disconnect(command, nullptr, this, nullptr);
    rebuild();
  }
}
void HnCommandModel::setQuery(const QString& query) {
  if (query_ == query) {
    return;
  }
  query_ = query;
  rebuild(false);
  emit queryChanged();
}
void HnCommandModel::reset() {
  if (query_.isEmpty()) {
    rebuild(false);
  } else {
    setQuery({});
  }
}
QString HnCommandModel::currentCommandId() const { return selected_id_; }
void HnCommandModel::rebuild(bool preserve) {
  beginResetModel();
  rows_.clear();
  const QString term = query_.trimmed();
#ifdef HOLONIGHT_COMMAND_SEARCH
  const auto matches = commandMatches(catalog_, term);
#endif
  for (auto* command : catalog_) {
    if (!command->visible()) {
      continue;
    }
    Row row{.command = command, .score = 0, .positions = {}};
    row.score = scoreCommand(*command, term, row.positions);
#ifdef HOLONIGHT_COMMAND_SEARCH
    const auto hit = matches.constFind(command->commandId());
    if (hit != matches.cend() && row.score < 3000) {
      row.score = 2000 + std::clamp(hit->score, -999, 999);
      row.positions.clear();
      for (const auto& highlight : hit->highlights) {
        if (highlight.field == "title") {
          row.positions = highlight.positions;
          std::ranges::sort(row.positions);
        }
      }
    }
#endif
    if (row.score >= 0) {
      rows_.append(row);
    }
  }
  std::ranges::stable_sort(rows_, std::greater{}, &Row::score);
  current_ = -1;
  for (int i = 0; i < count(); ++i) {
    auto* entry = rows_.at(i).command;
    if (entry->enabled() && (current_ < 0 || (preserve && entry->commandId() == selected_id_))) {
      current_ = i;
    }
  }
  selected_id_ = current_ < 0 ? QString() : rows_.at(current_).command->commandId();
  endResetModel();
  emit resultsChanged();
  emit selectionChanged();
}
void HnCommandModel::moveSelection(int delta) {
  if (current_ < 0 || (delta == 0)) {
    return;
  }
  int step = delta > 0 ? 1 : -1;
  for (int i = current_ + step; i >= 0 && i < count() && (delta != 0); i += step) {
    if (rows_.at(i).command->enabled()) {
      current_ = i;
      delta -= step;
    }
  }
  selected_id_ = rows_.at(current_).command->commandId();
  emit selectionChanged();
}
bool HnCommandModel::activate(const QString& identifier) {
  const auto found =
      std::ranges::find_if(rows_, [&](const Row& row) { return row.command->commandId() == identifier; });
  if (found == rows_.end() || !found->command->visible() || !found->command->enabled()) {
    return false;
  }
  emit found->command->triggered();
  return true;
}
QHash<int, QByteArray> HnCommandModel::roleNames() const {
  return {
      {CommandId, "commandId"}, {Title, "title"},         {Category, "category"},        {Aliases, "aliases"},
      {Shortcut, "shortcut"},   {Available, "available"}, {Positions, "matchPositions"}, {Keywords, "keywords"},
  };
}
QVariant HnCommandModel::data(const QModelIndex& index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
    return {};
  }
  const auto& row = rows_.at(index.row());
  const auto& entry = *row.command;
  switch (role) {
    case CommandId:
      return entry.commandId();
    case Qt::DisplayRole:
    case Title:
      return entry.title();
    case Category:
      return entry.category();
    case Aliases:
      return entry.aliases();
    case Shortcut:
      return entry.shortcut();
    case Available:
      return entry.enabled();
    case Positions:
      return QVariant::fromValue(row.positions);
    case Keywords:
      return entry.keywords();
    default:
      return {};
  }
}
