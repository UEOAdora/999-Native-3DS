from pathlib import Path
import sys, struct, collections, re, os

root = Path(__file__).resolve().parents[1]
integrator = root.parent / "999-Nonary-Integrator"
if not all(
    (integrator / f).is_file() for f in ("story.py", "resources.py", "native/sea.h")
):
    raise FileNotFoundError(
        "Clone 999-Nonary-Integrator next to this project (see README.md)."
    )
sys.path.insert(0, str(integrator))
import story, resources as res, ndspy.rom

base = next(
    (
        f
        for f in (root.parent / "NDS").glob("*.nds")
        if f.is_file()
        and f.stat().st_size == 131187776
        and res.digest(f) == res.ROM_SHA
    ),
    None,
)
if base is None:
    raise FileNotFoundError(
        "No compatible ACG Chinese DS game in ../NDS. Expected SHA-256 " + res.ROM_SHA
    )
rom = ndspy.rom.NintendoDSRom.fromFile(str(base))


def script(n):
    return story.parse(bytes(rom.getFileByName("scr/" + n + ".fsb")))


if __name__ == "__main__":
    for n in ("a01b", "a01", "a01d", "a01e"):
        lines, funcs, s, *_ = script(n)
        with (root / "local" / (n + ".txt")).open("w", encoding="utf8") as f:
            for j, (name, ops) in enumerate(funcs):
                print("\nFUNC", j, story.d(name), file=f)
                for a, b in ops:
                    t = story.desc(b, s)
                    if b[0] in (50, 53, 55):
                        t += ":" + str(int.from_bytes(b[1:], "little"))
                    if b[0] == 47:
                        t = repr(s[int.from_bytes(b[1:], "little")])
                    print(
                        t, end="\n" if b[0] in (39, 47, 38, 50, 53, 55) else " ", file=f
                    )
        print(n, len(lines), lines[:1])
    print(
        str(res.meta("mapping")["scr/a01b.fsb"])[:175], str(res.meta("plan")[0])[:155]
    )
