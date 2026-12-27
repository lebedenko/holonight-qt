// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonightstyle.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QLineEdit>
#include <QMenu>
#include <QScreen>
#include <QSignalSpy>
#include <QStandardItemModel>
#include <QTest>

#include <gtest/gtest.h>

namespace {
class PopupTest : public testing::TestWithParam<std::tuple<int, Qt::LayoutDirection>> {
 protected:
  HoloniightStyle style;
  QWidget window;
  QLineEdit editor{&window};

  void SetUp() override {
    const auto [points, direction] = GetParam();
    window.setFont(QFont{"Inter", points});
    window.setLayoutDirection(direction);
    window.setPalette(style.standardPalette());
    window.resize(320, 140);
    window.show();
    window.activateWindow();
    editor.setFocus();
    QApplication::processEvents();
  }

  void configure(QWidget& widget) {
    widget.setStyle(&style);
    widget.setFont(window.font());
    widget.setLayoutDirection(window.layoutDirection());
    widget.setPalette(window.palette());
  }

  static void checkPopup(QWidget* popup) {
    QApplication::processEvents();
    ASSERT_EQ(QApplication::activePopupWidget(), popup);
    ASSERT_TRUE(popup->isVisible());
    EXPECT_TRUE(popup->screen()->availableGeometry().contains(popup->frameGeometry()));
  }

  static QImage capture(QWidget* widget, const QRect& rect) {
    const auto image = widget->grab().toImage();
    const auto scale = image.devicePixelRatio();
    return image.copy(QTransform::fromScale(scale, scale).mapRect(rect));
  }
};

TEST_P(PopupTest, MenuNavigationAndCommit) {
  QMenu menu(&window);
  configure(menu);
  auto* first = menu.addAction("Open");
  auto* separator = menu.addSeparator();
  auto* disabled = menu.addAction("Unavailable");
  disabled->setEnabled(false);
  auto* toggle = menu.addAction("Show details");
  toggle->setCheckable(true);
  QSignalSpy triggered(&menu, &QMenu::triggered);
  QTest::mouseMove(window.windowHandle(), window.rect().center());
  menu.popup(window.screen()->availableGeometry().bottomRight() - QPoint(5, 5));
  checkPopup(&menu);
  const auto rect = menu.actionGeometry(first);
  const auto last = menu.actionGeometry(toggle);
  for (auto* action : menu.actions()) {
    const auto bounds = menu.actionGeometry(action);
    EXPECT_TRUE(menu.rect().contains(bounds));
    EXPECT_EQ(menu.actionAt(bounds.center()), action);
    if (action != separator) {
      EXPECT_GE(bounds.height(), menu.fontMetrics().height());
    }
  }
  const auto idle = capture(&menu, rect);
  QTest::keyClick(&menu, Qt::Key_Down);
  ASSERT_EQ(menu.activeAction(), first);
  const auto highlighted = capture(&menu, rect);
  EXPECT_NE(highlighted, idle);
  EXPECT_EQ(highlighted.pixelColor(0, highlighted.height() / 2), idle.pixelColor(0, idle.height() / 2));
  EXPECT_EQ(highlighted.pixelColor(highlighted.width() / 2, 0), idle.pixelColor(idle.width() / 2, 0));
  QTest::keyClick(&menu, Qt::Key_Down);
  ASSERT_EQ(menu.activeAction(), toggle);
  EXPECT_EQ(capture(&menu, rect), idle);
  const auto selected = capture(&menu, last);
  // QMenu ignores small initial motion near the cursor that opened it.
  for (auto* action : {toggle, disabled, separator, first}) {
    QTest::mouseMove(menu.windowHandle(), menu.actionGeometry(action).center());
  }
  QTest::mouseMove(menu.windowHandle(), rect.center() + QPoint(12, 0));
  EXPECT_EQ(menu.activeAction(), first);
  EXPECT_EQ(capture(&menu, rect), highlighted);
  EXPECT_NE(capture(&menu, last), selected);
  EXPECT_EQ(menu.actionGeometry(first), rect);
  QTest::mouseClick(&menu, Qt::LeftButton, {}, last.center());
  ASSERT_FALSE(menu.isVisible());
  EXPECT_TRUE(toggle->isChecked());
  EXPECT_EQ(triggered.count(), 1);
  EXPECT_TRUE(editor.hasFocus());

  menu.popup(window.mapToGlobal(window.rect().center()));
  checkPopup(&menu);
  QTest::mouseClick(&menu, Qt::LeftButton, {}, menu.actionGeometry(disabled).center());
  EXPECT_EQ(triggered.count(), 1);
  EXPECT_TRUE(toggle->isChecked());
  if (menu.isVisible()) {
    QTest::keyClick(&menu, Qt::Key_Escape);
  }
  EXPECT_TRUE(editor.hasFocus());
}

TEST_P(PopupTest, SubmenuAndDismissal) {
  QMenu menu(&window);
  configure(menu);
  auto* nested = menu.addMenu("More");
  configure(*nested);
  auto* action = nested->addAction("Nested action");
  QSignalSpy triggered(&menu, &QMenu::triggered);
  const auto anchor = window.mapToGlobal(window.rect().center());
  menu.popup(anchor);
  checkPopup(&menu);
  QTest::keyClick(&menu, Qt::Key_Down);
  QTest::keyClick(&menu, window.isRightToLeft() ? Qt::Key_Left : Qt::Key_Right);
  checkPopup(nested);
  EXPECT_EQ(nested->activeAction(), action);
  QTest::keyClick(nested, Qt::Key_Escape);
  checkPopup(&menu);
  EXPECT_EQ(menu.activeAction(), nested->menuAction());
  QTest::keyClick(&menu, Qt::Key_Escape);
  EXPECT_FALSE(menu.isVisible());
  EXPECT_TRUE(editor.hasFocus());
  menu.popup(anchor);
  checkPopup(&menu);
  QTest::mouseClick(&menu, Qt::LeftButton, {}, {-5, -5});
  EXPECT_FALSE(menu.isVisible());
  EXPECT_TRUE(editor.hasFocus());
  EXPECT_TRUE(triggered.isEmpty());
}

TEST_P(PopupTest, ComboNavigationAndCommit) {
  for (const bool editable : {false, true}) {
    SCOPED_TRACE(editable);
    QComboBox combo(&window);
    configure(combo);
    combo.setEditable(editable);
    combo.setGeometry(10, 50, 240, combo.sizeHint().height());
    combo.addItems({"First", "Disabled", "Last"});
    auto* model = qobject_cast<QStandardItemModel*>(combo.model());
    ASSERT_NE(model, nullptr);
    model->item(1)->setEnabled(false);
    auto* view = combo.view();
    configure(*view);
    auto* popup = view->window();
    configure(*popup);

    combo.show();
    combo.setFocus();
    QSignalSpy activated(&combo, &QComboBox::activated);
    QTest::keyClick(&combo, Qt::Key_Down, Qt::AltModifier);
    checkPopup(popup);
    const auto first = view->visualRect(model->index(0, 0));
    const auto last = view->visualRect(model->index(2, 0));
    // Qt's menu delegate may extend horizontally beyond the viewport.
    for (const auto& row : {first, last}) {
      const auto visible = row.intersected(view->viewport()->rect());
      EXPECT_EQ(visible.height(), row.height());
      EXPECT_GE(visible.width(), combo.fontMetrics().horizontalAdvance("Disabled"));
      EXPECT_TRUE(view->indexAt(visible.center()).isValid());
    }
    EXPECT_GE(first.height(), combo.fontMetrics().height());
    const auto initial = capture(view->viewport(), first.intersected(view->viewport()->rect()));
    QTest::keyClick(view, Qt::Key_Down);
    EXPECT_EQ(view->currentIndex().row(), 2);
    EXPECT_NE(capture(view->viewport(), first.intersected(view->viewport()->rect())), initial);
    EXPECT_EQ(combo.currentIndex(), 0);
    QTest::keyClick(view, Qt::Key_Escape);
    EXPECT_FALSE(popup->isVisible());
    EXPECT_TRUE(combo.hasFocus());
    EXPECT_EQ(combo.currentText(), "First");
    EXPECT_EQ(combo.currentIndex(), 0);
    EXPECT_TRUE(activated.isEmpty());

    combo.showPopup();
    checkPopup(popup);
    QTest::mouseMove(view->viewport(), first.intersected(view->viewport()->rect()).center());
    EXPECT_EQ(view->currentIndex().row(), 0);
    QTest::mouseMove(view->viewport(), last.intersected(view->viewport()->rect()).center());
    EXPECT_EQ(view->currentIndex().row(), 2);
    QTest::keyClick(view, Qt::Key_Return);
    EXPECT_EQ(combo.currentText(), "Last");
    EXPECT_EQ(activated.count(), 1);
    EXPECT_FALSE(popup->isVisible());
    combo.showPopup();
    checkPopup(popup);
    EXPECT_EQ(view->currentIndex().row(), 2);
    QTest::mouseClick(popup, Qt::LeftButton, {}, {-5, -5});
    EXPECT_FALSE(popup->isVisible());
    EXPECT_EQ(combo.currentIndex(), 2);
    EXPECT_EQ(activated.count(), 1);
    EXPECT_TRUE(combo.hasFocus());
  }
}

INSTANTIATE_TEST_SUITE_P(Inter, PopupTest,
                         testing::Combine(testing::Values(10, 16), testing::Values(Qt::LeftToRight, Qt::RightToLeft)));
}  // namespace
