// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonightstyle.h"

#include <QDockWidget>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QScrollBar>
#include <QTest>
#include <QToolBar>
#include <QVBoxLayout>

#include <gtest/gtest.h>

namespace {
class ResizeTest : public testing::TestWithParam<std::tuple<int, Qt::LayoutDirection>> {};

TEST_P(ResizeTest, RestoresLayoutAndKeepsFocusAndSelection) {
  const auto [points, direction] = GetParam();
  HoloniightStyle style;
  QMainWindow window;
  window.setLayoutDirection(direction);
  window.setFont(QFont{"Inter", points});
  window.setPalette(style.standardPalette());
  auto* toolbar = window.addToolBar("Actions");
  auto* action = toolbar->addAction("Open");
  auto* dock = new QDockWidget("Details", &window);
  auto* label = new QLabel("Selected item");
  dock->setWidget(label);
  window.addDockWidget(Qt::RightDockWidgetArea, dock);
  auto* page = new QWidget;
  window.setCentralWidget(page);
  auto* layout = new QVBoxLayout(page);
  auto* edit = new QLineEdit("Search");
  auto* list = new QListWidget;
  layout->addWidget(edit);
  layout->addWidget(list);
  list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  auto* bar = list->verticalScrollBar();
  window.setStyle(&style);
  for (auto* child : window.findChildren<QWidget*>()) {
    child->setStyle(&style);
  }
  window.resize(900, 680);
  window.show();
  edit->setFocus();
  edit->selectAll();
  QApplication::processEvents();

  // Fit ten rows at full height, with enough overflow to require scrolling when reduced.
  const int height = (list->viewport()->height() - 20) / 10;
  ASSERT_GE(height, list->fontMetrics().height());
  for (int row = 0; row < 10; ++row) {
    auto* item = new QListWidgetItem("Folder", list);
    item->setSizeHint({120, height});
  }
  list->setCurrentRow(2);
  QApplication::processEvents();
  const auto geometry = [&] {
    return QList<QRect>{
        toolbar->geometry(), dock->geometry(), page->geometry(),
        edit->geometry(),    list->geometry(), list->viewport()->geometry(),
    };
  };
  const auto initial = geometry();
  ASSERT_FALSE(bar->isVisible());
  for (int cycle = 0; cycle < 3; ++cycle) {
    for (int step = 1; step <= 40; ++step) {
      const int depth = 20 - qAbs(20 - step);
      const QSize size(900 - (depth * 6), 680 - (depth * 4));
      window.resize(size);
      QApplication::processEvents();
      ASSERT_EQ(window.size(), size);
      EXPECT_TRUE(edit->hasFocus());
      EXPECT_EQ(edit->selectedText(), "Search");
      EXPECT_EQ(list->currentRow(), 2);
      EXPECT_TRUE(list->item(2)->isSelected());
      EXPECT_TRUE(list->viewport()->rect().contains(list->visualItemRect(list->item(2))));
      EXPECT_TRUE(toolbar->rect().contains(toolbar->actionGeometry(action)));
      EXPECT_TRUE(window.rect().contains(dock->geometry()));
      EXPECT_FALSE(dock->geometry().intersects(page->geometry()));
      EXPECT_TRUE(page->rect().contains(edit->geometry()));
      EXPECT_FALSE(edit->geometry().intersects(list->geometry()));
      EXPECT_GE(edit->height(), edit->sizeHint().height());
      EXPECT_GE(label->width(), label->sizeHint().width());
      EXPECT_EQ(bar->isVisible(), bar->maximum() > 0);
      if (depth == 20) {
        ASSERT_TRUE(bar->isVisible());
        EXPECT_EQ(bar->width(), style.pixelMetric(QStyle::PM_ScrollBarExtent));
        bar->triggerAction(QAbstractSlider::SliderSingleStepAdd);
        EXPECT_GT(bar->value(), 0);
      }
    }
    EXPECT_FALSE(bar->isVisible());
    EXPECT_EQ(bar->value(), 0);
    EXPECT_EQ(geometry(), initial);
  }
}

INSTANTIATE_TEST_SUITE_P(Widgets, ResizeTest,
                         testing::Combine(testing::Values(10, 16), testing::Values(Qt::LeftToRight, Qt::RightToLeft)));
}  // namespace
