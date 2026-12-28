"""Save compatibility depends on VM references, not encoded pixels or sound."""

import zlib

# Only the verified layouts inherit the original on-disk version numbers.
# Do not update these keys to silence a failed compatibility check.
LEGACY = {
    ("A01", 2866857066): 1808753840,
    ("STAIRS", 1270822996): 2017229523,
    ("HALL", 218021279): 1832548813,
    ("A11B", 2936044843): 2564648710,
    ("B11B", 3851004937): 4275137407,
    ("WORLD", 2095004818): 3979104823,
}


def save_version(stage, ops, tokens, lines, *tables):
    # Bump for incompatible changes to transfer() or nested state structures.
    # A line stores its text blob offset first. Saves use the line index,
    # voice index and speaker type, never the text buffer address.
    layout = (1, stage, ops, tokens, [line[1:] for line in lines], tables)
    signature = zlib.crc32(repr(layout).encode())
    if (stage, signature) in LEGACY:
        return LEGACY[stage, signature]
    if not signature or signature in LEGACY.values() or signature == 3181410559:
        raise ValueError(f"Reserved save version for {stage}: {signature}")
    return signature
