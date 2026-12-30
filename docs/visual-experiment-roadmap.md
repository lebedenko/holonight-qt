# HoloNight Qt visual experiment roadmap

**Status · Approved for local experiments and review.** Record this roadmap in `docs/visual-experiment-roadmap.md`. Keep the experiment local to the Qt checkout. The only outputs before acceptance are the roadmap, disposable previews, and comparison results. Production changes, installation, publication, and delivery require explicit approval.

## Experiment sequence

1. **Capture the baseline.** Use the existing controls gallery and Widgets demo to show a spacious app chooser and a compact file picker. Include primary and neutral buttons, selected rows, thumbnails, search, and keyboard navigation. Save screenshots under an ignored build directory. Use both portal mockups as visual references.
2. **Compare accent and dividers.** Test HoloNight Dark’s current `#5EA2FF` against `#3A81F2` and `#427EEB`, approximate averages from the mockups’ Open buttons. Compare `borderSubtle` with `borderPassive` on internal dividers. Show each change independently, then together. Preserve the four surface levels and explicit accent overrides.
3. **Compare focus and search treatments.** Try a restrained glow around the existing keyboard ring on cards and thumbnails. Keep committed rows solid and distinguishable from the keyboard cursor. Compare the muted search icon with an accent icon during editing or when a query is present. Use the existing trailing slot for a shortcut hint that gives way to the clear action.
4. **Compare density.** Use normal sizing for two-line app choices and compact sizing for file rows. Check whether the picker can show more files while keeping names, metadata, and shortcuts legible. Use existing typography and size roles.

## Review and acceptance

- Present baseline and candidate screenshots at the same window size, font, and scale. Include a combined preview and a separate comparison for each change so each can be accepted independently.
- Check Dark at 100% and 125% scaling, enlarged text, Light, and a custom accent. Verify keyboard and pointer states, unclipped focus rings, and at least 4.5:1 contrast for normal text on selected rows and primary buttons through hover and press. Run the relevant palette, QML, and Widgets checks against the isolated preview.
- Record each result as **accept**, **revise**, or **reject**. Stop at review. Only explicit acceptance authorizes delivery planning for the chosen changes. Until then, keep all experimental code and images outside tracked sources.
