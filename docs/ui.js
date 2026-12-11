(function () {
  'use strict';

  const canvas = document.getElementById('view');
  const ctx = canvas.getContext('2d');
  const rowsEl = document.getElementById('rows');
  const verdictEl = document.getElementById('verdict');
  const hintEl = document.getElementById('viewHint');
  const copyBtn = document.getElementById('copy');
  const jsonBtn = document.getElementById('json');
  const rawEl = document.getElementById('raw');
  const legend = document.getElementById('legend');
  const bar = document.getElementById('bar');
  const midLabel = document.getElementById('midLabel');
  const limitInput = document.getElementById('limit');
  const limitValue = document.getElementById('limitValue');
  const closeOnlyInput = document.getElementById('closeOnly');
  const nameA = document.getElementById('nameA');
  const nameB = document.getElementById('nameB');
  const dropA = document.getElementById('dropA');
  const dropB = document.getElementById('dropB');
  const fileA = document.getElementById('fileA');
  const fileB = document.getElementById('fileB');

  const SAMPLES = {
    sampleGap: { part: 'samples/part-gap-0.1mm.stl', seat: 'samples/seat-12mm.stl' },
    sampleTouch: { part: 'samples/part-touching.stl', seat: 'samples/seat-12mm.stl' },
    sampleOverlap: { part: 'samples/part-overlap-0.5mm.stl', seat: 'samples/seat-12mm.stl' }
  };

  let core = null;
  let bytesA = null;
  let bytesB = null;
  let labelA = '';
  let labelB = '';
  let model = null;      // { part, seat, result }
  let limit = 0.05;
  let closeOnly = false;
  let angle = 0.6;
  let tilt = 0.42;
  let palette = [];
  let drag = null;

  const MAX_DRAW = 30000;
  const fmt = (n, d) => (isFinite(n) ? n.toLocaleString('en-US', { minimumFractionDigits: d, maximumFractionDigits: d }) : '—');

  // ------------------------------------------------------------- colour ----

  function hslToRgb(h, s, l) {
    s /= 100; l /= 100;
    const k = (n) => (n + h / 30) % 12;
    const a = s * Math.min(l, 1 - l);
    const f = (n) => l - a * Math.max(-1, Math.min(k(n) - 3, Math.min(9 - k(n), 1)));
    return [Math.round(255 * f(0)), Math.round(255 * f(8)), Math.round(255 * f(4))];
  }

  // ratio = gap / limit. Red at contact, amber at the limit, green and blue
  // when the faces are far apart.
  function colourFor(ratio) {
    let h;
    if (ratio < 1) h = 45 * Math.max(0, ratio);
    else if (ratio < 3) h = 45 + 95 * (ratio - 1) / 2;
    else h = 140 + 70 * Math.min(1, (ratio - 3) / 6);
    return hslToRgb(h, 72, 55);
  }

  const SHADES = 8;

  function shadeString(rgb, level) {
    const f = 0.55 + 0.45 * (level / (SHADES - 1));
    return 'rgb(' + Math.round(rgb[0] * f) + ',' + Math.round(rgb[1] * f) + ',' + Math.round(rgb[2] * f) + ')';
  }

  function buildPalette() {
    palette = new Array(256);
    for (let i = 0; i < 256; i++) {
      const rgb = colourFor(9 * Math.pow(i / 255, 2));
      const set = new Array(SHADES);
      for (let k = 0; k < SHADES; k++) set[k] = shadeString(rgb, k);
      palette[i] = set;
    }
    const at = (ratio, stop) => 'rgb(' + colourFor(ratio).join(',') + ') ' + stop;
    bar.style.background = 'linear-gradient(90deg, ' + at(0, '0%') + ', ' + at(1, '33%') + ', ' + at(3, '100%') + ')';
  }

  function paletteIndex(value) {
    const r = value / limit;
    return Math.round(255 * Math.sqrt(Math.min(1, Math.max(0, r / 9))));
  }

  // -------------------------------------------------------------- state ----

  function setVerdict(kind, text) {
    verdictEl.className = 'verdict ' + kind;
    verdictEl.lastElementChild.textContent = text;
  }

  function row(label, value, cls) {
    const div = document.createElement('div');
    div.className = 'row';
    const a = document.createElement('span'); a.textContent = label;
    const b = document.createElement('b'); b.textContent = value;
    if (cls) b.className = cls;
    div.append(a, b);
    rowsEl.appendChild(div);
  }

  function statsFor(result) {
    const v = result.values, a = result.areas;
    let nearArea = 0, total = 0, nearFaces = 0;
    for (let i = 0; i < v.length; i++) {
      if (v[i] < 0) continue;
      total += a[i];
      if (v[i] < limit) { nearArea += a[i]; nearFaces++; }
    }
    return { nearShare: total > 0 ? nearArea / total : 0, nearFaces: nearFaces };
  }

  function report() {
    if (!model) return;
    const r = model.result;
    const s = statsFor(r);
    rowsEl.innerHTML = '';
    row('Part A', labelA);
    row('Part B', labelB);
    row('Triangles A · B', r.trianglesA.toLocaleString() + ' · ' + r.trianglesB.toLocaleString());
    row('Size A', fmt(r.dimsA[0], 2) + ' × ' + fmt(r.dimsA[1], 2) + ' × ' + fmt(r.dimsA[2], 2) + ' mm');
    row('Size B', fmt(r.dimsB[0], 2) + ' × ' + fmt(r.dimsB[1], 2) + ' × ' + fmt(r.dimsB[2], 2) + ' mm');
    row('Smallest gap', fmt(r.min, 3) + ' mm', r.min < limit ? 'warn' : '');
    row('Median gap', fmt(r.median, 3) + ' mm');
    row('Mean gap', fmt(r.mean, 3) + ' mm');
    row('Under ' + fmt(limit, 2) + ' mm',
      s.nearFaces.toLocaleString() + ' faces · ' + fmt(s.nearShare * 100, 1) + ' % of the area',
      s.nearFaces ? 'warn' : '');
    if (r.inside > 0) row('Faces inside B', r.inside.toLocaleString() + ' (overlap)', 'warn');

    if (r.inside > 0) setVerdict('broken', 'Overlap · ' + r.inside + ' faces of A are inside B');
    else if (r.min >= 0 && r.min < 0.002) setVerdict('broken', 'Touching · the smallest gap is 0 mm');
    else if (s.nearFaces > 0) setVerdict('warn', s.nearFaces + ' faces closer than ' + fmt(limit, 2) + ' mm');
    else setVerdict('ok', 'No face closer than ' + fmt(limit, 2) + ' mm');

    midLabel.textContent = 'limit ' + fmt(limit, 2) + ' mm';
    copyBtn.disabled = false;
    jsonBtn.disabled = false;
  }

  // --------------------------------------------------------------- draw ----

  function resize() {
    const w = canvas.clientWidth || 600, h = canvas.clientHeight || 340;
    const dpr = window.devicePixelRatio || 1;
    if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr)) {
      canvas.width = Math.round(w * dpr);
      canvas.height = Math.round(h * dpr);
    }
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    return { w: w, h: h };
  }

  function buildModel(pos, tris) {
    const n = tris;
    const normals = new Float32Array(n * 3);
    let minX = Infinity, minY = Infinity, minZ = Infinity;
    let maxX = -Infinity, maxY = -Infinity, maxZ = -Infinity;
    for (let i = 0; i < n * 9; i += 3) {
      if (pos[i] < minX) minX = pos[i];
      if (pos[i + 1] < minY) minY = pos[i + 1];
      if (pos[i + 2] < minZ) minZ = pos[i + 2];
      if (pos[i] > maxX) maxX = pos[i];
      if (pos[i + 1] > maxY) maxY = pos[i + 1];
      if (pos[i + 2] > maxZ) maxZ = pos[i + 2];
    }
    for (let t = 0; t < n; t++) {
      const o = t * 9;
      const ux = pos[o + 3] - pos[o], uy = pos[o + 4] - pos[o + 1], uz = pos[o + 5] - pos[o + 2];
      const vx = pos[o + 6] - pos[o], vy = pos[o + 7] - pos[o + 1], vz = pos[o + 8] - pos[o + 2];
      const nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
      const len = Math.sqrt(nx * nx + ny * ny + nz * nz) || 1;
      normals[t * 3] = nx / len;
      normals[t * 3 + 1] = ny / len;
      normals[t * 3 + 2] = nz / len;
    }
    return {
      pos: pos, tris: n, normals: normals,
      dims: [maxX - minX, maxY - minY, maxZ - minZ],
      center: [(minX + maxX) / 2, (minY + maxY) / 2, (minZ + maxZ) / 2],
      sx: new Float32Array(n * 3),
      sy: new Float32Array(n * 3),
      dep: new Float32Array(n),
      order: new Uint32Array(n),
      shades: new Uint8Array(n)
    };
  }

  function projectMesh(m, view, center, scale) {
    const w = view.w, h = view.h;
    const ca = Math.cos(angle), sa = Math.sin(angle);
    const ct = Math.cos(tilt), st = Math.sin(tilt);
    const px = m.pos, n = m.tris;
    const step = Math.ceil(n / MAX_DRAW);
    const count = Math.ceil(n / step);
    const nrm = m.normals;

    let k = 0;
    for (let t = 0; t < n; t += step) {
      let sum = 0;
      for (let v = 0; v < 3; v++) {
        const o = (t * 3 + v) * 3;
        const x = px[o] - center[0];
        const y = px[o + 1] - center[1];
        const z = px[o + 2] - center[2];
        const rx = x * ca + z * sa;
        const rz = -x * sa + z * ca;
        const ry = y * ct - rz * st;
        const rz2 = y * st + rz * ct;
        m.sx[t * 3 + v] = w / 2 + rx * scale;
        m.sy[t * 3 + v] = h / 2 - ry * scale;
        sum += rz2;
      }
      m.dep[t] = sum / 3;
      const no = t * 3;
      const nx = nrm[no], ny = nrm[no + 1], nz = nrm[no + 2];
      const nxr = nx * ca + nz * sa;
      const nzr = -nx * sa + nz * ca;
      const nyr = ny * ct - nzr * st;
      const nz2 = ny * st + nzr * ct;
      const b = 0.35 + 0.65 * Math.abs(nz2);
      m.shades[t] = Math.max(0, Math.min(SHADES - 1, Math.round((b - 0.35) / 0.65 * (SHADES - 1))));
      m.order[k++] = t;
    }

    const view2 = m.order.subarray(0, count);
    view2.sort(function (a, b) { return m.dep[a] - m.dep[b]; });
    return { list: view2, count: count };
  }

  function draw() {
    const size = resize();
    ctx.clearRect(0, 0, size.w, size.h);
    if (!model) return;

    const a = model.part, b = model.seat;
    const maxDim = Math.max(a.dims[0], a.dims[1], a.dims[2], b.dims[0], b.dims[1], b.dims[2]) || 1;
    const scale = 0.66 * Math.min(size.w, size.h) / maxDim;
    // Turn around the middle of both parts, so they stay in the frame.
    const center = [
      (a.center[0] + b.center[0]) / 2,
      (a.center[1] + b.center[1]) / 2,
      (a.center[2] + b.center[2]) / 2
    ];

    const seat = projectMesh(b, size, center, scale);
    const grey = [];
    for (let s = 0; s < SHADES; s++) {
      const f = 0.55 + 0.45 * (s / (SHADES - 1));
      grey.push('rgb(' + Math.round(96 * f) + ',' + Math.round(108 * f) + ',' + Math.round(128 * f) + ')');
    }

    for (let i = 0; i < seat.count; i++) {
      const t = seat.list[i];
      ctx.fillStyle = grey[b.shades[t]];
      const o = t * 3;
      ctx.beginPath();
      ctx.moveTo(b.sx[o], b.sy[o]);
      ctx.lineTo(b.sx[o + 1], b.sy[o + 1]);
      ctx.lineTo(b.sx[o + 2], b.sy[o + 2]);
      ctx.closePath();
      ctx.fill();
    }

    const part = projectMesh(a, size, center, scale);
    const vals = model.result.values;
    const missing = 'rgba(124, 138, 160, 0.35)';
    for (let i = 0; i < part.count; i++) {
      const t = part.list[i];
      const value = vals[t];
      if (closeOnly && (value < 0 || value >= limit)) continue;
      ctx.fillStyle = value < 0 ? missing : palette[paletteIndex(value)][a.shades[t]];
      const o = t * 3;
      ctx.beginPath();
      ctx.moveTo(a.sx[o], a.sy[o]);
      ctx.lineTo(a.sx[o + 1], a.sy[o + 1]);
      ctx.lineTo(a.sx[o + 2], a.sy[o + 2]);
      ctx.closePath();
      ctx.fill();
    }

    // The closest pair: a short line between the two surfaces.
    const ca = Math.cos(angle), sa = Math.sin(angle);
    const ct = Math.cos(tilt), st = Math.sin(tilt);
    const toScreen = function (p) {
      const x = p[0] - center[0], y = p[1] - center[1], z = p[2] - center[2];
      const rx = x * ca + z * sa;
      const rz = -x * sa + z * ca;
      const ry = y * ct - rz * st;
      return [size.w / 2 + rx * scale, size.h / 2 - ry * scale];
    };
    const pa = toScreen(model.result.closestA);
    const pb = toScreen(model.result.closestB);
    ctx.strokeStyle = '#ff9f43';
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.moveTo(pa[0], pa[1]);
    ctx.lineTo(pb[0], pb[1]);
    ctx.stroke();
    ctx.fillStyle = '#ff9f43';
    for (const p of [pa, pb]) {
      ctx.beginPath();
      ctx.arc(p[0], p[1], 3.5, 0, Math.PI * 2);
      ctx.fill();
    }
  }

  // --------------------------------------------------------------- file ----

  function setBusy(on) {
    if (on) hintEl.textContent = 'Measuring…';
  }

  function fail(message) {
    model = null;
    rowsEl.innerHTML = '';
    setVerdict('broken', message);
    hintEl.textContent = 'No model loaded.';
    legend.classList.add('hidden');
    copyBtn.disabled = true;
    jsonBtn.disabled = true;
    rawEl.classList.add('hidden');
    ctx.clearRect(0, 0, canvas.width, canvas.height);
  }

  function run() {
    if (!core || !bytesA || !bytesB) return;
    setBusy(true);
    setTimeout(function () {
      try {
        core.reset();
        core.loadPart(bytesA);
        core.loadSeat(bytesB);
        const result = core.measure(6000);
        model = {
          result: result,
          part: buildModel(result.positionsA, result.trianglesA),
          seat: buildModel(result.positionsB, result.trianglesB)
        };
        hintEl.textContent = 'Drag to turn. Orange marks the closest pair.';
        legend.classList.remove('hidden');
        report();
        draw();
      } catch (err) {
        fail(err.message);
      }
    }, 20);
  }

  function readSlot(slot, file) {
    if (!core) { fail('The core is still loading.'); return; }
    const reader = new FileReader();
    reader.onload = function () {
      if (slot === 'A') { bytesA = new Uint8Array(reader.result); labelA = file.name; nameA.textContent = file.name; }
      else { bytesB = new Uint8Array(reader.result); labelB = file.name; nameB.textContent = file.name; }
      const slotEl = slot === 'A' ? dropA : dropB;
      slotEl.classList.add('loaded');
      run();
    };
    reader.onerror = function () { fail('The file could not be read.'); };
    reader.readAsArrayBuffer(file);
  }

  function readSample(part, seat) {
    if (!core) return;
    hintEl.textContent = 'Loading the sample…';
    Promise.all([fetch(part), fetch(seat)]).then(function (res) {
      if (!res[0].ok || !res[1].ok) throw new Error('Cannot load the sample.');
      return Promise.all([res[0].arrayBuffer(), res[1].arrayBuffer()]);
    }).then(function (buf) {
      bytesA = new Uint8Array(buf[0]);
      bytesB = new Uint8Array(buf[1]);
      labelA = part.replace(/^samples\//, '');
      labelB = seat.replace(/^samples\//, '');
      nameA.textContent = labelA;
      nameB.textContent = labelB;
      dropA.classList.add('loaded');
      dropB.classList.add('loaded');
      run();
    }).catch(function (err) { fail(err.message); });
  }

  // -------------------------------------------------------------- export ---

  function summaryText() {
    const r = model.result;
    const s = statsFor(r);
    return [
      'Fit Check — ' + labelA + ' against ' + labelB,
      'Smallest gap ' + fmt(r.min, 3) + ' mm, median ' + fmt(r.median, 3) + ' mm, mean ' + fmt(r.mean, 3) + ' mm',
      'Under ' + fmt(limit, 2) + ' mm: ' + s.nearFaces + ' of ' + r.trianglesA + ' faces, ' + fmt(s.nearShare * 100, 1) + ' % of the area',
      'Faces inside part B: ' + r.inside,
      'Size A ' + fmt(r.dimsA[0], 2) + ' × ' + fmt(r.dimsA[1], 2) + ' × ' + fmt(r.dimsA[2], 2) + ' mm',
      'Size B ' + fmt(r.dimsB[0], 2) + ' × ' + fmt(r.dimsB[1], 2) + ' × ' + fmt(r.dimsB[2], 2) + ' mm',
      'Measured with the Fit Check C++ core in WebAssembly.'
    ].join('\n');
  }

  function summaryJson() {
    const r = model.result;
    const s = statsFor(r);
    return JSON.stringify({
      part: labelA,
      seat: labelB,
      trianglesPart: r.trianglesA,
      trianglesSeat: r.trianglesB,
      sampled: r.sampled,
      measured: r.hits,
      sizePartMm: r.dimsA.map(function (d) { return +d.toFixed(3); }),
      sizeSeatMm: r.dimsB.map(function (d) { return +d.toFixed(3); }),
      smallestGapMm: +r.min.toFixed(4),
      medianGapMm: +r.median.toFixed(4),
      meanGapMm: +r.mean.toFixed(4),
      limitMm: limit,
      facesWithinLimit: s.nearFaces,
      areaWithinLimitPercent: +(s.nearShare * 100).toFixed(2),
      facesInsideSeat: r.inside,
      closestOnPart: r.closestA.map(function (d) { return +d.toFixed(3); }),
      closestOnSeat: r.closestB.map(function (d) { return +d.toFixed(3); })
    }, null, 2);
  }

  // --------------------------------------------------------------- wire ----

  function wireDrop(slotEl, input, slot) {
    slotEl.addEventListener('click', function () { input.click(); });
    slotEl.addEventListener('keydown', function (e) {
      if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); input.click(); }
    });
    input.addEventListener('change', function () {
      if (input.files && input.files[0]) readSlot(slot, input.files[0]);
      input.value = '';
    });
    ['dragenter', 'dragover'].forEach(function (type) {
      slotEl.addEventListener(type, function (e) { e.preventDefault(); slotEl.classList.add('hot'); });
    });
    ['dragleave', 'drop'].forEach(function (type) {
      slotEl.addEventListener(type, function (e) { e.preventDefault(); slotEl.classList.remove('hot'); });
    });
    slotEl.addEventListener('drop', function (e) {
      const file = e.dataTransfer.files && e.dataTransfer.files[0];
      if (file) readSlot(slot, file);
    });
  }

  wireDrop(dropA, fileA, 'A');
  wireDrop(dropB, fileB, 'B');

  Object.keys(SAMPLES).forEach(function (id) {
    document.getElementById(id).addEventListener('click', function () {
      readSample(SAMPLES[id].part, SAMPLES[id].seat);
    });
  });

  limitInput.addEventListener('input', function () {
    limit = Number(limitInput.value);
    limitValue.textContent = fmt(limit, 2) + ' mm';
    buildPalette();
    if (model) { report(); draw(); }
  });

  closeOnlyInput.addEventListener('change', function () {
    closeOnly = closeOnlyInput.checked;
    draw();
  });

  copyBtn.addEventListener('click', function () {
    if (!model) return;
    navigator.clipboard.writeText(summaryText()).then(function () {
      copyBtn.textContent = 'Copied';
      setTimeout(function () { copyBtn.textContent = 'Copy report'; }, 1400);
    });
  });

  jsonBtn.addEventListener('click', function () {
    if (!model) return;
    rawEl.textContent = summaryJson();
    rawEl.classList.remove('hidden');
    const blob = new Blob([rawEl.textContent], { type: 'application/json' });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = (labelA.replace(/\.stl$/i, '') || 'part') + '-fit-check.json';
    a.click();
    setTimeout(function () { URL.revokeObjectURL(a.href); }, 4000);
  });

  canvas.addEventListener('pointerdown', function (e) {
    if (!model) return;
    drag = { x: e.clientX, y: e.clientY };
    canvas.classList.add('dragging');
    canvas.setPointerCapture(e.pointerId);
  });
  canvas.addEventListener('pointermove', function (e) {
    if (!drag) return;
    angle += (e.clientX - drag.x) * 0.01;
    tilt += (e.clientY - drag.y) * 0.006;
    tilt = Math.max(-1.3, Math.min(1.3, tilt));
    drag = { x: e.clientX, y: e.clientY };
    draw();
  });
  ['pointerup', 'pointercancel'].forEach(function (type) {
    canvas.addEventListener(type, function () {
      drag = null;
      canvas.classList.remove('dragging');
    });
  });
  window.addEventListener('resize', draw);

  // --------------------------------------------------------------- boot ----

  buildPalette();
  limitValue.textContent = fmt(limit, 2) + ' mm';
  draw();

  FitCheckCore.load('fitcheck.wasm').then(function (c) {
    core = c;
    Object.keys(SAMPLES).forEach(function (id) { document.getElementById(id).disabled = false; });
    hintEl.textContent = 'Ready. Drop two STLs or try a sample.';
  }).catch(function (err) {
    setVerdict('broken', err.message);
  });
})();
