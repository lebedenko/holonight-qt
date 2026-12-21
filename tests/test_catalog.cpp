// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonight/theme_catalog.h"

#include <QDir>

#include <gtest/gtest.h>

TEST(ThemeCatalog, InstalledSchemesMatchVariantsAndFiles) {
  auto expected = QStringLiteral(SCHEME_IDS).split(',');
  QStringList variants;
  for (const auto& variant : Holonight::themeVariants()) {
    variants.append(variant.id);
  }
  variants.sort();
  expected.sort();
  EXPECT_EQ(variants, expected);
  for (auto& scheme : expected) {
    scheme += ".colors";
  }
  // The legacy unversioned file is checked in but is not a catalog variant.
  expected.append("holonight.colors");
  expected.sort();
  EXPECT_EQ(QDir(QStringLiteral(SCHEME_DIR)).entryList({"*.colors"}, QDir::Files, QDir::Name), expected);
}
