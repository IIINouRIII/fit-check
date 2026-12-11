"""Build the demo STL pair: a seat (part B) and three parts (part A).

The seat is a 12 x 12 x 8 mm block. Every part is an 8 x 8 x 4 mm block that
sits over it with a known gap. All units are millimetres.
"""

import struct
from pathlib import Path

FACES = [
    (0, 2, 1), (0, 3, 2), (4, 5, 6), (4, 6, 7),
    (0, 1, 5), (0, 5, 4), (1, 2, 6), (1, 6, 5),
    (2, 3, 7), (2, 7, 6), (3, 0, 4), (3, 4, 7),
]


def box(x, y, z, sx, sy, sz, inward=False):
    v = [
        (x, y, z), (x + sx, y, z), (x + sx, y + sy, z), (x, y + sy, z),
        (x, y, z + sz), (x + sx, y, z + sz),
        (x + sx, y + sy, z + sz), (x, y + sy, z + sz),
    ]
    tris = []
    for a, b, c in FACES:
        t = (v[a], v[b], v[c])
        tris.append((t[0], t[2], t[1]) if inward else t)
    return tris


def write(path, tris):
    data = bytearray(84)
    data[0:8] = b"fitcheck"
    struct.pack_into("<I", data, 80, len(tris))
    for t in tris:
        data += struct.pack("<3f", 0.0, 0.0, 0.0)
        for v in t:
            data += struct.pack("<3f", *v)
        data += b"\0\0"
    Path(path).write_bytes(bytes(data))


out = Path(__file__).resolve().parent.parent / "docs" / "samples"
out.mkdir(parents=True, exist_ok=True)

write(out / "seat-12mm.stl", box(0, 0, 0, 12, 12, 8))
write(out / "part-gap-0.1mm.stl", box(2, 2, 8.1, 8, 8, 4))
write(out / "part-touching.stl", box(2, 2, 8.0, 8, 8, 4))
write(out / "part-overlap-0.5mm.stl", box(2, 2, 7.5, 8, 8, 4))
print("wrote 4 files to", out)
