from data import *

for name in ["a01", "a01b"]:
    l, g, s, *_ = script(name)
    for fn, ops in g:
        cmds = [story.desc(b, s) for _, b in ops]
        if name == "a01":
            print(
                story.d(fn),
                ",".join(
                    x
                    for x in cmds
                    if x.startswith((":", "@", "?System.", "?BG.", "?Call."))
                    and x not in ("?System.Wait", "?System.EraseWin")
                )[:160],
            )
