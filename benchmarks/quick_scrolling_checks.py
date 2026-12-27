# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Offscreen visual, input and delegate retention checks for a candidate."""

import argparse
import json
from datetime import datetime

from desktop import environment
from presentation_report import require, validate
from probe import BASE, PREFIX
from quick_scrolling import runner
from quick_scrolling_report import lifecycle, schedule


def verify(directory, candidate):
    for scale in (1.5, 1, 1.25, 2):
        for case in "CA":
            folder = directory / f"{case}-{scale}"
            folder.mkdir()
            env = environment(folder, case, scale)
            env["QSG_RENDER_LOOP"] = "basic"
            native = {}
            launch = runner(native, PREFIX)
            job = next(
                j
                for j in schedule("smoke", [], default_fixture=True)[0]
                if j["case"] == case
            )
            job["scale"] = scale
            calibration = launch(job, env, folder / "native.log")
            validate(calibration, PREFIX)
            for large in (False, True):
                for variant in ("V0", candidate):
                    name = f"{variant}-{'large' if large else 'normal'}"
                    print(folder.name, name, flush=True)
                    capture = str(folder / name)
                    stress = scale == 1.5 and case == "C" and not large
                    check = dict(
                        job,
                        variant=variant,
                        detail=True,
                        fixture=True,
                        capture=capture,
                        large=large,
                        stress=stress,
                    )
                    row = launch(check, env.copy(), folder / (name + ".log"))
                    (folder / (name + ".json")).write_text(json.dumps(row))
                    validate(row, PREFIX)
                    require(
                        (
                            row["points"] >= 17.9
                            if large
                            else row["points"] == calibration["points"]
                        ),
                        "font size",
                    )
                    if stress:
                        require(len(row["cycles"]) == 100, "missing retention samples")
                        row["steps"].extend(dict(snapshot=s) for s in row["cycles"])
                    stats = lifecycle(row)
                    require(stats["peak"] <= 21, "delegate limit")
                    if variant != "V0":
                        for i in range(3):
                            filename = name + str(i) + ".png"
                            require(
                                (folder / filename).read_bytes()
                                == (
                                    folder / filename.replace(variant, "V0")
                                ).read_bytes(),
                                f"appearance changed in {filename}",
                            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("candidate", choices=("V1", "V3", "V4", "V5"))
    args = parser.parse_args()
    root = BASE / datetime.now().strftime("scrolling-checks-%Y%m%d-%H%M%S-%f")
    root.mkdir(parents=True)
    print(root, flush=True)
    verify(root, args.candidate)
