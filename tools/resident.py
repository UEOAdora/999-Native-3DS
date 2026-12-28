"""Keep logical asset offsets stable while paging bulk media into RomFS."""
import re
from pathlib import Path

LOCAL = Path(__file__).resolve().parents[1] / "local"
PAGE = 4096


def spans(header):
    def rows(name):
        body = header.split(" " + name + "[]={", 1)[1].split("};", 1)[0]
        for row in re.findall(r"\{([^{}]+)\}", body):
            yield tuple(map(int, row.split(",")))

    for pos, samples in rows("clips"):
        if 0 < pos < 0x10000000:
            yield pos, samples * 2
    for _, pos, samples, _ in rows("tracks"):
        if 0 < pos < 0x10000000:
            yield pos, samples * 2
    for _, _, _, pos, samples in rows("films"):
        yield pos, samples * 2
    yield from rows("filmFrames")
    yield from rows("panTiles")


def partition(data, ranges):
    # Never evict a page shared with a directly addressed texture or string.
    external = set()
    begin = end = 0
    for pos, size in sorted(ranges):
        if pos < end or size <= 0 or pos + size > len(data):
            raise ValueError((pos, size))
        # The importer aligns blobs to 4 bytes. Only alignment padding
        # can be included in a run of consecutive media blobs.
        if pos != ((end + 3) & ~3):
            begin = pos
        first = max((begin + PAGE - 1) // PAGE, end // PAGE)
        external.update(range(first, (pos + size) // PAGE))
        end = pos + size
    resident, media, pages = bytearray(), bytearray(), []
    for i in range(0, len(data), PAGE):
        stream = i // PAGE in external
        dest = media if stream else resident
        index = len(dest) // PAGE
        if index >= 32768:
            raise ValueError("Asset page index overflow")
        pages.append(~index if stream else index)
        dest.extend(data[i:i + PAGE])
    return resident, media, pages


if __name__ == "__main__":
    data = (LOCAL / "assets.bin").read_bytes()
    resident, media, pages = partition(data, spans((LOCAL / "game.h").read_text("utf8")))
    header = (f"enum {{ ART_PAGE = {PAGE}, ART_SIZE = {len(data)}, MEDIA_SIZE = {len(media)} }};\n"
              "static const s16 artPages[] = {" + ",".join(map(str, pages)) + "};\n")
    for name, payload in [("resident.bin", resident), ("media.bin", media),
                          ("resident.h", header.encode())]:
        path = LOCAL / name
        if not path.exists() or path.read_bytes() != payload:
            path.write_bytes(payload)
    print("Resident", len(resident), "RomFS", len(media))
