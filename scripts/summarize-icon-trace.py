#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Summarize a HOLONIGHT_ICON_TRACE JSON Lines capture."""

import argparse
from collections import Counter
import json
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    args = parser.parse_args()
    counts = Counter()
    with args.trace.open(encoding="utf-8") as trace:
        for line in trace:
            event = json.loads(line)
            counts[event["outcome"], event["name"], event["width"], event["height"],
                   event["scale"], event["theme"], event["matchedName"]] += 1

    print("count\toutcome\tname\tsize\tscale\ttheme\tmatchedName")
    for (outcome, name, width, height, scale, theme, matched), count in counts.most_common():
        print(f"{count}\t{outcome}\t{name}\t{width}x{height}\t{scale}\t{theme}\t{matched}")


if __name__ == "__main__":
    main()
