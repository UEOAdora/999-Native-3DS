import sys, struct

sys.path.insert(0, "local/pylib")
from elftools.elf.elffile import ELFFile

e = ELFFile(open("local/main.elf", "rb"))
p = [x for x in e.iter_segments() if x["p_type"] == "PT_LOAD"]
assert len(p) == 3 and p[0]["p_vaddr"] == 0x100000
# This fixed-address build targets Azahar, not a relocating hardware loader.
for prev, nxt in zip(p, p[1:]):
    assert prev["p_filesz"] == prev["p_memsz"]
    assert nxt["p_vaddr"] == (prev["p_vaddr"] + prev["p_memsz"] + 4095) & ~4095
a, b, c = [x["p_memsz"] for x in p]
open("local/999.3dsx", "wb").write(
    struct.pack("<4sHHIIIIII", b"3DSX", 32, 8, 0, 0, a, b, c, c - p[2]["p_filesz"])
    + bytes(24)
    + b"".join(x.data() for x in p)
)
