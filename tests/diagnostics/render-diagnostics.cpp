// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

// Opt-in LD_PRELOAD observer for human-operated acceptance. Never changes focus/input.
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QPointer>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSet>
#include <QTimer>

#include <bit>

namespace {
QString identity(QObject* object) {
  return (object != nullptr) ? QString::number(std::bit_cast<quintptr>(object), 16) + ":" +
                                   object->metaObject()->className() + ":" + object->objectName()
                             : QStringLiteral("null");
}

class Observer : public QObject {
 public:
  explicit Observer(QObject* parent) : QObject(parent) {
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] { sample("state"); });
    timer->start(50);
    qApp->installEventFilter(this);
  }

  bool eventFilter(QObject* object, QEvent* event) override {
    const auto* key = dynamic_cast<QKeyEvent*>(event);
    if (key != nullptr && qobject_cast<QQuickWindow*>(object) != nullptr &&
        (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) && key->key() == Qt::Key_Space) {
      sample(event->type() == QEvent::KeyPress ? "space-before-press" : "space-before-release", true);
      QTimer::singleShot(0, this, [this] { sample("space-after-delivery", true); });
    }
    return false;
  }

 private:
  QHash<QString, QByteArray> previous_;
  QHash<QString, QByteArray> popups_;
  void report(QJsonObject state, const char* phase, bool force) {
    const auto key = state["id"].toString();
    const auto bytes = QJsonDocument(state).toJson(QJsonDocument::Compact);
    if (!force && previous_.value(key) == bytes) {
      return;
    }
    previous_[key] = bytes;
    state["phase"] = phase;
    state["time_ms"] = QDateTime::currentMSecsSinceEpoch();
    qInfo().noquote() << "HN_RENDER" << QJsonDocument(state).toJson(QJsonDocument::Compact);
  }
  void popup(QObject* popup, const char* phase) {
    if (!popup->property("visible").toBool()) {
      report({{"id", identity(popup)}, {"popupVisible", false}}, phase, false);
      popups_.remove(identity(popup));
      return;
    }
    auto* background = popup->property("background").value<QQuickItem*>();
    if ((background == nullptr) || (background->window() == nullptr)) {
      return;
    }
    const auto origin = background->mapToScene(QPointF());
    QJsonObject state{
        {"id", identity(popup)},
        {"background", identity(background)},
        {"x", origin.x()},
        {"y", origin.y()},
        {"width", background->width()},
        {"height", background->height()},
        {"visible", background->isVisible()},
        {"opacity", background->opacity()},
        {"color", background->property("color").value<QColor>().name(QColor::HexArgb)},
    };
    state["popupVisible"] = true;
    for (const char* name : {
             "x",
             "y",
             "width",
             "height",
             "implicitWidth",
             "implicitHeight",
             "contentWidth",
             "contentHeight",
             "availableWidth",
             "availableHeight",
             "opened",
         }) {
      state[QString("popup.") + name] = QJsonValue::fromVariant(popup->property(name));
    }
    auto geometry = [&state](QObject* object, const QString& prefix) {
      state[prefix + ".id"] = identity(object);
      if (!object) {
        return;
      }
      for (const char* name :
           {"x", "y", "width", "height", "implicitWidth", "implicitHeight", "count", "contentHeight"}) {
        state[prefix + "." + name] = QJsonValue::fromVariant(object->property(name));
      }
    };
    geometry(popup->parent(), "owner");
    geometry(popup->property("contentItem").value<QObject*>(), "content");
    geometry(background->parentItem(), "backgroundParent");
    if (auto* context = qmlContext(background)) {
      state["origin"] = context->baseUrl().toString();
    }
    for (const auto* role : {"base", "window", "button", "text", "highlight"}) {
      state[QString("palette.") + role] =
          QQmlProperty(popup, QString("palette.") + role).read().value<QColor>().name(QColor::HexArgb);
    }
    const auto signature = QJsonDocument(state).toJson(QJsonDocument::Compact);
    const auto key = identity(popup);
    if (popups_.value(key) == signature) {
      return;
    }
    popups_[key] = signature;
    const auto pixels = background->window()->grabWindow();
    const auto dpr = background->window()->devicePixelRatio();
    state["dpr"] = dpr;
    const auto sample = background->mapToScene(QPointF(background->width() / 2, 2));
    const QPoint pixel(qRound(sample.x() * dpr), qRound(sample.y() * dpr));
    if (pixels.rect().contains(pixel)) {
      state["renderedPixel"] = pixels.pixelColor(pixel).name(QColor::HexArgb);
    }
    report(state, phase, true);
  }
  void objects(QObject* object, const char* phase, QSet<QObject*>& visited) {
    if (visited.contains(object)) {
      return;
    }
    visited.insert(object);
    // Traverse existing objects only: reading a ComboBox's popup executes deferred QML.
    if (object->inherits("QQuickPopup")) {
      popup(object, phase);
    }
    for (auto* child : object->children()) {
      objects(child, phase, visited);
    }
    if (auto* item = qobject_cast<QQuickItem*>(object)) {
      for (auto* child : item->childItems()) {
        objects(child, phase, visited);
      }
    }
  }
  void walk(QQuickItem* item, const char* phase, bool force) {
    const auto focus = item->property("visualFocus");
    if (focus.isValid() && item->property("down").isValid() && item->isVisible()) {
      QJsonObject state{
          {"id", identity(item)},
          {"text", item->property("text").toString()},
          {"enabled", item->isEnabled()},
          {"down", item->property("down").toBool()},
          {"activeFocus", item->hasActiveFocus()},
          {"visualFocus", focus.toBool()},
          {"focusReason", item->property("focusReason").toInt()},
          {"highlighted", item->property("highlighted").toBool()},
          {"checked", item->property("checked").toBool()},
          {"current", QQmlProperty(item, "ListView.isCurrentItem", qmlContext(item)).read().toBool()},
      };
      if (auto* context = qmlContext(item)) {
        state["origin"] = context->baseUrl().toString();
      }
      report(state, phase, force);
    }
    for (auto* child : item->childItems()) {
      walk(child, phase, force);
    }
  }
  void sample(const char* phase, bool force = false) {
    for (auto* window : QGuiApplication::allWindows()) {
      auto* quick = qobject_cast<QQuickWindow*>(window);
      if ((quick == nullptr) || !quick->isVisible()) {
        continue;
      }
      report(
          {
              {"id", identity(quick)},
              {"activeFocusItem", identity(quick->activeFocusItem())},
              {"dpr", quick->devicePixelRatio()},
              {"active", quick->isActive()},
          },
          phase, force);
      QSet<QObject*> visited;
      objects(quick, phase, visited);
      walk(quick->contentItem(), phase, force);
    }
  }
};

void startObserver() {
  if (!qEnvironmentVariableIsSet("HOLONIGHT_RENDER_DIAGNOSTICS")) {
    return;
  }
  QMetaObject::invokeMethod(qApp, [] { new Observer(qApp); }, Qt::QueuedConnection);
}
Q_COREAPP_STARTUP_FUNCTION(startObserver)
}  // namespace
