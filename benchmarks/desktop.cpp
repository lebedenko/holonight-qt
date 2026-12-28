// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "presentation.h"

#include <QAbstractEventDispatcher>
#include <QDir>
#include <QGenericPlugin>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QScreen>
#include <QTest>
#include <QTimer>
#include <QWindow>

#include <ctime>

#ifdef DESKTOP_WIDGETS
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QTabBar>
#include <QTableWidget>
#include <QTreeWidget>
#else
#include "quick_resize.h"
#include "quick_scrolling.h"

#include <QOpenGLFunctions>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtQml/private/qqmldata_p.h>
#endif

namespace {
double millis(clockid_t clock = CLOCK_MONOTONIC) {
  timespec ts{};
  clock_gettime(clock, &ts);
  return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

void sendRecord(QJsonObject data) {
  puts(QJsonDocument(data).toJson(QJsonDocument::Compact).constData());
  fflush(stdout);
}

[[noreturn]] void fail(const QString& action) {
  sendRecord({{"error", action}});
  std::_Exit(2);
}

template <class Predicate>
void waitUntil(const QString& name, Predicate ready) {
  QTimer timeout;
  timeout.setSingleShot(true);
  timeout.start(3000);
  while (!ready()) {
    if (!timeout.isActive()) fail(name);
    QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
  }
}

#ifdef DESKTOP_WIDGETS
struct Stamp {
  double elapsed = millis();
  double cpu = millis(CLOCK_PROCESS_CPUTIME_ID);

  QJsonObject since(const QString& phase, Stamp start) const {
    return {{"action", phase}, {"ms", elapsed - start.elapsed}, {"cpu_ms", cpu - start.cpu}};
  }
};

class PopupProbe final : public QObject {
 public:
  void measure(QMenuBar* bar, QComboBox* combo, bool menuCase, QJsonArray& actions) {
    auto* menu = bar->actions().first()->menu();
    if (QApplication::activePopupWidget() != nullptr || !combo->hasFocus()) {
      fail("popup initial focus");
    }
    qApp->installEventFilter(this);
    const Stamp start;
    QTest::keyClick(combo, menuCase ? Qt::Key_F : Qt::Key_Down, Qt::AltModifier);
    waitUntil("popup opening paint", [&] { return painted_; });
    // Wayland exposure can follow the first paint. Keep that wait outside the timestamp.
    if (hidden_) {
      fail("popup closed before exposure - check native keyboard input");
    }
    waitUntil("popup exposure", [&] {
      return popup_ && popup_ == QApplication::activePopupWidget() && popup_->windowHandle()->isExposed();
    });
    actions.append(paint_.since("open", start));

    QAbstractItemView* view = menuCase ? nullptr : combo->view();
    if (menuCase ? popup_ != menu : popup_ != view->window()) {
      fail("unexpected popup");
    }
    if (menuCase ? menu->activeAction() != menu->actions().first() : view->currentIndex().row() != 0) {
      fail("initial popup highlight");
    }
    auto* target = menuCase ? static_cast<QWidget*>(menu) : view;
    navigate(target, menu, view, actions);

    const Stamp escape;
    QTest::keyClick(target, Qt::Key_Escape);
    waitUntil("popup dismissal", [&] { return hidden_ && !QApplication::activePopupWidget(); });
    // File returns focus to its menu bar before the second Escape restores the combo.
    if (menuCase && bar->activeAction() != nullptr) {
      QTest::keyClick(bar, Qt::Key_Escape);
    }
    waitUntil("popup focus", [&] { return combo->hasFocus() && combo->window()->isActiveWindow(); });
    const Stamp restored;
    qApp->removeEventFilter(this);
    if (combo->currentIndex() != 0 || !popup_ || popup_->isVisible()) {
      fail("popup cancellation");
    }
    actions.append(hide_.since("dismiss", escape));
    actions.append(restored.since("restore", hide_));
  }

 private:
  QPointer<QWidget> popup_;
  QWidget* surface_ = nullptr;
  Stamp paint_, hide_;
  bool painted_ = false;
  bool queued_ = false;
  bool hidden_ = false;

  void navigate(QWidget* target, QMenu* menu, QAbstractItemView* view, QJsonArray& actions) {
    for (const auto key : {Qt::Key_Down, Qt::Key_Up}) {
      painted_ = false;
      const Stamp navigation;
      QTest::keyClick(target, key);
      waitUntil("popup navigation paint", [&] { return painted_; });
      const bool down = key == Qt::Key_Down;
      auto* expected = down ? menu->actions().last() : menu->actions().first();
      if (view == nullptr ? menu->activeAction() != expected : view->currentIndex().row() != static_cast<int>(down)) {
        fail("popup highlight");
      }
      actions.append(paint_.since(down ? "down" : "up", navigation));
    }
  }

  bool eventFilter(QObject* object, QEvent* event) override {
    if (event->type() == QEvent::Show && !popup_) {
      auto* widget = qobject_cast<QWidget*>(object);
      if (widget != nullptr && widget->windowType() == Qt::Popup) {
        popup_ = widget;
        auto* view = widget->findChild<QAbstractItemView*>();
        surface_ = view != nullptr ? view->viewport() : widget;
      }
    }
    if (object == surface_ && event->type() == QEvent::Paint && !queued_ && !painted_) {
      queued_ = true;
      QTimer::singleShot(0, this, [this] {
        paint_ = Stamp{};
        painted_ = true;
        queued_ = false;
      });
    }
    if (object == popup_ && event->type() == QEvent::Hide) {
      hide_ = Stamp{};
      hidden_ = true;
    }
    return false;
  }
};

class ModalProbe final : public QObject {
 public:
  void measure(QPushButton* button, QJsonArray& actions) {
    QTimer deadline;
    connect(&deadline, &QTimer::timeout, this, [] { fail("modal timeout"); });
    deadline.start(3000);
    qApp->installEventFilter(this);
    const Stamp start;
    button->click();
    const Stamp end;
    qApp->removeEventFilter(this);
    if (!clicked_ || box_ || QApplication::activeModalWidget()) fail("modal did not close");
    actions.append(shown_.since("setup", start));
    actions.append(painted_.since("paint", shown_));
    actions.append(end.since("dismiss", dismiss_));
  }

 private:
  QPointer<QMessageBox> box_;
  Stamp shown_, painted_, dismiss_;
  bool queued_ = false;
  bool clicked_ = false;

  bool eventFilter(QObject* object, QEvent* event) override {
    if (event->type() == QEvent::Show) {
      if (auto* box = qobject_cast<QMessageBox*>(object)) {
        shown_ = Stamp{};
        if (box_ || box->icon() != QMessageBox::Information) fail("unexpected message box");
        box_ = box;
      }
    }
    if (object == box_ && event->type() == QEvent::Paint && !queued_) {
      queued_ = true;
      // Sample after paint dispatch, before starting the deliberate dwell.
      QTimer::singleShot(0, this, [this] {
        painted_ = Stamp{};
        QTimer::singleShot(50, this, [this] {
          if (!box_ || box_ != QApplication::activeModalWidget() || !box_->isVisible() ||
              !box_->windowHandle()->isExposed())
            fail("inactive message box");
          auto* ok = box_->button(QMessageBox::Ok);
          if (!ok || !ok->isVisible() || !ok->isEnabled()) fail("missing OK");
          clicked_ = true;
          dismiss_ = Stamp{};
          ok->click();
        });
      });
    }
    return false;
  }
};
#endif

class Workload final : public QObject {
 public:
  Workload() {
    if (scenario_.startsWith("presentation-")) probe_ = std::make_unique<Presentation::Probe>();
    diagnostic("generic plugin");
    qApp->installEventFilter(this);
    connect(QAbstractEventDispatcher::instance(), &QAbstractEventDispatcher::awake, this, [this] { ++awake_; });
    if (scenario_ != "presentation-input") QTimer::singleShot(0, this, [this] { run(); });
  }

 private:
  const bool tracing_ = qEnvironmentVariableIsSet("DESKTOP_TRACE");
  void diagnostic(const char* phase) const {
    if (tracing_) fprintf(stderr, "%.6f %s\n", millis(), phase);
  }

  QWindow* window_ = nullptr;
  std::unique_ptr<Presentation::Probe> probe_;
  QString api_;
  int awake_ = 0;
  double first_ = 0;
  double last_ = 0;
  QJsonArray frames_;
  QJsonArray actions_;
  QString renderer_ = "raster";
  const QString scenario_ = qEnvironmentVariable("DESKTOP_SCENARIO");
  const int count_ = qEnvironmentVariableIntValue("DESKTOP_COUNT");

  void frame(QWindow* target, double at) {
    if (target != window_) return;
    if (!first_) {
      first_ = at;
      diagnostic("first visual callback");
    }
    if (scenario_ != "P6" && last_ && at > last_) frames_.append(at - last_);
    last_ = at;
  }

  bool eventFilter(QObject* object, QEvent* event) override {
#ifdef DESKTOP_WIDGETS
    if (event->type() == QEvent::Show && !main_) {
      main_ = qobject_cast<QMainWindow*>(object);
      if (main_) {
        window_ = main_->windowHandle();
        diagnostic("window show");
      }
    }
    if (event->type() == QEvent::Paint && !resize_paint_recorded_) {
      if (probe_ && object == paint_target_) {
        if (auto* step = probe_->submit(true)) step->visual = Presentation::now();
        return false;
      }
      auto* widget = qobject_cast<QWidget*>(object);
      if (widget != nullptr && widget->window() == main_ && !queued_ &&
          (paint_target_ == nullptr || widget == paint_target_)) {
        // A resize can trigger several repaints. Sample only the first main-window paint per request.
        resize_paint_recorded_ = paint_target_ == main_;
        queued_ = true;
        QTimer::singleShot(0, this, [this] {
          queued_ = false;
          frame(window_, millis());
        });
      }
    }
#else
    if (event->type() == QEvent::Show) {
      auto* view = qobject_cast<QQuickWindow*>(object);
      if (view && !window_) {
        diagnostic("window show");
        window_ = view;
        main_ = view;
        if (probe_) {
          if (scenario_ == "presentation-input") {
            probe_->setup(view);
            probe_->pending = &probe_->steps[0];
          }
          if (scenario_ == "presentation-scrolling") Scrolling::observe(view, probe_.get());
          connect(
              view, &QQuickWindow::afterSynchronizing, this,
              [this] {
                if (probe_->rendering) qFatal("Unsatisfied swap");
                probe_->rendering = probe_->submit(scenario_ != "presentation-input");
              },
              Qt::DirectConnection);
          connect(
              view, &QQuickWindow::frameSwapped, this,
              [this] {
                if (auto* step = std::exchange(probe_->rendering, nullptr)) {
                  auto at = Presentation::now();
                  QMetaObject::invokeMethod(this, [step, at] { step->visual = at; }, Qt::QueuedConnection);
                }
              },
              Qt::DirectConnection);
        }
        connect(
            view, &QQuickWindow::frameSwapped, this,
            [this, view] {
              double at = millis();
              QMetaObject::invokeMethod(
                  this,
                  [this, view, at] {
                    bool initial = !first_;
                    frame(view, at);
                    if (initial && scenario_ == "presentation-input") run();
                  },
                  Qt::QueuedConnection);
            },
            Qt::DirectConnection);
        connect(
            view, &QQuickWindow::beforeRendering, this,
            [this] {
              static bool recorded = false;
              if (recorded) return;
              recorded = true;
              if (auto* context = QOpenGLContext::currentContext()) {
                QString name =
                    QString::fromLatin1(reinterpret_cast<const char*>(context->functions()->glGetString(GL_RENDERER)));
                QString api =
                    QString::fromLatin1(reinterpret_cast<const char*>(context->functions()->glGetString(GL_VERSION)));
                QMetaObject::invokeMethod(
                    this,
                    [this, name, api] {
                      renderer_ = name;
                      api_ = api;
                    },
                    Qt::QueuedConnection);
              }
            },
            Qt::DirectConnection);
      }
    }
#endif
    return false;
  }

  template <class Input, class Check>
  void action(QString name, Input input, Check check, bool visual = true) {
    double start = millis();
    double cpu = millis(CLOCK_PROCESS_CPUTIME_ID);
    input();
    waitUntil(name, [&] { return check() && (!visual || last_ >= start); });
    actions_.append(
        QJsonObject{{"action", name}, {"ms", millis() - start}, {"cpu_ms", millis(CLOCK_PROCESS_CPUTIME_ID) - cpu}});
  }

#ifdef DESKTOP_WIDGETS
  QMainWindow* main_ = nullptr;
  bool queued_ = false;
  bool resize_paint_recorded_ = false;
  QWidget* paint_target_ = nullptr;

  void prepareResize(QJsonObject& result) {
    if (scenario_ == "resize-navigation") {
      page(2);
    }
    paint_target_ = main_;
    main_->resize(900, 680);
    QTest::qWait(150);
    waitUntil("resize setup paint", [&] { return !queued_; });
    if (main_->size() != QSize(900, 680) || window_->size() != main_->size()) {
      fail("resize setup");
    }
    result["width"] = main_->width();
    result["height"] = main_->height();
  }

  void resizeStep(int step, const QJsonObject& result, QJsonArray& sizes) {
    const int phase = step % 40;
    const int depth = 20 - qAbs(phase - 19);
    const QSize target(900 - (6 * depth), 680 - (4 * depth));
    resize_paint_recorded_ = false;
    const double request = millis();
    main_->resize(target);
    waitUntil("resize paint", [&] { return last_ >= request; });
    if (queued_ || frames_.size() != step || main_->size() != target || window_->size() != target) {
      fail(QString("resize step %1 pending %2 intervals %3 width %4 height %5")
               .arg(step)
               .arg(queued_)
               .arg(frames_.size())
               .arg(window_->width())
               .arg(window_->height()));
    }
    auto* screen = window_->screen();
    if (screen->name() != result["screen"].toString() || window_->devicePixelRatio() != result["dpr"].toDouble() ||
        screen->refreshRate() != result["hz"].toDouble()) {
      fail("display changed during resize");
    }
    sizes.append(QJsonArray{window_->width(), window_->height()});
    const QString direction = phase < 20 ? "shrink" : "grow";
    actions_.append(QJsonObject{{"action", direction}, { "ms", last_ - request }});
  }

  QAbstractItemView* navigationView() {
    page(2);
    QAbstractItemView* view = nullptr;
    if (scenario_.endsWith("-list")) view = widget<QListWidget>();
    if (scenario_.endsWith("-tree")) view = widget<QTreeWidget>();
    if (scenario_.endsWith("-table")) view = widget<QTableWidget>();
    if (!view) fail("unknown item view");
    return view;
  }

  struct Interaction {
    QAbstractItemView* view = nullptr;
    QModelIndex first;
    QModelIndex second;
  };

  Interaction prepareInteraction() {
    auto* view = navigationView();
    const auto first = view->model()->index(0, scenario_ == "interaction-table" ? 1 : 0);
    // The demo tree expands each group, so Down visits its first child.
    const auto second = scenario_ == "interaction-tree" ? view->model()->index(0, 0, first) : first.siblingAtRow(1);
    view->setFocus();
    view->setCurrentIndex(first);
    view->scrollToTop();
    paint_target_ = view->viewport();
    QTest::qWait(100);
    for (const auto& index : {first, second}) {
      if (!index.isValid() || !paint_target_->visibleRegion().contains(view->visualRect(index).center()))
        fail("item outside visible viewport");
    }
    if (queued_ || !view->hasFocus() || view->currentIndex() != first) fail("interaction setup");
    return {view, first, second};
  }

  void interact(const Interaction& items, int step) {
    auto* view = items.view;
    const bool forward = step % 2 == 0;
    const auto target = forward ? items.second : items.first;
    const bool keyboard = step % 4 < 2;
    const auto position = view->visualRect(target).center();
    const double start = millis();
    if (keyboard)
      QTest::keyClick(view, forward ? Qt::Key_Down : Qt::Key_Up);
    else
      QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, position);
    waitUntil("interaction paint", [&] { return last_ >= start; });
    if (view->currentIndex() != target || !view->selectionModel()->isSelected(target) ||
        view->verticalScrollBar()->value() || view->horizontalScrollBar()->value())
      fail("unexpected selection or scroll");
    const auto keyName = forward ? "down" : "up";
    const auto clickName = forward ? "click-next" : "click-back";
    actions_.append(QJsonObject{{"action", keyboard ? keyName : clickName}, { "ms", last_ - start }});
  }

  QScrollBar* prepareScroll() {
    auto* view = navigationView();
    view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    auto* bar = view->verticalScrollBar();
    bar->setValue(0);
    paint_target_ = view->viewport();
    QTest::qWait(100);
    if (bar->value() != 0 || bar->maximum() < 80 || queued_)
      fail(QString("scroll setup %1 %2 %3").arg(bar->value()).arg(bar->maximum()).arg(queued_));
    return bar;
  }

  template <class T>
  T* widget() {
    for (auto* w : main_->findChildren<T*>())
      if (w->isVisible() && w->isEnabled()) return w;
    fail(T::staticMetaObject.className());
  }
  void page(int index) {
    auto* bar = widget<QTabBar>();
    if (bar->currentIndex() == index) fail("unchanged tab");
    action(
        "tab-" + QString::number(index),
        [&] { QTest::mouseClick(bar, Qt::LeftButton, {}, bar->tabRect(index).center()); },
        [&] { return bar->currentIndex() == index; });
  }
  void controls() {
    auto* check = widget<QCheckBox>();
    auto before = check->checkState();
    action("checkbox", [&] { QTest::keyClick(check, Qt::Key_Space); }, [&] { return check->checkState() != before; });
    auto* combo = widget<QComboBox>();
    int next = 1 - combo->currentIndex();
    action(
        "selection", [&] { QTest::keyClick(combo, next ? Qt::Key_Down : Qt::Key_Up); },
        [&] { return combo->currentIndex() == next; });
    page(1);
    auto* edit = widget<QLineEdit>();
    auto old = edit->text();
    action(
        "edit",
        [&] {
          edit->setFocus();
          QTest::keyClick(edit, Qt::Key_End);
          QTest::keyClick(edit, Qt::Key_X);
        },
        [&] { return edit->text() == old + "x"; });
    action(
        "focus", [&] { QTest::keyClick(edit, Qt::Key_Tab); },
        [&] { return QApplication::focusWidget() && !edit->hasFocus(); });
    page(0);
  }
  void popupCycle(int step) {
    auto* owner = widget<QComboBox>();
    if (step == 0) {
      owner->setFocus();
      QTest::qWait(100);
    } else {
      prepareMenu();
    }
    PopupProbe probe;
    probe.measure(main_->menuBar(), owner, scenario_ == "popup-menu", actions_);
  }

  void prepareMenu() {
    // Wayland can release a dialog or popup grab after Qt has hidden it.
    // Keep the handoff outside menu timing and require an active parent.
    if (QGuiApplication::platformName() == "wayland") {
      QTest::qWait(150);
      if (!window_->isActive()) window_->requestActivate();
      waitUntil("menu parent activation", [&] { return window_->isActive() && window_->isExposed(); });
    }
  }
  void dismissMenu() {
    auto* bar = main_->menuBar();
    auto* file = bar->actions().first();
    auto* menu = file->menu();
    action(
        "menu", [&] { menu->popup(bar->mapToGlobal(bar->actionGeometry(file).bottomLeft())); },
        [&] { return menu->isVisible() && menu->windowHandle()->isExposed(); }, false);
    action("dismiss", [&] { QTest::keyClick(menu, Qt::Key_Escape); }, [&] { return !menu->isVisible(); }, false);
  }
  void feedback(bool withMenu) {
    auto* bar = widget<QTabBar>();
    if (bar->currentIndex() != 0 || bar->tabText(0) != "Input" || bar->tabText(3) != "Feedback")
      fail("expected Input to Feedback");
    prepareMenu();
    if (withMenu) dismissMenu();
    if (QApplication::activePopupWidget() || bar->currentIndex() != 0) fail("unexpected state before Feedback");
    page(3);
    page(0);
  }
  void modal() {
    page(3);
    QTest::qWait(300);
    for (auto* button : main_->findChildren<QPushButton*>()) {
      if (button->text() != "Open message box" || !button->isVisible() || !button->isEnabled()) continue;
      for (int i = 0; i < count_; ++i) {
        ModalProbe().measure(button, actions_);
        QTest::qWait(80);
      }
      return;
    }
    fail("message button");
  }
  void lifecycle() {
    prepareMenu();
    dismissMenu();
    page(3);
    for (auto* button : main_->findChildren<QPushButton*>()) {
      if (button->text() != "Open message box") continue;
      QPointer<QMessageBox> box;
      action(
          "dialog",
          [&] {
            // The static message box runs its own nested event loop.
            QTimer deadline;
            deadline.setSingleShot(true);
            connect(&deadline, &QTimer::timeout, this, [] { fail("modal timeout"); });
            deadline.start(3000);
            QTimer watcher;
            connect(&watcher, &QTimer::timeout, this, [&] {
              box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
              if (box && box->isVisible() && box->windowHandle()->isExposed()) {
                watcher.stop();
                QTest::keyClick(box.data(), Qt::Key_Return);
              }
            });
            watcher.start(1);
            QTest::mouseClick(button, Qt::LeftButton);
            if (watcher.isActive()) fail("dialog did not open");
          },
          [&] { return !box || !box->isVisible(); }, false);
      page(0);
      return;
    }
    fail("message button");
  }
  void scroll(int step) {
    auto* bar = step % 4 < 2 ? widget<QListWidget>()->verticalScrollBar() : widget<QTableWidget>()->verticalScrollBar();
    int next = step % 2 ? bar->minimum() : bar->maximum();
    if (bar->value() == next) fail("empty scroll range");
    action(step % 4 < 2 ? "list" : "table", [&] { bar->setValue(next); }, [&] { return bar->value() == next; });
  }
#else
  QQuickWindow* main_ = nullptr;
  const bool gallery_ = qEnvironmentVariable("DESKTOP_APP") == "gallery";
  template <class Predicate>
  QQuickItem* find(QQuickItem* root, const Predicate& matches) {
    if (!root->isVisible() || !root->isEnabled()) return nullptr;
    if (matches(root)) return root;
    for (auto* child : root->childItems())
      if (auto* result = find(child, matches)) return result;
    return nullptr;
  }
  QQuickItem* item(const char* key, QVariant value, QQuickWindow* view = nullptr) {
    auto* result =
        find((view ? view : main_)->contentItem(), [&](QQuickItem* it) { return it->property(key) == value; });
    if (!result) fail(QString(key) + "=" + value.toString());
    return result;
  }
  static void click(QQuickItem* it) {
    QTest::mouseClick(it->window(), Qt::LeftButton, {}, it->mapToScene(it->boundingRect().center()).toPoint());
  }
  void page(int index) {
    static const QStringList tabs = {"Input", "Text", "Navigation", "Feedback", "Containers"};
    auto* button = gallery_ ? item("index", index) : item("text", tabs.at(index));
    auto selected = [&] {
      return gallery_ ? main_->property("currentPageIndex").toInt() == index : button->property("checked").toBool();
    };
    if (selected()) fail("unchanged page");
    action("page-" + QString::number(index), [&] { click(button); }, selected);
  }
  void toggle(const QString& text) {
    auto* button = item("text", text);
    bool old = button->property("checked").toBool();
    action(
        "toggle-" + text,
        [&] {
          button->forceActiveFocus();
          QTest::keyClick(main_, Qt::Key_Space);
        },
        [&] { return button->property("checked").toBool() != old; });
  }
  void controls() {
    if (gallery_) {
      page(5);
      toggle("Enabled");
      page(2);
    } else {
      toggle("Unchecked");
      toggle("Off");
      page(1);
    }
    auto* field = find(main_->contentItem(),
                       [](auto* it) { return it->inherits("QQuickTextField") && !it->property("readOnly").toBool(); });
    if (!field) fail("text field");
    auto old = field->property("text").toString();
    action(
        "edit",
        [&] {
          click(field);
          QTest::keyClick(main_, Qt::Key_End);
          QTest::keyClick(main_, Qt::Key_X);
        },
        [&] { return field->property("text") == old + "x"; });
    action(
        "focus", [&] { QTest::keyClick(main_, Qt::Key_Tab); },
        [&] { return main_->activeFocusItem() && !field->hasActiveFocus(); });
    auto* combo = find(main_->contentItem(),
                       [](auto* it) { return it->inherits("QQuickComboBox") && it->property("count").toInt() > 1; });
    if (!combo) fail("combo");
    int next = combo->property("currentIndex").toInt() == 0 ? 1 : 0;
    action(
        "selection",
        [&] {
          combo->forceActiveFocus();
          QTest::keyClick(main_, Qt::Key_Home);
          if (next) QTest::keyClick(main_, Qt::Key_Down);
        },
        [&] { return combo->property("currentIndex").toInt() == next; }, false);
    page(0);
  }
  void lifecycle() {
    if (gallery_) {
      auto* button = item("text", "Open Command Palette");
      QObject* palette = nullptr;
      for (auto* child : main_->findChildren<QObject*>())
        if (child->property("commandModel").isValid() && child->property("opened").isValid()) {
          palette = child;
          break;
        }
      if (!palette) fail("command palette");
      action("palette", [&] { click(button); }, [&] { return palette->property("opened").toBool(); });
      action(
          "dismiss", [&] { QTest::keyClick(main_, Qt::Key_Escape); },
          [&] { return !palette->property("visible").toBool(); });
      return;
    }
    auto* button = item("objectName", "openSecondaryWindow");
    QPointer<QQuickWindow> second;
    action(
        "window", [&] { click(button); },
        [&] {
          for (auto* w : QGuiApplication::allWindows())
            if (w->objectName() == "secondaryWindow") second = qobject_cast<QQuickWindow*>(w);
          return second && second->isExposed();
        },
        false);
    auto* popup = second->findChild<QObject*>("standardPopup");
    if (!popup) fail("popup");
    action(
        "popup", [&] { click(item("text", "Open standard popup", second)); },
        [&] { return popup->property("opened").toBool(); }, false);
    action(
        "dismiss", [&] { QMetaObject::invokeMethod(popup, "close"); },
        [&] { return !popup->property("visible").toBool(); }, false);
    action("close", [&] { second->close(); }, [&] { return second.isNull(); }, false);
  }
  void scroll(int step) {
    auto* view = find(main_->contentItem(), [&](auto* it) {
      return it->inherits(gallery_ ? "QQuickFlickable" : "QQuickListView") &&
             it->property("contentHeight").toDouble() > it->height() + 1;
    });
    if (!view) fail("scroll range");
    double range = view->property("contentHeight").toDouble() - view->height();
    int phase = step % 20;
    double next = view->property("originY").toDouble() + qRound(range * (phase < 10 ? phase + 1 : 19 - phase) / 10);
    if (qAbs(view->property("contentY").toDouble() - next) < 0.01) fail("unchanged scroll");
    action(
        "scroll", [&] { view->setProperty("contentY", next); },
        [&] { return qAbs(view->property("contentY").toDouble() - next) < 0.6; });
  }
#endif
  void endurance(QJsonObject result) {
    result["qt"] = qVersion();
    const auto checkpoints = qEnvironmentVariable("P6_POINTS").split(',');
    auto sample = [&](int cycle, int idle) {
      QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
#ifdef DESKTOP_WIDGETS
      if (widget<QTabBar>()->currentIndex() || QApplication::activePopupWidget() || QApplication::activeModalWidget())
        fail("widgets resting state");
#else
      if (gallery_ ? main_->property("currentPageIndex").toInt() != 0
                   : !item("text", "Input")->property("checked").toBool())
        fail("quick resting state");
#endif
      int hidden = 0;
      for (auto* window : QGuiApplication::allWindows()) {
        if (!window->isVisible()) ++hidden;
        if (window->objectName() == "secondaryWindow" || (window != window_ && window->isVisible()))
          fail("surviving window");
      }
      if (!window_->isExposed() || window_->devicePixelRatio() != result["dpr"].toDouble()) fail("display");
      const auto descendants = main_->findChildren<QObject*>();
      QJsonObject point{{"cycle", cycle},
                        {"idle", idle},
                        {"objects", descendants.size()},
                        {"windows", QGuiApplication::allWindows().size()},
                        {"hidden", hidden}};
      if (qEnvironmentVariableIsSet("P6_OWNERS")) {
        QJsonObject owners, timers, bindings;
        for (auto* child : descendants) {
          QString key = QString(child->metaObject()->className()) + " / " + child->parent()->metaObject()->className();
          owners[key] = owners[key].toInt() + 1;
          if (child->thread() != thread()) continue;
#ifndef DESKTOP_WIDGETS
          // Count binding bits on descendant properties only, outside timed runs.
          if (const auto* data = QQmlData::get(child, false)) {
            int count = 0;
            for (int i = 0; i < child->metaObject()->propertyCount(); ++i)
              if (data->hasBindingBit(i)) ++count;
            if (count) bindings[key] = bindings[key].toInt() + count;
          }
#endif
          for (const auto& timer : QAbstractEventDispatcher::instance()->timersForObject(child)) {
            const auto label = key + " / " + QString::number(timer.interval.count()) + " ns";
            timers[label] = timers[label].toInt() + 1;
          }
        }
        point["bindings"] = bindings;
        point["owners"] = owners;
        point["timers"] = timers;
      }
      sendRecord(point);
      if (getchar() != '+') fail("sample acknowledgement");
    };
    QTest::qWait(250);
    sample(0, 0);
    int pages = 5;
#ifndef DESKTOP_WIDGETS
    if (gallery_) ++pages;
#endif
    for (int cycle = 1; cycle <= count_; ++cycle) {
      actions_ = {};
      for (int i = 1; i <= pages; ++i) page(i % pages);
      lifecycle();
      sendRecord({{"step", cycle}, {"actions", actions_}});
      if (getchar() != '+') fail("action acknowledgement");
      if (checkpoints.contains(QString::number(cycle))) {
        QTest::qWait(250);
        sample(cycle, 0);
      }
    }
    QTest::qWait(750);
    sample(count_, 1);
    QTest::qWait(4000);
    sample(count_, 5);
    sendRecord(result);
    if (getchar() != '+') fail("shutdown acknowledgement");
    qApp->quit();
  }

  void checkpoint(int cycle) {
    QTest::qWait(250);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    sendRecord({{"cycle", cycle},
                {"objects", main_->findChildren<QObject*>().size()},
                {"windows", QGuiApplication::allWindows().size()},
                {"threads", QDir("/proc/self/task").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size()},
                {"fds", QDir("/proc/self/fd").entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size() - 1}});
    if (getchar() != '+') fail("checkpoint acknowledgement");
  }
  void presentation(QJsonObject result) {
    const bool input = scenario_ == "presentation-input";
    if (!input) probe_->setup(window_);
#ifdef DESKTOP_WIDGETS
    auto* bar = prepareScroll();
#else
    QQuickItem* list = nullptr;
    QQuickItem* button = nullptr;
    const bool scrolling = scenario_ == "presentation-scrolling";
    const bool detail = scrolling && qEnvironmentVariableIsSet("SCROLL_DETAIL");
    double nativeRange = 0;
    double origin = 0;
    double range = 0;
    if (input) {
      if (!probe_->steps[0].visual) fail("initial swap");
      if (!item("text", "Input")->property("checked").toBool()) fail("initial page");
      button = item("text", "Text");
    } else if (gallery_) {
      page(5);
      main_->resize(1000, 660);
      QTest::qWait(200);
    } else {
      page(2);
      auto* outer = find(main_->contentItem(),
                         [](auto* it) { return it->inherits("QQuickFlickable") && !it->inherits("QQuickListView"); });
      if (outer)
        outer->setProperty("contentY", qMax(0., outer->property("contentHeight").toDouble() - outer->height()));
      QTest::qWait(200);
      list = find(main_->contentItem(), [](auto* it) {
        return it->inherits("QQuickListView") && it->property("contentHeight").toDouble() > it->height();
      });
      if (!list) fail("navigation list");
      origin = list->property("originY").toDouble();
      nativeRange = list->property("contentHeight").toDouble() - list->height();
      range = scrolling && qEnvironmentVariableIsSet("SCROLL_SHORT") ? 374 : nativeRange;
      if (scrolling) {
        result["open_ms"] = actions_.last().toObject()["ms"];
        Scrolling::describe(list, result);
        if (detail) result["initial"] = Scrolling::snapshot(list);
      }
      if (qAbs(list->property("contentY").toDouble() - origin) > 0.01) fail("initial scroll");
      result["origin"] = origin;
      result["range"] = range;
    }
#endif
    auto* screen = window_->screen();
    auto size = window_->size();
    auto scale = window_->devicePixelRatio();
    auto hz = screen->refreshRate();
    const int count = input ? 1 : count_;
    qint64 cpu = 0;
    qint64 start = 0;
    if (count < 1 || count > 160) fail("step count");
    if (input) {
      probe_->steps[0].state["dispatch"] = Presentation::now();
      auto deadline = probe_->steps[0].visual + count_ * 1000000LL;
      // This diagnostic varies the delay before synchronous synthetic input.
      // A posted timer can slip behind the next blocking scene-graph sync.
      timespec target{deadline / 1000000000, deadline % 1000000000};
      while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &target, nullptr) == EINTR) {
      }
    }
    for (int i = 1; i <= count; ++i) {
      auto& step = probe_->steps.at(i);
      const int distance = 20 - qAbs(20 - i % 40);
      if (input || i == 1 || i == 41) {
        cpu = Presentation::now(CLOCK_PROCESS_CPUTIME_ID);
        start = Presentation::now();
      }
      step.request = Presentation::now();
#ifdef DESKTOP_WIDGETS
      bar->setValue(4 * distance);
      auto matches = [&] { return bar->value() == 4 * distance; };
#else
      if (input)
        click(button);
      else if (gallery_) {
        size = QSize(1000 - distance * 10, 660 - distance * 4);
        main_->resize(size);
      } else
        list->setProperty("contentY", origin + range * distance / 20);
      auto matches = [&] {
        if (input) return button->property("checked").toBool();
        if (gallery_)
          return main_->property("currentPageIndex").toInt() == 5 && main_->contentItem()->size() == QSizeF(size);
        return qAbs(list->property("contentY").toDouble() - origin - range * distance / 20) < 0.01 &&
               qAbs(list->property("contentHeight").toDouble() - list->height() - nativeRange) < 0.01;
      };
#endif
      step.call = Presentation::now() - step.request;
#ifndef DESKTOP_WIDGETS
      if (detail) step.state["polish"] = bool(QQuickItemPrivate::get(list)->polishScheduled);
#endif
      if (window_->size() != size) fail("operation target");
      probe_->verify = matches;
      probe_->pending = &step;
#ifndef DESKTOP_WIDGETS
      main_->update();
#endif
      waitUntil("frame callback", [&] { return step.visual && (!probe_->hardware || input || step.paced); });
      if (!matches() || window_->size() != size || window_->screen() != screen ||
          window_->devicePixelRatio() != scale || screen->refreshRate() != hz)
        fail("changed target or display");
      probe_->verify = {};
      step.state["width"] = size.width();
      step.state["height"] = size.height();
#ifdef DESKTOP_WIDGETS
      step.state["position"] = bar->value();
#else
      if (list) step.state["position"] = list->property("contentY").toDouble();
      if (detail) step.state["snapshot"] = Scrolling::snapshot(list);
      if (input) step.state["page"] = "Text";
#endif
    }
    if (probe_->hardware)
      waitUntil("presentation drain", [&] {
        for (int i = input ? 0 : 1; i <= count; ++i)
          if (!probe_->steps[i].complete) return false;
        return true;
      });
    result["elapsed"] = Presentation::now() - start;
    result["cpu"] = Presentation::now(CLOCK_PROCESS_CPUTIME_ID) - cpu;
    result["process_cpu"] = Presentation::now(CLOCK_PROCESS_CPUTIME_ID);
    result["qt"] = qVersion();
    result["api"] = api_;
    result["renderer"] = renderer_;
    QJsonArray steps;
    for (int i = input ? 0 : 1; i <= count; ++i) steps.append(probe_->record(i, screen));
    probe_->close();
    result["steps"] = steps;
#ifndef DESKTOP_WIDGETS
    if (detail && !probe_->hardware && qEnvironmentVariableIsSet("SCROLL_CAPTURE"))
      result["cycles"] = Scrolling::check(list, range, qEnvironmentVariable("SCROLL_CAPTURE"),
                                          qEnvironmentVariableIsSet("SCROLL_STRESS"));
#endif
    sendRecord(result);
    if (getchar() == '+') qApp->quit();
  }

  void run() {
    diagnostic("event loop");
#ifdef DESKTOP_WIDGETS
    for (auto* w : QApplication::topLevelWidgets())
      if (auto* main = qobject_cast<QMainWindow*>(w)) main_ = main;
    if (!main_) fail("main window");
    window_ = main_->windowHandle();
    QString style = QApplication::style()->objectName();
#else
    QString style = QQuickStyle::name();
    if (renderer_ == "raster") renderer_ = "software";
#endif
    waitUntil("first frame", [&] { return first_ > 0; });
    if (scenario_ != "W1" && scenario_ != "presentation-input") QTest::qWait(300);
    auto size = window_->size();
    auto* screen = window_->screen();
    QJsonObject result{{"style", style},
                       {"screen", screen->name()},
                       {"hz", screen->refreshRate()},
                       {"dpr", window_->devicePixelRatio()},
                       {"width", size.width()},
                       {"height", size.height()},
                       {"platform", QGuiApplication::platformName()},
                       {"renderer", renderer_},
                       {"first", first_}};
    if (scenario_ == "P6") return endurance(result);
    if (probe_) return presentation(result);
#ifndef DESKTOP_WIDGETS
    if (scenario_.startsWith("quick-resize-")) {
      if (gallery_) {
        if (scenario_ == "quick-resize-settings") page(5);
        if (main_->property("currentPageIndex").toInt() != (scenario_ == "quick-resize-settings" ? 5 : 0))
          fail("gallery page");
      } else {
        if (scenario_ == "quick-resize-text") page(1);
        if (!item("text", scenario_ == "quick-resize-text" ? "Text" : "Input")->property("checked").toBool())
          fail("demo page");
      }
      main_->resize(1000, 660);
      QTest::qWait(200);
      if (main_->size() != QSize(1000, 660)) fail("initial resize");
      QuickResize::measure(main_, result);
      sendRecord(result);
      return;
    }
#endif
    bool retention = scenario_ == "W8" || scenario_ == "W2";
    if (retention) checkpoint(0);
    if (scenario_ == "W5") {
      page(2);
#ifndef DESKTOP_WIDGETS
      if (!gallery_) {
        auto* outer = find(main_->contentItem(),
                           [](auto* it) { return it->inherits("QQuickFlickable") && !it->inherits("QQuickListView"); });
        if (outer)
          outer->setProperty("contentY", qMax(0.0, outer->property("contentHeight").toDouble() - outer->height()));
      }
      QTest::qWait(100);
#endif
    }
#ifdef DESKTOP_WIDGETS
    auto* bar = scenario_.startsWith("scroll-") ? prepareScroll() : nullptr;
    const auto items = scenario_.startsWith("interaction-") ? prepareInteraction() : Interaction{};
    const bool resizing = scenario_ == "resize-input" || scenario_ == "resize-navigation";
    if (resizing) {
      prepareResize(result);
    }
#endif
    frames_ = QJsonArray();
    actions_ = QJsonArray();
    last_ = 0;
    QJsonArray sizes;
    double start = millis(), cpu = millis(CLOCK_PROCESS_CPUTIME_ID);
#ifdef DESKTOP_WIDGETS
    if (scenario_ == "modal") modal();
#endif
    for (int step = 0; step < count_; ++step) {
#ifdef DESKTOP_WIDGETS
      if (scenario_ == "popup-menu" || scenario_ == "popup-combo") {
        popupCycle(step);
      }
      if (items.view) interact(items, step);
      if (resizing) {
        resizeStep(step, result, sizes);
      }
      if (bar) {
        const bool down = step % 40 < 20;
        const int next = bar->value() + (down ? 4 : -4);
        action(down ? "down" : "up", [&] { bar->setValue(next); }, [&] { return bar->value() == next; });
      }
      if (scenario_ == "direct" || scenario_ == "dismiss") feedback(scenario_ == "dismiss");
#endif
      if (scenario_ == "W1") page(1);
      if (scenario_ == "W3" || scenario_ == "W8") {
        int pages = 5;
#ifndef DESKTOP_WIDGETS
        if (gallery_) ++pages;
#endif
        for (int i = 1; i <= pages; ++i) page(i % pages);
      }
      if (retention) {
        lifecycle();
        if (step + 1 == count_ || (scenario_ == "W8" && (step == 4 || step == 24))) checkpoint(step + 1);
      }
      if (scenario_ == "W4") controls();
      if (scenario_ == "W5") scroll(step);
      if (scenario_ == "W6") {
        QSize next = size + QSize(16, 12) * (step % 2 ? 0 : 1);
        action(
            "resize",
            [&] {
#ifdef DESKTOP_WIDGETS
              main_->resize(next);
#else
              window_->resize(next);
#endif
            },
            [&] { return window_->size() == next; });
        sizes.append(QJsonArray{window_->width(), window_->height()});
      }
    }
    result["end"] = millis();
    result["start"] = start;
    result["process_cpu_ms"] = millis(CLOCK_PROCESS_CPUTIME_ID);
    result["cpu_ms"] = result["process_cpu_ms"].toDouble() - cpu;
    result["actions"] = actions_;
    result["sizes"] = sizes;
    result["frames"] = frames_;
    result["awake"] = awake_;
    if (scenario_ == "W1") {
      diagnostic("interaction complete");
      // Wayland may deliver the final output assignment after the first swap.
      result["initialScreen"] = result.value("screen");
      result["initialDpr"] = result.value("dpr");
      QTest::qWait(300);
      result["screen"] = window_->screen()->name();
      result["hz"] = window_->screen()->refreshRate();
      result["dpr"] = window_->devicePixelRatio();
      result["width"] = window_->width();
      result["height"] = window_->height();
    }
    sendRecord(result);
    // P1 samples memory before allowing normal shutdown to flush driver caches.
    if (qEnvironmentVariableIsSet("DESKTOP_ACK") && getchar() == '+') qApp->quit();
  }
};
}  // namespace

class DesktopPlugin final : public QGenericPlugin {
  Q_OBJECT
#ifdef DESKTOP_WIDGETS
  Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "desktop_widgets.json")
#else
  Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "desktop_quick.json")
#endif
 public:
  QObject* create(const QString&, const QString&) override { return new Workload(); }
};
#include "desktop.moc"
