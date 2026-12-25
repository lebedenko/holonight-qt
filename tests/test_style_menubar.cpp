// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "../style/holonightstyle.h"

#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QStyleOption>
#include <QTest>
#include <QToolBar>

#include <gtest/gtest.h>

namespace {
class MnemonicStyle : public HoloniightStyle {
 public:
  bool underline = true;

  int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                QStyleHintReturn* data) const override {
    return hint == SH_UnderlineShortcut ? static_cast<int>(underline)
                                        : HoloniightStyle::styleHint(hint, option, widget, data);
  }
};

class MenuBarTest : public testing::TestWithParam<int> {
 protected:
  MnemonicStyle style;
  QMainWindow window;
  QMenuBar* bar = window.menuBar();
  QToolBar* tools = window.addToolBar("Tools");
  QLineEdit* editor = new QLineEdit(&window);
  QMenu* file = bar->addMenu("&File");
  QMenu* edit = bar->addMenu("&Edit");
  QAction* disabled = bar->addAction("Save && Close");

  void SetUp() override {
    window.setCentralWidget(editor);
    bar->setNativeMenuBar(false);
    window.setPalette(style.standardPalette());
    for (auto* widget : QList<QWidget*>{bar, tools, file, edit}) {
      widget->setStyle(&style);
    }
    file->addAction("&Open");
    edit->addAction("&Copy");
    disabled->setEnabled(false);
    tools->addAction("Open");
    window.setFont(QFont{"Inter", GetParam()});
    window.resize(480, 160);
    window.show();
    window.activateWindow();
    editor->setFocus();
    QApplication::processEvents();
  }
};

TEST_P(MenuBarTest, OneContinuousSeparatorAndRoundedOpenItem) {
  for (auto direction : {Qt::LeftToRight, Qt::RightToLeft}) {
    window.setLayoutDirection(direction);
    QApplication::processEvents();
    ASSERT_EQ(tools->y(), bar->geometry().bottom() + 1);
    const auto rect = bar->actionGeometry(file->menuAction());
    const auto background = bar->palette().color(QPalette::Window);
    const auto idle = bar->grab().toImage();
    const auto scale = idle.devicePixelRatio();
    for (int column = 0; column < idle.width(); ++column) {
      ASSERT_EQ(idle.pixelColor(column, idle.height() - 1), bar->palette().color(QPalette::Mid));
      ASSERT_EQ(idle.pixelColor(column, qFloor(rect.bottom() * scale)), background);
    }
    // The adjoining toolbar must not add Fusion's bright rule below the separator.
    const auto rows = window.grab().toImage();
    EXPECT_EQ(rows.pixelColor(rows.width() / 2, qRound(tools->y() * scale)), background);
    QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, rect.center());
    ASSERT_TRUE(file->isVisible());
    const auto open = bar->grab().toImage();
    EXPECT_EQ(open.pixelColor(rect.topLeft() * scale), background);
    EXPECT_EQ(open.pixelColor(QPoint(rect.left() + 3, rect.center().y()) * scale),
              bar->palette().color(QPalette::Highlight));
    QTest::keyClick(file, Qt::Key_Escape);
    QTest::keyClick(bar, Qt::Key_Escape);
  }
}

TEST_P(MenuBarTest, ToolbarRuleRequiresAdjacentVisibleMatchingMenuBar) {
  MnemonicStyle otherStyle;
  for (auto direction : {Qt::LeftToRight, Qt::RightToLeft}) {
    window.setLayoutDirection(direction);
    QApplication::processEvents();
    const int adjacent = bar->geometry().bottom() + 1;
    ASSERT_EQ(tools->y(), adjacent);
    QStyleOptionToolBar option;
    option.initFrom(tools);
    option.state |= QStyle::State_Horizontal;
    option.toolBarArea = Qt::TopToolBarArea;
    const auto render = [&](const QStyle* renderer) {
      QImage image(option.rect.size(), QImage::Format_ARGB32_Premultiplied);
      image.fill(Qt::transparent);
      QPainter painter(&image);
      renderer->drawControl(QStyle::CE_ToolBar, &option, &painter, tools);
      painter.end();
      return image;
    };

    const auto fusion = render(style.baseStyle());
    const auto joined = render(&style);
    ASSERT_NE(joined, fusion);
    const auto belowEdge = option.rect.adjusted(0, 1, 0, 0);
    EXPECT_EQ(joined.copy(belowEdge), fusion.copy(belowEdge));

    tools->move(tools->x(), adjacent + 1);
    EXPECT_EQ(render(&style), fusion);
    tools->move(tools->x(), adjacent);
    bar->setStyle(&otherStyle);
    EXPECT_EQ(render(&style), fusion);
    bar->setStyle(&style);
    bar->hide();
    tools->move(tools->x(), bar->geometry().bottom() + 1);
    EXPECT_EQ(render(&style), fusion);
    bar->show();
  }
}

TEST_P(MenuBarTest, KeyboardNavigationAndFocusRestoration) {
  for (auto direction : {Qt::LeftToRight, Qt::RightToLeft}) {
    window.setLayoutDirection(direction);
    ASSERT_TRUE(editor->hasFocus());
    QTest::keyClick(editor, Qt::Key_Alt);
    ASSERT_EQ(bar->activeAction(), file->menuAction());
    QTest::keyClick(bar, direction == Qt::LeftToRight ? Qt::Key_Right : Qt::Key_Left);
    EXPECT_EQ(bar->activeAction(), edit->menuAction());
    QTest::keyClick(bar, Qt::Key_Escape);
    EXPECT_TRUE(editor->hasFocus());
    QTest::keyClick(editor, Qt::Key_F, Qt::AltModifier);
    ASSERT_TRUE(file->isVisible());
    QTest::keyClick(file, Qt::Key_Escape);
    EXPECT_FALSE(file->isVisible());
    QTest::keyClick(bar, Qt::Key_Escape);
    EXPECT_TRUE(editor->hasFocus());
  }
}

TEST_P(MenuBarTest, HighlightAndLabelFollowStateAndPalette) {
  QStyleOptionMenuItem item;
  item.initFrom(bar);
  item.rect = QRect(0, 0, 220, bar->height());
  item.text = disabled->text();
  item.palette.setColor(QPalette::Highlight, Qt::green);
  item.palette.setColor(QPalette::HighlightedText, Qt::black);
  item.palette.setColor(QPalette::Disabled, QPalette::ButtonText, Qt::red);
  const auto render = [&](QStyle::State state) {
    item.state = state;
    QImage image(item.rect.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setFont(bar->font());
    style.drawControl(QStyle::CE_MenuBarItem, &item, &painter, bar);
    painter.end();
    return image;
  };

  const auto hover = render(QStyle::State_Enabled | QStyle::State_Selected);
  EXPECT_EQ(hover.pixelColor(0, 0), Qt::transparent);
  EXPECT_EQ(hover.pixelColor(4, item.rect.center().y()), Qt::green);
  EXPECT_EQ(render(QStyle::State_Enabled | QStyle::State_Sunken), hover);
  EXPECT_NE(render(QStyle::State_Enabled | QStyle::State_Selected | QStyle::State_HasFocus), hover);

  // A doubled ampersand remains literal even when mnemonic underlines are hidden.
  QImage expected(item.rect.size(), QImage::Format_ARGB32_Premultiplied);
  expected.fill(Qt::transparent);
  QPainter painter(&expected);
  painter.setFont(bar->font());
  painter.setPen(Qt::red);
  painter.drawText(item.rect, Qt::AlignCenter | Qt::TextSingleLine, "Save & Close");
  painter.end();
  EXPECT_EQ(render(QStyle::State_Selected), expected);

  style.underline = false;
  EXPECT_EQ(render(QStyle::State_Selected), expected);
  item.text = "&File";
  const auto hidden = render(QStyle::State_Enabled);
  style.underline = true;
  EXPECT_NE(render(QStyle::State_Enabled), hidden);

  QPixmap icon(16, 16);
  icon.fill(Qt::blue);
  item.icon.addPixmap(icon);
  icon.fill(Qt::yellow);
  item.icon.addPixmap(icon, QIcon::Disabled);
  EXPECT_EQ(render(QStyle::State_Enabled).pixelColor(item.rect.center()), Qt::blue);
  EXPECT_EQ(render(QStyle::State_None).pixelColor(item.rect.center()), Qt::yellow);
}

INSTANTIATE_TEST_SUITE_P(Fonts, MenuBarTest, testing::Values(10, 16));
}  // namespace
