// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "../style/holonightstyle.h"
#include "appearance_runtime.h"
#include "themeresolver.h"

#include <QCheckBox>
#include <QPushButton>
#include <QRadioButton>
#include <QStyleOptionButton>
#include <QTabBar>
#include <QTabWidget>
#include <QTest>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <gtest/gtest.h>

namespace {
class KeyboardTest : public testing::TestWithParam<std::tuple<int, Qt::LayoutDirection>> {
 protected:
  HoloniightStyle style;
  QWidget window;
  QVBoxLayout layout{&window};
  QPushButton before{"Before"};
  QPushButton after{"After"};

  void showControl(QWidget& control) {
    window.setFont(QFont{"Inter", std::get<0>(GetParam())});
    window.setLayoutDirection(std::get<1>(GetParam()));
    window.setPalette(style.standardPalette());
    for (auto* widget : QList<QWidget*>{&before, &control, &after}) {
      widget->setStyle(&style);
      layout.addWidget(widget);
    }
    control.setFixedSize(control.sizeHint().expandedTo(control.minimumSize()));
    window.show();
    QApplication::processEvents();
    before.setFocus();
  }

  void verifyIndicator(QAbstractButton* button) {
    SCOPED_TRACE(button->text().toStdString());
    showControl(*button);
    QStyleOptionButton option;
    option.initFrom(button);
    option.text = button->text();
    auto* check = qobject_cast<QCheckBox*>(button);
    const bool exclusive = check == nullptr;
    const auto indicator = style.subElementRect(
        exclusive ? QStyle::SE_RadioButtonIndicator : QStyle::SE_CheckBoxIndicator, &option, button);
    const auto contents =
        style.subElementRect(exclusive ? QStyle::SE_RadioButtonContents : QStyle::SE_CheckBoxContents, &option, button);
    EXPECT_FALSE(contents.intersects(indicator));
    EXPECT_GE(contents.width(), button->fontMetrics().horizontalAdvance(button->text()));
    const auto focus = Holonight::ThemeResolver::resolve(Holonight::sharedAppearanceReader()->appearance()).borderFocus;
    const auto hasRing = [&] {
      const auto image = button->grab().toImage();
      // Sample the center of each stroke, allowing for antialiased curves.
      const QRectF bounds = QRectF(indicator).adjusted(1, 1, -1, -1);
      const auto center = bounds.center();
      const std::array samples{
          QPointF{bounds.left(), center.y()},
          QPointF{bounds.right(), center.y()},
          QPointF{center.x(), bounds.top()},
          QPointF{center.x(), bounds.bottom()},
      };
      return std::ranges::all_of(samples, [&](const QPointF& point) {
        const auto pixel = (point * image.devicePixelRatio() - QPointF{0.5, 0.5}).toPoint();
        const auto ink = image.pixelColor(pixel);
        return std::abs(ink.red() - focus.red()) <= 30 && std::abs(ink.green() - focus.green()) <= 30 &&
               std::abs(ink.blue() - focus.blue()) <= 30;
      });
    };
    QTest::keyClick(&before, Qt::Key_Tab);
    ASSERT_TRUE(button->hasFocus());
    EXPECT_TRUE(hasRing());
    const auto uncheckedImage = button->grab().toImage();
    QTest::keyClick(button, Qt::Key_Space);
    EXPECT_TRUE(button->isChecked());
    EXPECT_TRUE(hasRing());
    const auto checkedImage = button->grab().toImage();
    EXPECT_NE(checkedImage, uncheckedImage);
    if (check != nullptr) {
      check->setCheckState(Qt::PartiallyChecked);
      EXPECT_TRUE(hasRing());
      EXPECT_NE(check->grab().toImage(), checkedImage);
      EXPECT_NE(check->grab().toImage(), uncheckedImage);
    }
    EXPECT_EQ(button->size(), button->sizeHint());
    QTest::keyClick(button, Qt::Key_Tab);
    ASSERT_TRUE(after.hasFocus());
    EXPECT_FALSE(hasRing());
    QTest::keyClick(&after, Qt::Key_Backtab);
    ASSERT_TRUE(button->hasFocus());
    EXPECT_TRUE(hasRing());
    before.setFocus();
    button->setChecked(false);
    QTest::mouseClick(window.windowHandle(), Qt::LeftButton, Qt::NoModifier, button->pos() + indicator.center());
    EXPECT_TRUE(button->isChecked());
    EXPECT_FALSE(hasRing());
    button->setEnabled(false);
    EXPECT_FALSE(hasRing());
  }
};

TEST_P(KeyboardTest, RadioFocus) {
  QRadioButton radio{"Default printer"};
  verifyIndicator(&radio);
}

TEST_P(KeyboardTest, CheckboxFocus) {
  QCheckBox check{"Print in color"};
  verifyIndicator(&check);
}

TEST_P(KeyboardTest, TabNavigation) {
  QTabWidget tabs;
  auto* bar = tabs.tabBar();
  bar->setStyle(&style);
  tabs.addTab(new QWidget, "General");
  tabs.addTab(new QWidget, "Appearance");
  // Give the pages room for both labels without triggering Qt scroll buttons.
  tabs.setMinimumSize(400, 120);
  showControl(tabs);
  const bool mirrored = bar->isRightToLeft();
  const auto first = bar->tabRect(0);
  const auto second = bar->tabRect(1);
  EXPECT_EQ(first.left() > second.left(), mirrored);
  for (int index = 0; index < tabs.count(); ++index) {
    const auto rect = bar->tabRect(index);
    EXPECT_TRUE(bar->rect().contains(rect));
    EXPECT_GE(rect.width(), bar->fontMetrics().horizontalAdvance(bar->tabText(index)));
    EXPECT_GE(rect.height(), bar->fontMetrics().height());
  }
  const auto idle = bar->grab(first).toImage();
  QTest::keyClick(&before, Qt::Key_Tab);
  ASSERT_TRUE(bar->hasFocus());
  EXPECT_NE(bar->grab(first).toImage(), idle);
  QTest::keyClick(bar, mirrored ? Qt::Key_Left : Qt::Key_Right);
  EXPECT_EQ(tabs.currentIndex(), 1);
  const auto focused = bar->grab(second).toImage();
  QTest::keyClick(bar, Qt::Key_Tab);
  ASSERT_TRUE(after.hasFocus());
  EXPECT_NE(bar->grab(second).toImage(), focused);
  QTest::keyClick(&after, Qt::Key_Backtab);
  ASSERT_TRUE(bar->hasFocus());
  EXPECT_EQ(bar->grab(second).toImage(), focused);
  EXPECT_EQ(bar->tabRect(0), first);
  EXPECT_EQ(bar->tabRect(1), second);
  QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, first.center());
  EXPECT_EQ(tabs.currentIndex(), 0);
}

INSTANTIATE_TEST_SUITE_P(Inter, KeyboardTest,
                         testing::Combine(testing::Values(10, 16), testing::Values(Qt::LeftToRight, Qt::RightToLeft)));
}  // namespace
