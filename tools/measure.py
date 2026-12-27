"""Validate an unskipped A01 trace and build the local timing dashboard."""

import json
import re
import sys
from pathlib import Path

import countdown
import numpy as np

local = Path(__file__).resolve().parents[1] / "local"
qa = local / "qa"


def parse(path):
    raw = path.read_bytes()
    records = re.findall(
        rb"\[\s*([0-9.]+)\][^\n]*?: A01 (\w) (\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+)\r?\n",
        raw,
    )
    return {
        k.decode(): np.array(
            [[float(r[0]), *map(int, r[2:])] for r in records if r[1] == k]
        )
        for k in {r[1] for r in records}
    }


def door(events):
    start = next(row for row in events["L"] if row[2] == 172)
    end = next(row for row in events["N"] if row[2] == 184)
    wall, ms = (end - start)[:2]
    return [round(wall, 3), round(ms / 1000, 3), round(ms / wall / 10, 2)]


def door_audio(data):
    start = next(i[1] for i in data["L"] if i[2] == 172)
    end = next(i[1] for i in data["N"] if i[2] == 184)
    region = data["A"][(data["A"][:, 1] >= start) & (data["A"][:, 1] <= end)]
    return int(region[:, 3].max()), int(region[:, 4].sum())


def intro_clock(data):
    """Frame IDs at which the nine digits and zero first appear."""
    n = int(data["M"][0, 3])
    ids = countdown.START + countdown.STEP * np.arange(10)
    if n == 850:
        return ids * 2
    if n == 425:
        return ids
    from cinema import motion

    timeline, _ = motion()
    assert n == len(timeline)
    return np.searchsorted(timeline, 4 * ids)


def films(data, all_clips=False):
    from cinema import FRAME_COUNTS

    rows = []
    count = 15 if all_clips else 5
    assert list(data["M"][:, 2]) == list(range(count))
    assert len(data["E"]) == count and not data["E"][:, 4].any()
    assert np.array_equal(data["E"][:, 2], data["M"][:, 2])
    assert np.array_equal(data["E"][:, 3] + 1, data["M"][:, 3])
    legacy = data["M"][0, 3] == 425
    expected = [61, 116, 58, 101] if legacy else FRAME_COUNTS[: count - 1]
    assert list(data["M"][1:, 3]) == expected
    for event in data["M"]:
        _, _, i, n, rate, cache = map(int, event)
        frames = data["F"][data["F"][:, 2] == i]
        assert cache and np.array_equal(frames[:, 3], np.arange(n))
        assert rate == (15 if legacy else 60 if not i and n != 850 else 30)
        intervals = np.diff(frames[:, 0]) * 1000
        valid = frames[frames[:, 4] >= 0]
        if i == 0 and n not in (425, 850):
            from cinema import motion

            ticks, _ = motion()
            targets = ticks[valid[:, 3].astype(int)] * 1000 / 60
        elif i == 0 and legacy:
            source = (local / "reference/opening.mjpg").read_bytes()
            ticks, _ = countdown.schedule(
                re.findall(b"\xff\xd8.*?\xff\xd9", source, re.DOTALL)
            )
            targets = ticks[valid[:, 3].astype(int)] * 1000 / 60
        else:
            targets = valid[:, 3] * 1000 / rate
        skew = valid[:, 4] / 24 - targets
        rows.append(
            [
                n,
                *np.round(np.percentile(intervals, [50, 95, 100]), 1),
                round(np.max(abs(skew)), 1),
                len(skew),
            ]
        )
    return rows


def ds_reference(frames, prior=None):
    ds = np.loadtxt(local / "fullDS/trace.csv", delimiter=",", dtype=int)
    assert len(ds) == 58607 and np.array_equal(ds[:, 0], np.arange(len(ds)))
    assert np.all(ds[3200:4900, 6] == -1)
    ticks = np.flatnonzero(ds[4160:4761, 3] > 40) + 4160
    assert len(ticks) == 9
    # Only compare observable bottom-screen motion. Count changes of >30
    # pixels so duplicated ship frames do not masquerade as 15 fps.
    path = next(local.glob("azahar-*/user/sdmc/native999-a01-video.bin"))
    n = np.count_nonzero(frames[:, 2] == 0)
    if n == 850:
        # ETC1 consists of 4x4 blocks. Compare only the visible central crop.
        buf = np.memmap(path, "<u8", "r", offset=1024, shape=(850, 68, 128, 4))[
            :, :, 15:105, :
        ]
        changes = 1 + np.flatnonzero(
            np.count_nonzero(buf[1:] != buf[:-1], axis=(1, 2, 3)) > 30
        )
        prior = None
    else:
        bottom = np.memmap(
            path, "<u2", "r", offset=64 if n == 425 else 1024, shape=(n, 256 * 384)
        )[:, 256 * 192 :]
        changes = 1 + np.flatnonzero(
            np.count_nonzero(bottom[1:] != bottom[:-1], axis=1) > 30
        )
        if n != 425:
            prior = None
    motion = ds[3200:4900]
    raw = motion[motion[:, 4] > 30, 1] / 44.1
    played = frames[changes, 0] * 1000

    def stats(ts):
        gaps = np.diff(ts)
        return [
            len(ts),
            round(gaps.mean(), 1),
            round(gaps.std(), 1),
            *np.round(np.percentile(gaps, [95, 100]), 1),
        ]

    timelines = [raw]
    if prior is not None:
        assert np.array_equal(prior["F"][:425, 3], np.arange(425))
        timelines.append(prior["F"][changes, 0] * 1000)
    timelines.append(played)
    return {
        "nds": np.round(np.diff(ds[ticks, 1]) / 44.1, 1).tolist(),
        "ship": [stats(ts) for ts in timelines],
        "motion": [np.round(np.diff(ts), 1).tolist() for ts in timelines],
    }


def draw_stats(data):
    r = data["R"]

    def cost(samples):
        return [
            *np.round(np.percentile(samples, [95, 100]), 1),
            int((samples >= 50).sum()),
        ]

    return [cost(r[r[:, 2] == mode, 5]) for mode in (1, 2, 3, 4)] + [cost(r[:, 5])]


def packaged():
    pcm = (local / "reference/opening.pcm").read_bytes()
    fixed = countdown.align(pcm)
    assert len(fixed) == len(pcm)
    for package in ["999-A01.3dsx", "999-A01-FullRun.3dsx"]:
        assert fixed in (local / package).read_bytes()
    return [
        np.round(countdown.peaks(np.frombuffer(a, "<i2")) / 24, 1).tolist()
        for a in (pcm, fixed)
    ]


def stairs(data, raw):
    if "Z" not in data or "S" not in data:
        raise ValueError(
            "Wait for the final stair scene in a -StairsRun or -FullRun log"
        )
    assert b"Native999 stairs-save-ok" in raw and b"stairs-save-failed" not in raw
    assert all(
        error not in raw
        for error in (
            b"story-read-error",
            b"actor-alloc-fail",
            b"audio-alloc-fail",
            b"Native999 error",
        )
    )
    first = int(data["L"][data["L"][:, 5] == 3][0, 2])
    pages = data["S"]
    completed = data["N"][data["N"][:, 2] >= first]
    # The save/restore check replays exactly one line, without advancing twice.
    repeated = np.flatnonzero(np.diff(pages[:, 2]) == 0)
    assert len(repeated) == 1 and np.all(pages[repeated, 3:5] > 0)
    j = int(repeated[0])
    np.testing.assert_array_equal(pages[j, 2:], pages[j + 1, 2:])
    np.testing.assert_array_equal(np.delete(pages[:, 2], j), np.arange(254))
    np.testing.assert_array_equal(completed[:, 2] - first, np.arange(254))
    voiced = completed[completed[:, 3] > 0]
    submitted = data["V"][data["V"][:, 2] >= first]
    assert len(voiced) == 80 and len(submitted) == 81 and np.all(voiced[:, 4] == 3)
    np.testing.assert_array_equal(np.unique(submitted[:, 2:4], axis=0), voiced[:, 2:4])
    start, end = pages[0, 1], data["Z"][0, 1]

    def during(key):
        a = data[key]
        return a[(a[:, 1] >= start) & (a[:, 1] <= end)]

    h = during("H")
    mix = during("A")
    r = during("R")
    assert not h[:, 2:4].any() and not data["Z"][0, 2:4].any()
    assert np.all(np.diff(mix[:, 2]) > 0) and mix[:, 3].max() > 0
    # Label each sampled draw by the most recently reached DS text line.
    segments = []
    for a, b in ((0, 40), (40, 76), (76, 167), (167, 240), (240, 254), (0, 254)):
        part = r[(r[:, 4] >= first + a) & (r[:, 4] < first + b), 5]
        segments.append([int(part.max()), int((part >= 50).sum())])
    return {
        "segments": segments,
        "pages": len(completed),
        "voices": len(voiced),
        "replays": len(repeated),
        "seconds": round((end - start) / 1000, 2),
        "peak": int(mix[:, 3].max()),
        "clipped": int(mix[:, 4].sum()),
        "drawsMs": np.round(np.percentile(r[:, 5], [50, 95, 99, 100]), 2).tolist(),
        "framesAtLeast50ms": int((r[:, 5] >= 50).sum()),
        "dropped": int(h[:, 2].max()),
        "underruns": int(h[:, 3].max()),
        "minSpeed": round(np.min(np.diff(h[:, 1]) / np.diff(h[:, 0]) / 10), 2),
        "cache": data["W"][0, 2:4].astype(int).tolist() if "W" in data else None,
    }


def summarize(path):
    data = parse(path)
    if "Z" not in data:
        raise ValueError(
            "Missing A01 Z. Wait for Native999 complete in a -FullRun log."
        )
    z = data["Z"][0]
    assert list(z[2:]) == [0, 0, 1, 55], "Route incomplete or audio drop"
    h = data["H"][data["H"][:, 1] < z[1]]
    elapsed = np.diff(h[:, 0])
    speeds = np.diff(h[:, 1]) / elapsed / 10
    assert not h[:, 2:4].any()
    voiced = data["N"][data["N"][:, 3] > 0]
    extra = stairs(data, path.read_bytes()) if "S" in data else None
    assert len(voiced) == 37 + (extra["voices"] if extra else 0)
    assert np.all(voiced[:, 4] == 3)
    np.testing.assert_array_equal(voiced[:37, 2:4], data["V"][:37, 2:4])
    assert len(data["V"]) == len(voiced) + (extra["replays"] if extra else 0)
    f = data["F"]
    ticks = f[f[:, 2] == 0][intro_clock(data)]
    r = data["R"]
    turns = r[r[:, 3] >= 0]
    assert np.array_equal(
        turns[:, 3].reshape(-1, 3), np.tile([0, 1, 2], (len(turns) // 3, 1))
    )
    baseline = qa / "4cdb500/complete.log"
    prior = parse(baseline) if baseline.is_file() else None
    results = dict(
        stairs=extra,
        draw=draw_stats(data),
        priorDraw=draw_stats(prior) if prior is not None else None,
        door=door(data),
        seconds=round(z[0] - data["I"][0, 0], 2),
        films=films(data),
        dropped=int(z[2]),
        underruns=int(z[3]),
        dialogue=len(voiced),
        actions=int(z[5]),
        speed=round(z[1] / (z[0] - data["I"][0, 0]) / 10, 2),
        minSpeed=round(np.min(speeds), 2),
        digits=np.round(np.diff(ticks[:, 0]) * 1000, 1).tolist(),
        pan=np.round(np.percentile(turns[:, 5], [50, 100]), 1).tolist(),
        render=np.round(np.percentile(r[:, 5], [50, 95, 100]), 1).tolist(),
        **ds_reference(f, prior),
        tones=packaged(),
    )
    low = np.argmin(speeds)
    results["lowAt"] = round(h[low, 1] / 1000, 1)
    results["lowDuration"] = round(elapsed[low], 2)
    repeat = qa / "clean-opening.log"
    if repeat.is_file():
        # Compare a short window around the same game time. Keep the original
        # whole-route minimum even when the dip does not recur.
        clean = parse(repeat)["H"]
        window = clean[np.abs(clean[:, 1] - h[low, 1]) < 5000]
        if len(window) >= 8:
            seconds = np.diff(window[:, 0])
            results["replayMin"] = round(
                np.min(np.diff(window[:, 1]) / seconds / 10), 2
            )
    before = qa / "before-timing.log"
    if before.is_file():
        results["old"] = door(parse(before))
    results.update(check_mix(data))
    results["panGaps"] = np.round(
        np.percentile(np.diff(turns[:, 0].reshape(-1, 3), axis=1) * 1000, [50, 100]), 1
    ).tolist()
    results["doorMix"], results["doorClipped"] = door_audio(data)
    earlier = qa / "pre-gain.log"
    if earlier.is_file():
        results["preGain"] = door_audio(parse(earlier))[1]
    starts = iter(data["L"])
    results["voiceDelay"] = int(
        max(t - next(l[1] for l in starts if l[2] == k) for _, t, k, *rest in data["V"])
    )
    results["views"] = [
        name
        for name in ("inst", "answer", "guide-map")
        if (qa / (name + ".png")).is_file()
    ]
    return results


def check_mix(data):
    # Window peaks after NDSP resampling. Use sample positions, not when the
    # app gets time to read the ring. The recorder starts with the test epoch.
    p = data["P"]
    groups = np.split(p, np.flatnonzero(np.diff(p[:, 2]) > 3273) + 1)
    assert len(groups) == 9, "Missing or repeated clock sounds"
    pos = np.array([g[np.argmax(g[:, 3]), 2] for g in groups]) / 32.728
    assert np.max(abs(np.diff(pos) - 1200)) < 30
    audio = data["A"][data["A"][:, 1] <= data["Z"][0, 1]]
    assert np.all(np.diff(audio[:, 2]) > 0)
    # A tone peak may land on the second 30 fps frame of the same digit.
    index = np.array([g[np.argmax(g[:, 3]), 4] for g in groups])
    np.testing.assert_array_equal(
        np.searchsorted(intro_clock(data), index, side="right") - 1, np.arange(9)
    )
    return {
        "gaps": np.round(np.diff(pos), 1).tolist(),
        "clipped": int(audio[:, 4].sum()),
        "peak": int(audio[:, 3].max()),
    }


def previews():
    import wave

    original = (local / "reference/opening.pcm").read_bytes()
    for label, pcm in (("before", original), ("after", countdown.align(original))):
        samples = np.frombuffer(pcm, "<i2")[324000:642000].astype(float)
        samples[:1200] *= np.linspace(0, 1, 1200)
        samples[-1200:] *= np.linspace(1, 0, 1200)
        with wave.open(str(qa / f"clock-{label}.wav"), "wb") as out:
            out.setparams((1, 2, 24000, 0, "NONE", "not compressed"))
            out.writeframes(samples.astype("<i2").tobytes())


if __name__ == "__main__":
    log = (
        Path(sys.argv[-1])
        if len(sys.argv) > 1 and sys.argv[-1] not in ("--stairs", "--cinema")
        else next(local.glob("azahar-*/user/log/azahar_log.txt"))
    )
    qa.mkdir(exist_ok=True)
    if "--cinema" in sys.argv:
        data = parse(log)
        assert "Z" in data and not data["Z"][0, 2:4].any()
        assert b"movie-error" not in log.read_bytes()
        rows = films(data, True)
        assert rows[0][0] == 850
        assert data["K"].shape == (1, 6), "Missing input stress test"
        presses = data["K"][0, 2:5].astype(int)
        assert np.all(presses > 0) and data["K"][0, 5] == len(rows)
        assert sum(presses) >= len(data["F"]), "Insufficient input coverage"
        f = data["F"]
        changes = ds_reference(f)
        segment = f[378:517]
        dt = np.diff(segment[:, 0]) * 1000
        stats = dict(
            rows=rows,
            frames=len(f),
            presses_a_touch_b=presses.tolist(),
            ship=changes["ship"],
            funnel=[
                len(segment),
                round(1000 / dt.mean(), 2),
                *np.percentile(dt, [50, 95, 100]).round(2),
            ],
            digits=np.round(np.diff(f[intro_clock(data), 0]) * 1000, 1).tolist(),
            **check_mix(data),
        )
        # Validate that the funnel really moves on every submitted frame.
        path = next(local.glob("azahar-*/user/sdmc/native999-a01-video.bin"))
        buf = np.memmap(path, "<u8", "r", offset=1024, shape=(850, 68, 128, 4))[
            378:517, :, 15:105, :
        ]
        assert np.all(np.count_nonzero(buf[1:] != buf[:-1], axis=(1, 2, 3)) > 30)
        print(json.dumps(stats))
        (local / "cinema.js").write_text(
            "window.cinemaStats=" + json.dumps(stats) + ";\n", "utf8"
        )
        sys.exit()
    if "--stairs" in sys.argv:
        stats = stairs(parse(log), log.read_bytes())
        before = qa / "stairs-before.log"
        if before.is_file() and before.resolve() != log.resolve():
            stats["before"] = stairs(parse(before), before.read_bytes())
        print(json.dumps(stats, indent=2))
        (local / "stairs.js").write_text(
            "window.stairsResult=" + json.dumps(stats) + ";\n", encoding="utf8"
        )
        sys.exit()
    stats = summarize(log)
    previews()
    print(json.dumps(stats, ensure_ascii=False, indent=2))
    (local / "timing.js").write_text(
        "window.a01=" + json.dumps(stats) + ";\n", encoding="utf8"
    )
    if log.resolve() != (qa / "complete.log").resolve():
        (qa / "complete.log").write_bytes(log.read_bytes())
