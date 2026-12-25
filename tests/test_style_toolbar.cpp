// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "../style/holonightstyle.h"
#include "appearance_runtime.h"
#include "themeresolver.h"

#include <QComboBox>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStyleOption>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

#include <gtest/gtest.h>

namespace {
class Tool : public QToolButton {
 public:
  [[nodiscard]] QStyleOptionToolButton option() const {
    QStyleOptionToolButton opt;
    initStyleOption(&opt);
    return opt;
  }
};

class ToolbarTest : public testing::TestWithParam<int> {
 protected:
  HoloniightStyle style;
  QToolBar bar;
  QLineEdit field;
  QSpinBox page;
  QComboBox zoom;
  QPushButton go{"Go to page"};
  Tool next;
  Tool split;
  QMenu menu;

  void SetUp() override {
    bar.setStyle(&style);
    page.setRange(1, 9999);
    page.setValue(page.maximum());
    zoom.setEditable(true);
    zoom.addItem("Fit Width");
    next.setText("Next page");
    next.setCheckable(true);
    next.setChecked(true);
    split.setText(next.text());
    split.setMenu(&menu);
    menu.addAction("Last page");
    split.setPopupMode(QToolButton::MenuButtonPopup);
    for (auto* widget : QList<QWidget*>{&field, &page, &zoom, &go, &next, &split}) {
      widget->setStyle(&style);
      bar.addWidget(widget);
    }
    for (auto* edit : bar.findChildren<QLineEdit*>()) {
      edit->setStyle(&style);
    }
  }

  void layout(Qt::LayoutDirection direction) {
    bar.setLayoutDirection(direction);
    bar.setFont(QFont{"Inter", GetParam()});
    for (auto* widget : QList<QWidget*>{&field, &page, &zoom, &go, &next, &split}) {
      widget->setFixedSize(widget->sizeHint());
    }
    bar.resize(bar.sizeHint());
    bar.show();
    QApplication::processEvents();
  }
};

TEST_P(ToolbarTest, PreferredSizesFitContents) {
  for (auto direction : {Qt::LeftToRight, Qt::RightToLeft}) {
    SCOPED_TRACE(direction);
    layout(direction);
    for (auto* edit : bar.findChildren<QLineEdit*>()) {
      ASSERT_TRUE(edit->isVisible());
      QStyleOptionFrame opt;
      opt.initFrom(edit);
      const auto rect = style.subElementRect(QStyle::SE_LineEditContents, &opt, edit);
      EXPECT_GE(rect.height(), edit->fontMetrics().height());
      if (edit == &field) {
        // Preserve the width requested by QLineEdit, including its own text margins.
        const QSize requested{120, 20};
        opt.rect.setSize(style.sizeFromContents(QStyle::CT_LineEdit, &opt, requested, edit));
        EXPECT_GE(style.subElementRect(QStyle::SE_LineEditContents, &opt, edit).width(), requested.width());
      } else {
        const int advance = edit->fontMetrics().horizontalAdvance(edit->text());
        EXPECT_GE(rect.width(), advance + 5);
        if (edit->parentWidget() == &page) {
          EXPECT_LT(rect.width() - advance, edit->fontMetrics().height());
        }
      }
    }
    QStyleOptionButton button;
    button.initFrom(&go);
    const auto contents = style.subElementRect(QStyle::SE_PushButtonContents, &button, &go);
    EXPECT_TRUE(contents.size().expandedTo(go.fontMetrics().size(0, go.text())) == contents.size());
    for (auto* tool : {&next, &split}) {
      ASSERT_TRUE(tool->isVisible());
      const auto opt = tool->option();
      const auto main = style.subControlRect(QStyle::CC_ToolButton, &opt, QStyle::SC_ToolButton, tool);
      EXPECT_EQ(main.size(), next.size());
      EXPECT_GE(main.width(), tool->fontMetrics().horizontalAdvance(tool->text()));
      EXPECT_GE(main.height(), tool->fontMetrics().height());
    }
  }
}

TEST_P(ToolbarTest, FlatFocusFollowsKeyboardNavigation) {
  next.setAutoRaise(true);
  next.setFocusPolicy(Qt::StrongFocus);
  split.setFocusPolicy(Qt::StrongFocus);
  const auto focus = Holonight::ThemeResolver::resolve(Holonight::sharedAppearanceReader()->appearance()).borderFocus;
  const auto hasRing = [&] {
    QImage image(next.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    next.render(&image);
    return image.pixelColor(image.width() / 2, 1) == focus;
  };

  for (auto direction : {Qt::LeftToRight, Qt::RightToLeft}) {
    SCOPED_TRACE(direction);
    next.setChecked(false);
    layout(direction);
    go.setFocus();
    QTest::keyClick(&go, Qt::Key_Tab);
    ASSERT_TRUE(next.hasFocus());
    EXPECT_TRUE(next.option().state.testFlag(QStyle::State_KeyboardFocusChange));
    EXPECT_TRUE(hasRing());

    QTest::keyPress(&next, Qt::Key_Space);
    EXPECT_TRUE(next.isDown());
    EXPECT_TRUE(hasRing());
    QTest::keyRelease(&next, Qt::Key_Space);
    EXPECT_TRUE(next.isChecked());
    EXPECT_TRUE(hasRing());

    QTest::keyClick(&next, Qt::Key_Tab);
    ASSERT_TRUE(split.hasFocus());
    EXPECT_FALSE(hasRing());
    QTest::keyClick(&split, Qt::Key_Backtab);
    ASSERT_TRUE(next.hasFocus());
    EXPECT_TRUE(hasRing());

    // A click on an already focused widget need not change Qt's focus reason.
    QTest::keyClick(&next, Qt::Key_Tab);
    ASSERT_TRUE(split.hasFocus());
    QTest::mouseClick(bar.windowHandle(), Qt::LeftButton, Qt::NoModifier, next.geometry().center());
    EXPECT_TRUE(next.hasFocus());
    EXPECT_FALSE(next.isChecked());
    EXPECT_FALSE(next.option().state.testFlag(QStyle::State_KeyboardFocusChange));
    EXPECT_FALSE(hasRing());

    next.setDisabled(true);
    go.setFocus();
    QTest::keyClick(&go, Qt::Key_Tab);
    EXPECT_TRUE(split.hasFocus());
    EXPECT_FALSE(hasRing());
    next.setEnabled(true);
  }
}

TEST_P(ToolbarTest, SplitTargetsRouteClicksIndependently) {
  QObject::connect(&menu, &QMenu::aboutToShow, &menu, [this] { QTimer::singleShot(0, &menu, &QMenu::close); });
  for (auto direction : {Qt::LeftToRight, Qt::RightToLeft}) {
    layout(direction);
    const auto opt = split.option();
    const auto main = style.subControlRect(QStyle::CC_ToolButton, &opt, QStyle::SC_ToolButton, &split);
    const auto arrow = style.subControlRect(QStyle::CC_ToolButton, &opt, QStyle::SC_ToolButtonMenu, &split);
    EXPECT_FALSE(main.intersects(arrow));
    EXPECT_EQ(main.united(arrow), split.rect());
    EXPECT_EQ(arrow.left() < main.left(), direction == Qt::RightToLeft);
    for (int column = 0; column < split.width(); ++column) {
      const QPoint point{column, main.center().y()};
      EXPECT_EQ(style.hitTestComplexControl(QStyle::CC_ToolButton, &opt, point, &split),
                main.contains(point) ? QStyle::SC_ToolButton : QStyle::SC_ToolButtonMenu);
    }
    QSignalSpy clicked(&split, &QToolButton::clicked);
    QSignalSpy shown(&menu, &QMenu::aboutToShow);
    QTest::mouseClick(&split, Qt::LeftButton, Qt::NoModifier, arrow.center());
    EXPECT_EQ(shown.count(), 1);
    EXPECT_EQ(clicked.count(), 0);
    QTest::mouseClick(&split, Qt::LeftButton, Qt::NoModifier, main.center());
    EXPECT_EQ(shown.count(), 1);
    EXPECT_EQ(clicked.count(), 1);
  }
}

TEST_P(ToolbarTest, SplitFeedbackStaysInsideActiveTarget) {
  for (auto direction : {Qt::LeftToRight, Qt::RightToLeft}) {
    layout(direction);
    auto opt = split.option();
    opt.state = QStyle::State_Enabled;
    const auto main = style.subControlRect(QStyle::CC_ToolButton, &opt, QStyle::SC_ToolButton, &split);
    const auto arrow = style.subControlRect(QStyle::CC_ToolButton, &opt, QStyle::SC_ToolButtonMenu, &split);
    const auto render = [&] {
      QImage image(opt.rect.size(), QImage::Format_ARGB32_Premultiplied);
      image.fill(Qt::transparent);
      QPainter painter(&image);
      style.drawComplexControl(QStyle::CC_ToolButton, &opt, &painter, &split);
      painter.end();
      return image;
    };
    const auto idle = render();
    // A split label should be centered just like the same label on an ordinary tool.
    const auto splitOpt = opt;
    opt = next.option();
    opt.state = QStyle::State_Enabled;
    const auto ordinary = render();
    EXPECT_EQ(idle.copy(main.adjusted(1, 0, -1, 0)), ordinary.copy(ordinary.rect().adjusted(1, 0, -1, 0)));
    opt = splitOpt;
    for (auto target : {QStyle::SC_ToolButton, QStyle::SC_ToolButtonMenu}) {
      opt.activeSubControls = target;
      opt.state = QStyle::State_Enabled | QStyle::State_MouseOver;
      const auto hover = render();
      opt.state |= QStyle::State_Sunken;
      const auto press = render();
      const auto other = target == QStyle::SC_ToolButton ? arrow : main;
      EXPECT_EQ(hover.copy(other), idle.copy(other));
      EXPECT_EQ(press.copy(other), idle.copy(other));
      EXPECT_NE(hover, idle);
      EXPECT_NE(press, hover);
    }
  }
}
INSTANTIATE_TEST_SUITE_P(FontPoints, ToolbarTest, testing::Values(10, 16));
}  // namespace
