import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

const here = dirname(fileURLToPath(import.meta.url));
const wasm = readFileSync(join(here, '..', 'docs', 'fitcheck.wasm'));
const { instance } = await WebAssembly.instantiate(wasm, {});
const ex = instance.exports;

const FACES = [
  [0, 2, 1], [0, 3, 2], [4, 5, 6], [4, 6, 7],
  [0, 1, 5], [0, 5, 4], [1, 2, 6], [1, 6, 5],
  [2, 3, 7], [2, 7, 6], [3, 0, 4], [3, 4, 7]
];

function box(x, y, z, sx, sy, sz, inward) {
  const v = [
    [x, y, z], [x + sx, y, z], [x + sx, y + sy, z], [x, y + sy, z],
    [x, y, z + sz], [x + sx, y, z + sz], [x + sx, y + sy, z + sz], [x, y + sy, z + sz]
  ];
  return FACES.map((f) => {
    const t = [v[f[0]], v[f[1]], v[f[2]]];
    return inward ? [t[0], t[2], t[1]] : t;
  });
}

function binaryStl(tris) {
  const buf = new ArrayBuffer(84 + tris.length * 50);
  const dv = new DataView(buf);
  dv.setUint32(80, tris.length, true);
  let o = 84;
  for (const t of tris) {
    o += 12;
    for (const v of t) {
      dv.setFloat32(o, v[0], true);
      dv.setFloat32(o + 4, v[1], true);
      dv.setFloat32(o + 8, v[2], true);
      o += 12;
    }
    o += 2;
  }
  return new Uint8Array(buf);
}

function asciiStl(tris) {
  let s = 'solid test\n';
  for (const t of tris) {
    s += 'facet normal 0 0 0\nouter loop\n';
    for (const v of t) s += 'vertex ' + v[0] + ' ' + v[1] + ' ' + v[2] + '\n';
    s += 'endloop\nendfacet\n';
  }
  return new TextEncoder().encode(s + 'endsolid test\n');
}

function put(bytes) {
  const ptr = ex.fc_alloc(bytes.length);
  assert.ok(ptr, 'the core allocates the file');
  new Uint8Array(ex.memory.buffer, ptr, bytes.length).set(bytes);
  return ptr;
}

function run(a, b) {
  ex.fc_reset();
  assert.ok(ex.fc_load_a(put(a), a.length) > 0, 'part loads');
  assert.ok(ex.fc_load_b(put(b), b.length) > 0, 'seat loads');
  assert.equal(ex.fc_measure(6000), 0, 'the core measures');

  const sPtr = ex.fc_alloc(80);
  ex.fc_summary(sPtr);
  const s = new Float32Array(ex.memory.buffer, sPtr, 20).slice();
  const n = ex.fc_triangles_a();
  return {
    trianglesA: n,
    trianglesB: ex.fc_triangles_b(),
    sampled: s[2],
    min: s[4],
    median: s[5],
    mean: s[6],
    inside: s[13],
    values: new Float32Array(ex.memory.buffer, ex.fc_values(), n).slice()
  };
}

const seat = binaryStl(box(0, 0, 0, 12, 12, 8, false));

test('a 0.1 mm gap reads 0.1 mm', () => {
  const r = run(binaryStl(box(2, 2, 8.1, 8, 8, 4, false)), seat);
  assert.equal(r.trianglesA, 12);
  assert.equal(r.trianglesB, 12);
  assert.ok(Math.abs(r.min - 0.1) < 0.002);
  assert.equal(r.inside, 0);
});

test('touching parts read zero', () => {
  const r = run(binaryStl(box(2, 2, 8.0, 8, 8, 4, false)), seat);
  assert.ok(r.min < 0.002);
  assert.equal(r.inside, 0, 'a contact is not an overlap');
});

test('an overlapping part reports faces inside the seat', () => {
  const r = run(binaryStl(box(2, 2, 7.5, 8, 8, 4, false)), seat);
  assert.ok(r.inside > 0);
  assert.ok(r.min < 0.002, 'a face inside reads as zero');
});

test('a part 42 mm above reads 42 mm', () => {
  const r = run(binaryStl(box(2, 2, 50, 8, 8, 4, false)), seat);
  assert.ok(Math.abs(r.min - 42) < 0.1);
});

test('ASCII STL parses', () => {
  const r = run(asciiStl(box(2, 2, 10, 8, 8, 4, false)), seat);
  assert.equal(r.trianglesA, 12);
  assert.ok(Math.abs(r.min - 2) < 0.01);
});

test('a short file is rejected', () => {
  ex.fc_reset();
  const ptr = ex.fc_alloc(8);
  new Uint8Array(ex.memory.buffer, ptr, 8).fill(0);
  assert.ok(ex.fc_load_a(ptr, 8) < 0);
});

test('the shipped 0.1 mm sample matches the core', () => {
  const s = readFileSync(join(here, '..', 'docs', 'samples', 'seat-12mm.stl'));
  const p = readFileSync(join(here, '..', 'docs', 'samples', 'part-gap-0.1mm.stl'));
  const r = run(new Uint8Array(p), new Uint8Array(s));
  assert.ok(Math.abs(r.min - 0.1) < 0.002);
});
