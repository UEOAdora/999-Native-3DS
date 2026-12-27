"""Check Azahar's independent QA logs and extract local dual-screen comparisons."""

import argparse
import json
import re
from pathlib import Path

import numpy as np
from PIL import Image


def frame(log, name, folder, target=None):
    data = np.zeros((480, 400), dtype=np.uint16)
    rows = re.findall(
        rb"PIX sdmc:/"
        + re.escape(name.encode())
        + rb"\.raw (\d+) (\d+) ([0-9A-F]{320})",
        log,
    )
    parts = set()
    for y, x, block in rows:
        y, x = int(y), int(x)
        assert y < 480 and x % 80 == 0 and x < (400 if y < 240 else 320)
        parts.add((x, y))
        if y >= 240:
            x += 40
        data[y, x : x + 80] = np.frombuffer(bytes.fromhex(block.decode()), ">u2")
    assert len(parts) == len(rows) == 2160, (name, len(parts), len(rows))
    for y in (0, 240):
        # Buttons and credits can be deliberately limited to four solid colors.
        region = data[y : y + 240, 40:360]
        counts = np.unique(region, return_counts=True)[1]
        assert len(counts) >= 3 and region.size - max(counts) > 500, (
            name,
            "empty screen",
            y,
        )
    rgb = np.stack((data >> 11 << 3, (data >> 5 & 63) << 2, (data & 31) << 3), axis=2)
    rgb = rgb.astype("uint8")
    Image.fromarray(rgb).save(folder / (target or f"run-{name}.png"))
    return rgb


def check_clues(log):
    assert b"campaign-clues 4 2 7 " in log
    shots = {
        k: frame(log, "cn-" + k, Path("local/qa"))
        for k in (
            "red",
            "red-again",
            "blue",
            "photo",
            "back",
            "wide",
            "near",
            "home",
            "sink",
            "taken",
            "bed",
            "drawer",
            "desk",
            "memo",
        )
    }
    # Both rounds of dialogue must keep the same clue on the lower display.
    assert np.array_equal(shots["red"][240:], shots["red-again"][240:])
    assert not np.array_equal(shots["red"][:240], shots["red-again"][:240])
    for key, ch in (("red", 0), ("blue", 2)):
        for region, minimum in [((320, 392, 128, 272), 450), ((282, 315, 47, 80), 10)]:
            y, z, x, w = region
            rgb = shots[key][y:z, x:w].astype(int)
            assert np.count_nonzero(rgb[:, :, ch] - rgb[:, :, 2 - ch] > 50) > minimum, (
                key
            )
    # Verify the localized note follows the original layer after pickup.
    assert np.array_equal(shots["sink"][:240], shots["taken"][:240])
    delta = np.any(shots["sink"][240:] != shots["taken"][240:], axis=2)
    assert delta[30:52, 170:211].sum() > 200
    # Printed lines on the back run left-to-right after a horizontal drag.
    face = shots["back"][303:411, 122:278].mean(axis=2)
    ink = (face < 178).sum(axis=1)
    assert ink[24:47].max() > 32 and ink[65:87].max() > 32
    assert ink[48:64].max() < 8
    return len(shots)


def movies(log):
    steps = []
    for event, ts, a, b, c, d in re.findall(
        rb"A01 ([TFEZ]) (\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+)", log
    ):
        steps.append((event.decode(), *map(int, (ts, a, b, c, d))))
    active = None
    intervals = []
    n = frames = 0
    last = None
    for kind, t, a, b, c, d in steps:
        if kind == "T":
            assert active is None and a == n + 1
            active = b
            count = d
            index = 0
        elif kind == "F":
            assert active == a and index == b, (n, active, index, a, b)
            if index:
                intervals.append(t - last)
            last = t
            index += 1
            frames += 1
        elif kind == "E":
            assert active == a and b == count - 1 and index == count and c == 0
            active = None
            n += 1
        else:
            assert a == b == 0, ("DSP drops / music underruns", a, b)
    assert n == 69 and active is None and steps[-1][0] == "Z"
    stress = re.findall(rb"A01 K \d+ (\d+) (\d+) (\d+) (\d+)", log)
    assert len(stress) == 1, "Missing input stress test"
    a, touch, b, clips = map(int, stress[0])
    assert clips == n and min(a, touch, b) > 0 and a + touch + b >= frames
    return {
        "clips": n,
        "presses_a_touch_b": [a, touch, b],
        "frames": frames,
        "interval_ms_p50_p95_p99_max": np.percentile(
            intervals, [50, 95, 99, 100]
        ).tolist(),
    }


def review(args):
    report = {}
    for kind, path in vars(args).items():
        if path is None:
            continue
        log = path.read_bytes()
        assert b"story-read-error" not in log and b"campaign-failed" not in log, kind
        if kind == "cinema":
            report[kind] = movies(log)
        if kind == "replay":
            found = re.findall(rb"replay-ok node=(\d+)", log)
            assert (
                list(map(int, found)) == list(range(63))
                and b"checkpoint-replay-ok" in log
            )
            report[kind] = len(found)
            if b"PIX sdmc:/flow-menu.raw " in log:
                frame(log, "flow-menu", Path("local/qa"))
        if kind in ("four", "five"):
            assert all(
                b"world-" + k + b"-ok" in log for k in (b"chart", b"route", b"ward")
            ), kind
            assert b"world-fail" not in log and b"world-move " in log
            assert b"Native999 complete" in log
            folder = Path("local/qa")
            frame(log, "flow", folder, "flow4.png" if kind == "four" else "flow5.png")
            frame(
                log,
                "after-ward",
                folder,
                "surgery.png" if kind == "four" else "laboratory.png",
            )
            if kind == "four":
                frame(log, "choice2", folder, "choice2.png")
            report[kind] = "ok"
        if kind == "campaign":
            report["clue_views"] = check_clues(log)
            if b"campaign-menus " in log:
                assert b"campaign-menus 1 1 1 " in log
                if b"campaign-voice-review" in log:
                    assert b"campaign-voice-review 1 1 1 " in log
                    assert b"campaign-grid-record 1 1 1 " in log
                    report["history_replay"] = report["sudoku_resume"] = True
                assert re.search(rb"campaign-menu-door \d+ 3 1 ", log)
                mix = re.search(rb"campaign-live-mix (\d+) (\d+) (\d+) ", log)
                assert mix and int(mix[2]) > int(mix[1]) > 0 and int(mix[3]) > 1000
                names = (
                    "main-menu",
                    "records-menu",
                    "overwrite-menu",
                    "auto-menu",
                    "return-menu",
                    "options",
                    "continue-menu",
                    "story-menu",
                    "room-menu",
                    "menu-map",
                )
                menus = {n: frame(log, n, Path("local/qa")) for n in names}
                for name in ("options", "records-menu", "auto-menu", "continue-menu"):
                    assert np.array_equal(menus["main-menu"][:240], menus[name][:240])
                assert not np.array_equal(
                    menus["room-menu"][:240], menus["menu-map"][:240]
                )
                report["menu_screens"] = len(menus)
            assert b"campaign-summary 15 30 3" in log
            result = re.search(rb"campaign-passed (\d+) (\d+) 6 ", log)
            assert result
            for label, count, field in (
                ("room", 15, 0),
                ("puzzle", 30, 2),
                ("ending", 6, 2),
                ("credits", 3, 0),
            ):
                rows = re.findall(
                    rb"campaign-" + label.encode() + rb" (\d+) (\d+) (\d+)", log
                )
                assert len(rows) == len({r[field] for r in rows}) == count, label
                report[label] = count
            report["model_visits"], report["dialogue_samples"] = map(
                int, result.groups()
            )
            assert b"campaign-cameras 6 1 35" in log
            assert b"campaign-waits 6 6 14" in log
            assert b"campaign-speech 4 4 4 " in log
            switches = re.findall(rb"campaign-voice-switch (\d+) (\d+) (\d+) ", log)
            if switches or b"campaign-voice-cut " in log:
                assert len(switches) == 3 and b"campaign-voice-cut " in log
                for _, diff, level in switches:
                    assert int(level) > 1000 and int(diff) < int(level) // 20
                report["voice_switches"] = len(switches)
            moves = re.search(rb"campaign-moves (\d+) ", log)
            assert moves and int(moves[1]) > 0
            report["move_prompts"] = int(moves[1])
            frames = {}
            for name in (
                "move",
                "map4",
                "map5",
                "right4",
                "right5",
                "sweep-start",
                "sweep-middle",
                "sweep-end",
                "flashback",
                "map-notice",
                "file-notice",
                "entry4",
                "entry5",
                "files4",
                "files5",
                "plan",
                "plan5",
                "inventory",
                "mesh",
                "gear",
                "slot.new",
                "sudoku",
                "shelf",
                "panel",
                "cylinder",
                "staff",
            ):
                frames[name] = frame(log, name, Path("local/qa"))
            a, b, c = [frames["sweep-" + k] for k in ("start", "middle", "end")]
            assert np.array_equal(a[240:], b[240:]) and np.array_equal(b[240:], c[240:])
            assert (
                np.count_nonzero(a[:240] != b[:240]) > 50000
                and np.count_nonzero(c[:240] != b[:240]) > 50000
            )
            gray = frames["flashback"]
            assert (
                np.ptp(gray[:240], axis=2).mean() < 8
                and np.ptp(gray[240:], axis=2).mean() > 10
            )
            report["screen_pairs"] = len(frames)
    assert report
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for arg in ("cinema", "campaign", "replay", "four", "five"):
        cli.add_argument("--" + arg, type=Path)
    review(cli.parse_args())
