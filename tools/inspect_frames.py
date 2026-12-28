import re
import sys
from pathlib import Path
from shutil import copyfile

import numpy as np
from PIL import Image

path = (
    Path(sys.argv[1])
    if len(sys.argv) > 1
    else next(Path("local").glob("*/user/log/azahar_log.txt"))
)
log = path.read_bytes()
frames = {}
for name in [
    "title",
    "voice",
    "intro",
    "map",
    "room",
    "bag",
    "water",
    "inserted",
    "file",
    "dial",
    "cards",
    "clue",
    "menu",
    "history",
    "zoom",
    "held-frame",
    "tutorial",
    "pickup",
    "rotated",
    "turn",
    "calc",
    "guide",
    "help",
    "notice",
    "inspect",
    "clear",
    "hallway",
    "together",
    "closeup",
    "corners",
    "duo",
    "stacked",
    "partners",
    "rule",
    "root",
    "door",
    "branch-start",
    "branch",
]:
    a = np.zeros((480, 400), dtype=np.uint16)
    r = re.findall(
        rb"PIX sdmc:/" + name.encode() + rb"\.raw (\d+) (\d+) ([0-9A-F]{320})", log
    )
    for y, x, b in r:
        y = int(y)
        x = int(x) + (40 if y >= 240 else 0)
        a[y, x : x + 80] = np.frombuffer(bytes.fromhex(b.decode()), ">u2")
    frames[name] = a
    print(name, len(r))
    assert len(r) == 2160, name
    Image.fromarray(
        np.stack((a >> 11 << 3, (a >> 5 & 63) << 2, (a & 31) << 3), axis=2).astype(
            "uint8"
        )
    ).save("local/" + name + ".png")
# Check the actual framebuffer, including the absence of changes on the other screen.
assert np.array_equal(frames["room"][:240], frames["zoom"][:240])
# The held object replaces the empty lower-left corner, not the top centre.
empty, held = (frames[name][240:, 40:-40] for name in ("zoom", "held-frame"))
assert np.count_nonzero(empty[205:235, 5:35] != held[205:235, 5:35]) > 400
assert np.count_nonzero(empty[:28, :75] != held[:28, :75]) > 100
assert np.array_equal(empty[:28, 76:244], held[:28, 76:244])
assert np.array_equal(empty[211:, 261:], held[211:, 261:])
assert np.count_nonzero(frames["room"][240:] != frames["zoom"][240:]) > 20000
assert np.array_equal(frames["pickup"][:240], frames["rotated"][:240])
assert (
    np.count_nonzero(
        frames["pickup"][272:440, 116:284] != frames["rotated"][272:440, 116:284]
    )
    > 3000
)
assert np.array_equal(frames["pickup"][240:], frames["inspect"][240:])
assert np.count_nonzero(frames["pickup"][:240] != frames["inspect"][:240]) > 3000
t = re.findall(rb"Native999 [^\n]+", log)
Path("local/test.log").write_bytes(b"\n".join(t))
print(
    [i for i in t if b"peak=" in i or b"complete" in i or b"invalid" in i][:4], t[-1:]
)
four = b"Native999 door-four" in log
assert four != (b"Native999 door-five" in log)
assert (b"Native999 entered-a11b" if four else b"Native999 entered-b11b") in log
expected = [8, 6, 7, 8, 9, 10, 11, 2] if four else [5, 6, 12, 13, 14, 2]
assert log.count(b"Native999 movie frame=") == 11 + len(expected)
assert log.count(b"Native999 question frame=") == 4
assert b"Native999 hall-save-ok" in log and b"Native999 hall-save-failed" not in log
assert b"Native999 entered-hall" in log
assert all(b"-failed" not in msg for msg in t)
assert b"Native999 hall-end underruns=0 dropped=0" in log
if b"movie-readers=1 batch=2" in log:
    frames_before = reads_before = 0
    batches = re.findall(rb"video-io frames=(\d+) reads=(\d+)", log)
    assert batches
    for total_frames, total_reads in batches:
        count = int(total_frames) - frames_before
        assert count > 0 and int(total_reads) - reads_before == (count + 1) // 2
        frames_before, reads_before = int(total_frames), int(total_reads)
    print("Video frames and read requests", frames_before, reads_before)
assert not any(word in log for word in (b"sd-write-failed", b"story-read-error"))
played = re.findall(rb"hall-film id=(\d+) frames=(\d+)/(\d+) skip=(\d+) ms=(\d+)", log)
assert [int(entry[0]) for entry in played] == [5, 6, 7] * 2
door_films = re.findall(
    rb"door-film id=(\d+) frames=(\d+)/(\d+) skip=(\d+) ms=(\d+)", log
)
assert [int(entry[0]) for entry in door_films] == expected
for movie, submitted, total, skip, ms in played + door_films:
    assert submitted == total and skip == b"0"
    # The built-in Seek movie also works at 10 fps without the optional SD cache.
    rates = (10,15,30) if movie==b"2" else (15,30)
    assert min(abs(int(ms) - int(total) * 1000 / r) for r in rates) < 200
for key in ("partners", "rule", "root", "door"):
    assert np.count_nonzero(frames[key][240:, 40:-40]) > 3000
    # Two mirrored NDS pointers must still be readable on every prompt.
    y = 240 + 119 - 18 * {"partners": 3, "rule": 3, "root": 4, "door": 2}[key] + 12
    band = frames[key][y : y + 10, 40:-40]
    assert any(
        # Four of the 100 pixels are transparent and show the background.
        np.count_nonzero(band[:, x : x + 10] == band[:, 310 - x : 320 - x][:, ::-1])
        >= 96
        and np.unique(band[:, x : x + 10]).size >= 5
        and np.count_nonzero(band[:, x : x + 10] == 0xFFFF) >= 10
        for x in range(45, 141)
    )
print("M10a films", played)
print([s for s in t if b"hall-end" in s or b"door-" in s])
assert log.count(b"Native999 wrong-dial frame=") == 2
assert b"movie-error" not in log and b"audio-alloc-fail" not in log
assert all(
    any(marker in line for line in t)
    for marker in [
        b"touch-select",
        b"pair-rejected",
        b"document",
        b"file-pages-ok",
        b"file-message",
        b"inspect-on-pickup",
        b"calculator",
        b"pan",
        b"resume-ok",
        b"music-running",
        b"movie-audio",
        b"wrong-dial",
        b"wrong-cards",
        b"inventory",
        b"entered-stairs",
        b"stairs-save-ok",
        b"checkpoint-ok",
        b"branch-save-ok",
        b"checkpoint-return-ok",
        b"complete",
    ]
)
assert any(b"complete" in line and b"pass=1" in line for line in t)
assert any(b"entered-stairs" in line and b"pass=1" in line for line in t)
assert b"story-read-error" not in log and b"actor-alloc-fail" not in log
assert b"media-read-error" not in log and b"audio-alloc-fail" not in log
for key in ("together", "closeup", "duo", "stacked", "branch", "clear"):
    for half in (frames[key][:240], frames[key][240:, 40:-40]):
        assert np.unique(half).size > 100 and np.count_nonzero(half) > 20000, key
assert int(re.search(rb"Native999 peak=(\d+)", log)[1]) > 0
for name in ("branch-start", "branch", "clear"):
    copyfile("local/" + name + ".png", f"local/door{4 if four else 5}-{name}.png")
