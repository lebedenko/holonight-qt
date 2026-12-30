# Command palette search

With the installed Search target, the palette builds a small index from visible
commands when the query changes. The command ID is stable. Title, alias, keyword,
ID and category weights are 40, 25, 10, 5 and 0. Exact aliases and literal title
matches retain the existing higher tiers. Shared results supply title highlights
and ranked fuzzy candidates. Equal scores keep registration order. Disabled rows
remain visible and keyboard navigation selects enabled commands only.

Activation is the successful dispatch of a visible, enabled command. No history
is recorded by the shared control. The standalone build without Search keeps
the original scoring. Verify the Core isolation and installed-package tests,
including `look quick`, `preview qlk`, exact alias `q` and disabled commands.
