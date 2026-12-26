// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonightstyle.h"

#include <QHeaderView>
#include <QListWidget>
#include <QScrollBar>
#include <QStyleOptionViewItem>
#include <QTableWidget>
#include <QTest>
#include <QTreeWidget>

#include <gtest/gtest.h>

namespace {
class ItemStyle : public HoloniightStyle {
 public:
  mutable QStyleOptionViewItem selected;

  void drawControl(ControlElement element, const QStyleOption* option, QPainter* painter,
                   const QWidget* widget) const override {
    if (element == CE_ItemViewItem && option->state.testFlag(State_Selected)) {
      if (const auto* item = qstyleoption_cast<const QStyleOptionViewItem*>(option)) {
        selected = *item;
      }
    }
    HoloniightStyle::drawControl(element, option, painter, widget);
  }
};

class ItemViewTest : public testing::TestWithParam<std::tuple<int, Qt::LayoutDirection>> {
 protected:
  ItemStyle style;

  void exercise(QAbstractItemView& view) {
    const auto [points, direction] = GetParam();
    view.setFont(QFont{"Inter", points});
    view.setLayoutDirection(direction);
    view.setPalette(style.standardPalette());
    view.setStyle(&style);
    auto* bar = view.verticalScrollBar();
    bar->setStyle(&style);
    view.setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    view.setIconSize({16, 16});
    view.resize(380, 180);
    auto* model = view.model();
    QPixmap icon(16, 16);
    icon.fill(Qt::magenta);
    for (int row = 0; row < 48; ++row) {
      const auto index = model->index(row, 0);
      ASSERT_TRUE(model->setData(index, "Folder", Qt::DisplayRole));
      ASSERT_TRUE(model->setData(index, QIcon(icon), Qt::DecorationRole));
      ASSERT_TRUE(model->setData(index, Qt::Unchecked, Qt::CheckStateRole));
    }
    view.show();
    view.setFocus();
    view.setCurrentIndex(model->index(0, 0));
    QApplication::processEvents();
    for (int step = 0; step < 16; ++step) {
      QTest::keyClick(&view, Qt::Key_Down);
    }
    const auto target = model->index(16, 0);
    ASSERT_EQ(view.currentIndex(), target);
    ASSERT_TRUE(view.selectionModel()->isSelected(target));
    ASSERT_GT(bar->value(), 0);
    auto* viewport = view.viewport();
    const auto unchecked = viewport->grab().toImage();
    ASSERT_EQ(style.selected.index, target);
    const auto rect = [&](QStyle::SubElement part) { return style.subElementRect(part, &style.selected, &view); };
    const QRect check = rect(QStyle::SE_ItemViewItemCheckIndicator);
    const QRect decoration = rect(QStyle::SE_ItemViewItemDecoration);
    const QRect text = rect(QStyle::SE_ItemViewItemText);
    for (const auto& part : {check, decoration, text}) {
      ASSERT_TRUE(part.isValid());
      EXPECT_TRUE(view.visualRect(target).contains(part));
      EXPECT_LE(qAbs(part.center().y() - check.center().y()), 1);
    }
    EXPECT_GE(text.width(), view.fontMetrics().horizontalAdvance("Folder"));
    if (direction == Qt::LeftToRight) {
      EXPECT_LT(check.right(), decoration.left());
      EXPECT_LT(decoration.right(), text.left());
    } else {
      EXPECT_GT(check.left(), decoration.right());
      EXPECT_GT(decoration.left(), text.right());
    }

    const auto crop = [&](const QImage& image, QRect area) {
      return image.copy(QTransform::fromScale(image.devicePixelRatio(), image.devicePixelRatio()).mapRect(area));
    };
    QTest::mouseClick(viewport, Qt::LeftButton, {}, check.center());
    EXPECT_EQ(target.data(Qt::CheckStateRole).toInt(), Qt::Checked);
    const auto checked = viewport->grab().toImage();
    EXPECT_NE(crop(unchecked, check), crop(checked, check));
    model->setData(target, "Sample", Qt::DisplayRole);
    icon.fill(Qt::cyan);
    model->setData(target, QIcon(icon), Qt::DecorationRole);
    const auto changed = viewport->grab().toImage();
    EXPECT_NE(crop(checked, decoration), crop(changed, decoration));
    EXPECT_NE(crop(checked, text), crop(changed, text));

    const int before = bar->value();
    QTest::mouseClick(bar, Qt::LeftButton, {}, {bar->width() / 2, bar->height() - 8});
    EXPECT_GT(bar->value(), before);
    QTest::keyClick(bar, Qt::Key_Home);
    EXPECT_EQ(bar->value(), 0);
    EXPECT_FALSE(viewport->rect().intersects(view.visualRect(target)));
    EXPECT_TRUE(view.selectionModel()->isSelected(target));
    view.scrollTo(target, QAbstractItemView::PositionAtCenter);
    EXPECT_TRUE(viewport->rect().contains(view.visualRect(target)));
    EXPECT_EQ(target.data(Qt::CheckStateRole).toInt(), Qt::Checked);
    QTest::keyClick(&view, Qt::Key_Up);
    EXPECT_EQ(view.currentIndex(), model->index(15, 0));
    EXPECT_FALSE(view.selectionModel()->isSelected(target));
  }
};

TEST_P(ItemViewTest, List) {
  QListWidget list;
  for (int row = 0; row < 48; ++row) {
    list.addItem(QString{});
  }
  exercise(list);
}

TEST_P(ItemViewTest, Tree) {
  QTreeWidget tree;
  for (int row = 0; row < 48; ++row) {
    new QTreeWidgetItem(&tree);
  }
  exercise(tree);
}

TEST_P(ItemViewTest, Table) {
  QTableWidget table(48, 1);
  table.setColumnWidth(0, 300);
  table.verticalHeader()->setDefaultSectionSize(40);
  exercise(table);
}

INSTANTIATE_TEST_SUITE_P(Inter, ItemViewTest,
                         testing::Combine(testing::Values(10, 16), testing::Values(Qt::LeftToRight, Qt::RightToLeft)));
}  // namespace
