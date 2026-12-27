"""Compare selected DS and Azahar room captures after review_campaign.py."""

import argparse
import shutil
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image

TOOLS = Path(__file__).resolve().parent
LOCAL = TOOLS.parent / "local"
QA = LOCAL / "qa"


def probe(door, sequence, names):
    # Each probe starts at the room entrance, in an isolated temporary save.
    subprocess.run(
        [
            sys.executable,
            str(TOOLS / "reference.py"),
            f"--door{door}",
            "--probe",
            sequence,
        ],
        check=True,
    )
    for idx, name in names.items():
        shutil.copyfile(
            LOCAL / f"door{door}DS/probe{idx:02}.png", QA / f"ds-{name}{door}.png"
        )


def sample(path, native):
    # Only scale the test data. Keep the centre 4:3 area of the wide screen.
    with Image.open(path) as image:
        assert image.size == ((400, 480) if native else (256, 384)), path
        image = image.convert("RGB")
        if native:
            image = image.crop((40, 0, 360, 480)).resize(
                (256, 384), Image.Resampling.BOX
            )
        return np.asarray(image, dtype=float).reshape(2, 192, 256, 3)


def compare(door, scene):
    src = (
        LOCAL / f"door{door}DS/s43.png"
        if scene == "entry"
        else QA / f"ds-{scene}{door}.png"
    )
    dst = QA / ("run-move.png" if scene == "move" else f"run-{scene}{door}.png")
    ds, port = sample(src, False), sample(dst, True)
    print(door, scene, end=" ")
    for idx in (0, 1):
        # Exclude menus. This detects a wrong background or blank screen.
        # It cannot assert identical artwork, timing, or touch behaviour.
        x, y = (z[idx, 24:-24, 24:-24].ravel() for z in (ds, port))
        corr = np.corrcoef(x, y)[0, 1]
        error = np.mean(np.abs(x - y))
        print(f"{corr:.3f}/{error:.1f}", end=" ")
        assert corr > 0.80 and error < 24, (door, scene, idx, corr, error)
    print()
    if scene == "move":
        # White arrow in the DS script's coordinate system.
        for screen in (ds, port):
            roi = screen[1, 94:113, 157:183]
            assert np.count_nonzero(np.min(roi, axis=2) > 210) > 60
    if scene == "map":
        for screen in (ds, port):
            assert np.mean(abs(screen[0] - screen[1])) > 20


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument(
        "--capture",
        action="store_true",
        help="Re-run the ACG entrance interactions with DeSmuME.",
    )
    args = cli.parse_args()
    if args.capture:
        QA.mkdir(exist_ok=True)
        for door in (4, 5):
            probe(
                door,
                "60 9,90 9,75 245,95,85 6,96,90 11,100 8,100",
                {1: "map", 3: "right", 5: "files", 6: "book"},
            )
        probe(4, "60 164,118,35 164,118,55", {1: "move", 2: "forward"})
    print(
        "Door / scene / top and bottom (RGB correlation / mean absolute channel difference)"
    )
    for door in (4, 5):
        for name in ("entry", "map", "right"):
            compare(door, name)
    compare(4, "move")
