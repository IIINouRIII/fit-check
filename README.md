# Fit Check

[![tests](https://github.com/IIINouRIII/fit-check/actions/workflows/tests.yml/badge.svg)](https://github.com/IIINouRIII/fit-check/actions/workflows/tests.yml)
[![license: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

**Gap and overlap between two STL meshes, in your browser.** Drop a part and a
seat: every sampled face of the part is measured to the nearest point on the
seat. You get the smallest gap, the median gap, and the faces that touch or sit
inside the other part.

The core is C++, compiled to WebAssembly. No install, no account, no upload —
both files are read in your browser and never leave your computer.

**[Open the app →](https://iiinouriii.github.io/fit-check/)** · three built-in
pairs: a 0.1 mm gap, a touching pair and a 0.5 mm overlap.

## Why

A crown, a cap or an onlay only fits when the gap is right: not touching, not
floating. CAD seats show the clearance, but a single static page is useful
before a mill job, before a print and before you send a file to a colleague.

## What it reports

| Value | Meaning |
| --- | --- |
| Smallest gap | Nearest distance between any sampled face of A and the surface of B |
| Median gap | Middle value over the measured faces — a robust typical gap |
| Mean gap | Average over the measured faces |
| Under the limit | Faces and share of the surface area closer than your clearance |
| Faces inside B | Faces of A that lie inside B: a real overlap. Such a face reads as 0 mm, not as its distance to the surface |
| Size A · B | Bounding boxes in millimetres |

The limit is a slider from 0.01 mm to 0.5 mm. The colour map goes from red
(touching) through amber (at the limit) to green and blue (far). "Show only
faces under the limit" hides the rest. An orange line marks the closest pair.

## How the maths works

- **Closest point, not a ray.** For every sampled triangle of A, the code takes
  the centroid and finds the nearest point on the triangles of B, with the
  standard point-to-triangle case split (vertex, edge, face).
- **Speed.** B's triangles go into a uniform grid. The search visits cell shells
  around the point and stops as soon as the next shell cannot hold anything
  closer than the best hit. A coarse pass over a few triangle centres gives the
  first bound. Triangles too big for the grid go into a short list that is
  always tested.
- **Overlap.** A short ray along +x from the centroid counts the crossings of
  B's surface: an odd number means the point is inside, and its gap is set to
  zero. Hits at the same point (a ray through a shared edge) count once.
- **Sampling.** Up to 6 000 faces of A are measured, evenly strided over the
  file. All faces keep their area, so the area share stays correct.
- **Median** is a heap sort of the gap values, so a few bad faces cannot move
  it. **Mean** is unweighted, one value per measured face.

## How it is built

| File | Role |
| --- | --- |
| `core/fitcheck.cpp` | The engine. Freestanding C++17: no libc, no STL, no exceptions. Two binary or ASCII STL parsers, grid over B, closest point, inside test, statistics. |
| `docs/fitcheck.wasm` | The same C++ file compiled for wasm32 — 14 KB |
| `docs/wasm.js` | Loads the module, copies both files into wasm memory, reads the result back |
| `docs/ui.js` | Report, controls, two-mesh view on a canvas, drag to turn, copy and JSON |
| `cli/main.cpp` | `fitcheck part.stl seat.stl` for the command line, text or `--json` |

There is no emscripten and no runtime library in the wasm build: the core has
its own 64 MB bump allocator, so JavaScript hands it a pointer and a length.

## Build it

Windows, with the C++ workload of Visual Studio (Clang and wasm-ld are in the
same install):

```bat
build.bat        :: build\fitcheck.exe and build\test_core.exe
build-wasm.bat   :: docs\fitcheck.wasm
```

Linux or macOS:

```bash
clang++ -std=c++17 -O2 -o fitcheck cli/main.cpp core/fitcheck.cpp
clang++ -std=c++17 -O2 -o test_core tests/test_core.cpp core/fitcheck.cpp && ./test_core
clang++ --target=wasm32 -std=c++17 -O2 -ffreestanding -fno-exceptions -fno-rtti -nostdlib \
  -Wl,--no-entry -Wl,--export-all -Wl,--export-memory \
  -o docs/fitcheck.wasm core/fitcheck.cpp
```

Then serve the folder: `python -m http.server 8772 --bind 127.0.0.1` and open
`http://127.0.0.1:8772/`.

```bash
./fitcheck docs/samples/part-gap-0.1mm.stl docs/samples/seat-12mm.stl --limit 0.05
./fitcheck crown.stl prep.stl --limit 0.03 --json
```

The sample files are built by `tools/make_samples.py`.

## Tests

- `tests/test_core.cpp` — 20 checks on boxes built in memory: a 0.1 mm gap,
  touching parts, a 0.5 mm overlap, a part 42 mm away, a 2 mm side gap, a part
  fully inside a seat, a part inside an inward shell, and a short file. The gap
  must match the analytic answer.
- `tests/wasm.test.mjs` — 7 checks against the wasm build in Node, including the
  shipped 0.1 mm sample.
- `docs/tests.html` — 11 checks in the browser against the same wasm file.

GitHub Actions builds the native core, the command line tool and the wasm
module on every push and runs both suites.

## Limits

- Only sampled face centres are measured. Two surfaces can cross without a
  sampled centre sitting on the crossing, so a crossing can read as a small
  gap; the "faces inside B" count is the reliable overlap signal.
- A face within 0.001 mm of B's surface counts as a contact, not an overlap:
  the inside test is a parity count and would call it inside. An overlap thinner
  than 0.001 mm is therefore read as touching, not flagged.
- Only triangle pairs are compared. No repair, no OBJ or 3MF, no volume.
- Units are read as millimetres. STL has no units.
- The wasm build holds one pair at a time.

## License

MIT.
