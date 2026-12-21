// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
#include <QCoreApplication>
#include <QFile>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTest>

#include <array>
#include <gtest/gtest.h>
#include <holonight/input.h>
#include <holonight/navigation.h>
using namespace Holonight;
using C = NavigationCommand;
TEST(Navigation, ProfilesModifiersAndCounts) {
  NavigationInterpreter keys;
  EXPECT_FALSE(keys.route("j", false).consumed());
  EXPECT_FALSE(keys.route("g", false).consumed());
  EXPECT_EQ(keys.route("ArrowDown", false).command, C::Next);
  EXPECT_EQ(keys.route("Ctrl+H", false, false, true).command, C::ToggleHidden);
  EXPECT_EQ(keys.route("Ctrl+H", true, false, true).command, C::PanelLeft);
  EXPECT_EQ(keys.route("2", true).command, C::Pending);
  EXPECT_EQ(keys.route("3", true).command, C::Pending);
  EXPECT_EQ(keys.route("j", true).count, 23);
  EXPECT_EQ(keys.route("j", true).count, 1);
  EXPECT_EQ(keys.route("0", true).command, C::Pending);
  EXPECT_EQ(keys.route("j", true).count, 0);
  for (int index = 0; index < 20; ++index) {
    keys.route("9", true);
  }
  EXPECT_EQ(keys.route("k", true).count, INT_MAX);
  EXPECT_TRUE(NavigationInterpreter::keyName(Qt::Key_J, "j", Qt::AltModifier).isEmpty());
  EXPECT_TRUE(NavigationInterpreter::keyName(Qt::Key_J, "j", Qt::ControlModifier | Qt::ShiftModifier).isEmpty());
  EXPECT_EQ(NavigationInterpreter::keyName(Qt::Key_J, "j", Qt::ControlModifier), "Ctrl+J");
}
TEST(Navigation, SequencesAndCancellation) {
  NavigationInterpreter keys;
  EXPECT_EQ(keys.route("g", true).command, C::Pending);
  EXPECT_EQ(keys.route("g", true).command, C::First);
  keys.route("g", true);
  keys.reset();
  EXPECT_EQ(keys.route("g", true).command, C::Pending);
  keys.route("Escape", true);
  keys.route("5", true);
  keys.route(" ", true);
  EXPECT_EQ(keys.route("j", true).count, 1);
  EXPECT_EQ(keys.route("g", true).command, C::Pending);
  QTest::qWait(610);  // Expire the pending key chord.
  EXPECT_EQ(keys.route("g", true).command, C::Pending);
  keys.route("g", false);
  EXPECT_EQ(keys.route("g", true).command, C::Pending);
}
TEST(Navigation, BoundariesGridAndVariablePages) {
  NavigationAdapter adapter{
      .count = 8,
      .columns = 1,
      .viewportHeight = 100,
      .rect =
          [](int index) {
            const std::array tops = {0, 20, 40, 120, 140, 160, 250, 270};
            return QRectF(0, tops.at(static_cast<std::size_t>(index)), 1, 20);
          },
  };
  EXPECT_EQ(navigationTarget(1, {C::HalfPageDown}, adapter), 3);
  EXPECT_EQ(navigationTarget(3, {C::HalfPageUp}, adapter), 2);
  EXPECT_EQ(navigationTarget(7, {C::Next, INT_MAX}, adapter), 7);
  EXPECT_EQ(navigationTarget(0, {C::Previous, INT_MAX}, adapter), 0);
  adapter.columns = 3;
  EXPECT_EQ(navigationTarget(2, {C::Next}, adapter), 5);
  EXPECT_EQ(navigationTarget(5, {C::Next}, adapter), 7);
  adapter.count = 0;
  EXPECT_EQ(navigationTarget(0, {C::Last}, adapter), -1);
}
TEST(Navigation, IdentityReorderRemovalAndEmpty) {
  NavigationCursor cursor;
  cursor.reconcile({"a", "b", "c", "d"});
  cursor.setIndex(1);
  cursor.reconcile({"d", "c", "b", "a"});
  EXPECT_EQ(cursor.index(), 2);
  EXPECT_EQ(cursor.identity(), "b");
  cursor.reconcile({"d", "c", "a"});
  EXPECT_EQ(cursor.identity(), "a");
  cursor.reconcile({});
  EXPECT_EQ(cursor.index(), -1);
  cursor.reconcile({"new"});
  EXPECT_EQ(cursor.index(), 0);
}
TEST(Input, InvalidUpdatesRetainLastValidProfile) {
  int argc = 1;
  QByteArray name("navigation-test");
  std::array<char*, 2> argv{name.data(), nullptr};
  QCoreApplication app(argc, argv.data());
  QTemporaryDir directory;
  const QString path = directory.filePath("config.toml");
  InputPreferences preferences(path);
  EXPECT_FALSE(preferences.vimNavigation());
  EXPECT_FALSE(QFile::exists(path));
  auto write = [&](const QByteArray& bytes) {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(bytes);
  };
  write("[input]\nnavigation = 'vim-navigation'\n");
  EXPECT_TRUE(preferences.reload());
  EXPECT_TRUE(preferences.vimNavigation());
  write("[input]\nnavigation = 'invalid'\n");
  EXPECT_FALSE(preferences.reload());
  EXPECT_FALSE(preferences.diagnostics().isEmpty());
  EXPECT_TRUE(preferences.vimNavigation());
  write("[input]\nnavigation = [\n");
  EXPECT_FALSE(preferences.reload());
  EXPECT_FALSE(preferences.diagnostics().isEmpty());
  EXPECT_TRUE(preferences.vimNavigation());
  write("# Shell-only preferences\n[bar.workspaces]\ncount = 7\n");
  EXPECT_TRUE(preferences.reload());
  EXPECT_FALSE(preferences.vimNavigation());
  EXPECT_TRUE(preferences.diagnostics().isEmpty());
  QFile::remove(path);
  EXPECT_TRUE(preferences.reload());
  EXPECT_TRUE(preferences.diagnostics().isEmpty());
  EXPECT_FALSE(preferences.vimNavigation());
  QSaveFile replacement(path);
  ASSERT_TRUE(replacement.open(QIODevice::WriteOnly));
  replacement.write("[input]\nnavigation = 'vim-navigation'\n");
  ASSERT_TRUE(replacement.commit());
  EXPECT_TRUE(QTest::qWaitFor([&] { return preferences.vimNavigation(); }));
  QFile::remove(path);
  EXPECT_TRUE(QTest::qWaitFor([&] { return !preferences.vimNavigation(); }));
}

TEST(Navigation, EveryVimBindingIsProfileGated) {
  const std::array bindings{
      std::pair{"h", C::Parent},
      std::pair{"j", C::Next},
      std::pair{"k", C::Previous},
      std::pair{"l", C::Open},
      std::pair{"G", C::Last},
      std::pair{"Ctrl+U", C::HalfPageUp},
      std::pair{"Ctrl+D", C::HalfPageDown},
      std::pair{"Ctrl+J", C::PanelDown},
      std::pair{"Ctrl+K", C::PanelUp},
      std::pair{".", C::ToggleHidden},
      std::pair{"g", C::Pending},
      std::pair{"2", C::Pending},
  };
  for (const auto& [key, command] : bindings) {
    SCOPED_TRACE(key);
    NavigationInterpreter interpreter;
    EXPECT_FALSE(interpreter.route(key, false, false, true).consumed());
    EXPECT_EQ(interpreter.route(key, true, false, true).command, command);
  }
  NavigationInterpreter interpreter;
  EXPECT_EQ(interpreter.route("Ctrl+H", false, false, true).command, C::ToggleHidden);
  EXPECT_EQ(interpreter.route("Ctrl+L", false, false, true).command, C::EditLocation);
  EXPECT_EQ(interpreter.route("Ctrl+H", true, false, true).command, C::PanelLeft);
  EXPECT_EQ(interpreter.route("Ctrl+L", true, false, true).command, C::PanelRight);
}
