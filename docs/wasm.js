// Loader for the C++ core compiled to WebAssembly. No emscripten, no libc:
// the module exports plain C functions and one memory.

(function (root) {
  'use strict';

  const ERRORS = {
    '-1': 'The file is empty or unreadable.',
    '-10': 'The ASCII STL has no complete triangles.',
    '-11': 'The mesh is too big for the core.',
    '-12': 'Not enough memory for the vertices.',
    '-13': 'The ASCII STL ended early.',
    '-20': 'The file is too small to be a binary STL.',
    '-21': 'The binary STL has zero triangles.',
    '-22': 'The binary STL header does not match the file size.',
    '-23': 'The mesh is too big for the core.',
    '-24': 'Not enough memory for the vertices.'
  };

  function errorText(code) {
    return ERRORS[String(code)] || 'The core rejected the file (' + code + ').';
  }

  function Core(exports) {
    this.ex = exports;
  }

  Core.prototype.reset = function () {
    this.ex.fc_reset();
  };

  Core.prototype.copy = function (bytes) {
    const ex = this.ex;
    const ptr = ex.fc_alloc(bytes.byteLength);
    if (!ptr) throw new Error('The files are too big for the core.');
    new Uint8Array(ex.memory.buffer, ptr, bytes.byteLength).set(bytes);
    return ptr;
  };

  Core.prototype.loadPart = function (bytes) {
    const tris = this.ex.fc_load_a(this.copy(bytes), bytes.byteLength);
    if (tris <= 0) throw new Error('Part A: ' + errorText(tris));
    return tris;
  };

  Core.prototype.loadSeat = function (bytes) {
    const tris = this.ex.fc_load_b(this.copy(bytes), bytes.byteLength);
    if (tris <= 0) throw new Error('Part B: ' + errorText(tris));
    return tris;
  };

  Core.prototype.measure = function (maxSamples) {
    const ex = this.ex;
    const rc = ex.fc_measure(maxSamples || 6000);
    if (rc !== 0) throw new Error('Measurement failed (code ' + rc + ').');

    const n = ex.fc_triangles_a();
    const m = ex.fc_triangles_b();
    const summaryPtr = ex.fc_alloc(80);
    if (!summaryPtr) throw new Error('Not enough memory for the result.');
    ex.fc_summary(summaryPtr);

    const buf = ex.memory.buffer;
    const s = new Float32Array(buf, summaryPtr, 20).slice();

    return {
      trianglesA: n,
      trianglesB: m,
      sampled: s[2],
      hits: s[3],
      min: s[4],
      median: s[5],
      mean: s[6],
      dimsA: [s[7], s[8], s[9]],
      dimsB: [s[10], s[11], s[12]],
      inside: s[13],
      closestA: [s[14], s[15], s[16]],
      closestB: [s[17], s[18], s[19]],
      values: new Float32Array(buf, ex.fc_values(), n).slice(),
      areas: new Float32Array(buf, ex.fc_areas(), n).slice(),
      positionsA: new Float32Array(buf, ex.fc_positions_a(), n * 9).slice(),
      positionsB: new Float32Array(buf, ex.fc_positions_b(), m * 9).slice()
    };
  };

  async function load(url) {
    const res = await fetch(url);
    if (!res.ok) throw new Error('Cannot load the core (' + res.status + ').');
    const bytes = await res.arrayBuffer();
    const { instance } = await WebAssembly.instantiate(bytes, {});
    if (!instance.exports.fc_load_a) throw new Error('The core has no fc_load_a export.');
    return new Core(instance.exports);
  }

  root.FitCheckCore = { load: load };
})(typeof window !== 'undefined' ? window : globalThis);
