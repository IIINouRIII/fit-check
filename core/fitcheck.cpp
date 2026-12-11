// Fit Check core - clearance between two STL meshes.
//
// Freestanding C++: no libc, no STL, no exceptions. It builds for wasm32
// (the web page) and as a static library (the command line tool).
//
// Method: sample triangles of part A, and for each centroid find the nearest
// point on the surface of part B. A uniform grid over B plus a ring search
// keeps the search local. A second, short ray test says whether the centroid
// lies inside B, which is a real overlap, not a contact.

typedef unsigned char u8;
typedef unsigned int u32;
typedef int i32;
typedef float f32;

// ---------------------------------------------------------------- memory ----

static const u32 kArenaBytes = 64u << 20;
// Closer than this to B's surface is a contact, not an overlap, in millimetres.
static const f32 kContactMm = 1e-3f;
__attribute__((aligned(16))) static u8 gArena[kArenaBytes];
static u32 gArenaTop = 0;

static void* alloc(u32 bytes) {
  u32 at = (gArenaTop + 15u) & ~15u;
  if (bytes > kArenaBytes || at + bytes > kArenaBytes) return 0;
  gArenaTop = at + bytes;
  void* p = gArena + at;
  u8* b = (u8*)p;
  for (u32 i = 0; i < bytes; i++) b[i] = 0;
  return p;
}

// ------------------------------------------------------------------ input ---

struct Mesh { f32* pos; i32 tris; };

static Mesh gA, gB;
static i32 gError = 0;

static u32 readU32(const u8* p) {
  return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static f32 readF32(const u8* p) {
  union { u32 u; f32 f; } v;
  v.u = readU32(p);
  return v.f;
}

static bool isSpace(u8 c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

static const u8* parseNumber(const u8* p, const u8* end, f32* out) {
  i32 sign = 1;
  while (p < end && isSpace(*p)) p++;
  if (p < end && (*p == '-' || *p == '+')) {
    if (*p == '-') sign = -1;
    p++;
  }
  f32 v = 0;
  bool any = false;
  while (p < end && *p >= '0' && *p <= '9') { v = v * 10 + (f32)(*p - '0'); p++; any = true; }
  if (p < end && *p == '.') {
    p++;
    f32 f = 0.1f;
    while (p < end && *p >= '0' && *p <= '9') { v += (f32)(*p - '0') * f; f *= 0.1f; p++; any = true; }
  }
  if (any && p < end && (*p == 'e' || *p == 'E')) {
    p++;
    i32 es = 1;
    if (p < end && (*p == '-' || *p == '+')) { if (*p == '-') es = -1; p++; }
    i32 ev = 0;
    while (p < end && *p >= '0' && *p <= '9') { ev = ev * 10 + (*p - '0'); p++; }
    if (ev > 64) ev = 64;
    for (i32 i = 0; i < ev; i++) v = es > 0 ? v * 10 : v * 0.1f;
  }
  *out = sign * v;
  return p;
}

static bool wordAt(const u8* p, const u8* end, const char* w) {
  while (*w) {
    if (p >= end || *p != (u8)*w) return false;
    p++; w++;
  }
  return true;
}

static i32 parseAscii(const u8* d, i32 len, Mesh* m) {
  const u8* end = d + len;
  i32 count = 0;
  for (const u8* q = d; q + 6 <= end; q++) {
    if (wordAt(q, end, "vertex") && (q == d || !(q[-1] >= 'a' && q[-1] <= 'z' || q[-1] >= 'A' && q[-1] <= 'Z'))) count++;
  }
  if (count == 0 || count % 3 != 0) return -10;
  if ((u32)count * 3u * 4u > kArenaBytes / 3) return -11;
  f32* pos = (f32*)alloc((u32)count * 3u * 4u);
  if (!pos) return -12;
  i32 at = 0;
  for (const u8* q = d; q + 6 <= end && at < count; q++) {
    if (wordAt(q, end, "vertex") && (q == d || !(q[-1] >= 'a' && q[-1] <= 'z' || q[-1] >= 'A' && q[-1] <= 'Z'))) {
      const u8* r = q + 6;
      f32 x = 0, y = 0, z = 0;
      r = parseNumber(r, end, &x);
      r = parseNumber(r, end, &y);
      r = parseNumber(r, end, &z);
      pos[at * 3] = x; pos[at * 3 + 1] = y; pos[at * 3 + 2] = z;
      at++;
      q = r - 1;
    }
  }
  if (at != count) return -13;
  m->pos = pos;
  m->tris = count / 3;
  return m->tris;
}

static i32 parseBinary(const u8* d, i32 len, Mesh* m) {
  if (len < 84) return -20;
  u32 count = readU32(d + 80);
  if (count == 0) return -21;
  if (84u + count * 50u > (u32)len + 1u) return -22;
  if ((u32)count * 9u * 4u > kArenaBytes / 3) return -23;
  f32* pos = (f32*)alloc((u32)count * 9u * 4u);
  if (!pos) return -24;
  const u8* p = d + 84;
  for (u32 t = 0; t < count; t++) {
    p += 12; // stored normal is ignored, the winding gives the normal
    for (i32 v = 0; v < 9; v++) { pos[t * 9 + v] = readF32(p); p += 4; }
    p += 2;
  }
  m->pos = pos;
  m->tris = (i32)count;
  return m->tris;
}

// Returns the triangle count, or a negative error code.
static i32 loadMesh(const u8* data, i32 len, Mesh* m) {
  if (!data || len < 15) { gError = -1; return -1; }

  if (len >= 84) {
    u32 count = readU32(data + 80);
    if (count > 0 && 84u + count * 50u == (u32)len) {
      i32 r = parseBinary(data, len, m);
      gError = r < 0 ? r : 0;
      return r;
    }
  }
  const u8* p = data;
  const u8* end = data + len;
  while (p < end && isSpace(*p)) p++;
  if (wordAt(p, end, "solid")) {
    i32 r = parseAscii(data, len, m);
    if (r >= 0) { gError = 0; return r; }
  }
  i32 r = parseBinary(data, len, m);
  gError = r < 0 ? r : 0;
  return r;
}

// ------------------------------------------------------------- geometry -----

static f32 sqrtf32(f32 x) { return __builtin_sqrtf(x); }

static f32 gMinB[3], gMaxB[3], gDimsB[3];
static f32 gDimsA[3];
static f32 gCellB;
static i32 gNxB, gNyB, gNzB, gCellsB;
static u32* gStartsB = 0;
static u32* gEntriesB = 0;
static u32 gEntriesMaxB = 0;
static i32 gBigB[512];
static i32 gBigCountB = 0;

static f32 triMin[3], triMax[3];

static i32 clampCell(i32 v, i32 n) { return v < 0 ? 0 : (v >= n ? n - 1 : v); }

static void triBounds(const f32* p) {
  f32 a0 = p[0], a1 = p[1], a2 = p[2];
  f32 b0 = p[3], b1 = p[4], b2 = p[5];
  f32 c0 = p[6], c1 = p[7], c2 = p[8];
  triMin[0] = a0 < b0 ? (a0 < c0 ? a0 : c0) : (b0 < c0 ? b0 : c0);
  triMax[0] = a0 > b0 ? (a0 > c0 ? a0 : c0) : (b0 > c0 ? b0 : c0);
  triMin[1] = a1 < b1 ? (a1 < c1 ? a1 : c1) : (b1 < c1 ? b1 : c1);
  triMax[1] = a1 > b1 ? (a1 > c1 ? a1 : c1) : (b1 > c1 ? b1 : c1);
  triMin[2] = a2 < b2 ? (a2 < c2 ? a2 : c2) : (b2 < c2 ? b2 : c2);
  triMax[2] = a2 > b2 ? (a2 > c2 ? a2 : c2) : (b2 > c2 ? b2 : c2);
}

// Closest point on a triangle (Ericson). Writes the point and returns the
// squared distance.
static f32 closestOnTri(const f32* b, f32 px, f32 py, f32 pz, f32* out) {
  f32 ax = b[0], ay = b[1], az = b[2];
  f32 bx = b[3], by = b[4], bz = b[5];
  f32 cx = b[6], cy = b[7], cz = b[8];
  f32 abx = bx - ax, aby = by - ay, abz = bz - az;
  f32 acx = cx - ax, acy = cy - ay, acz = cz - az;
  f32 apx = px - ax, apy = py - ay, apz = pz - az;
  f32 d1 = abx * apx + aby * apy + abz * apz;
  f32 d2 = acx * apx + acy * apy + acz * apz;

  if (d1 <= 0 && d2 <= 0) {
    out[0] = ax; out[1] = ay; out[2] = az;
    return apx * apx + apy * apy + apz * apz;
  }

  f32 bpx = px - bx, bpy = py - by, bpz = pz - bz;
  f32 d3 = abx * bpx + aby * bpy + abz * bpz;
  f32 d4 = acx * bpx + acy * bpy + acz * bpz;
  if (d3 >= 0 && d4 <= d3) {
    out[0] = bx; out[1] = by; out[2] = bz;
    return bpx * bpx + bpy * bpy + bpz * bpz;
  }

  f32 vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) {
    f32 v = d1 / (d1 - d3);
    out[0] = ax + abx * v; out[1] = ay + aby * v; out[2] = az + abz * v;
    f32 dx = px - out[0], dy = py - out[1], dz = pz - out[2];
    return dx * dx + dy * dy + dz * dz;
  }

  f32 cpx = px - cx, cpy = py - cy, cpz = pz - cz;
  f32 d5 = abx * cpx + aby * cpy + abz * cpz;
  f32 d6 = acx * cpx + acy * cpy + acz * cpz;
  if (d6 >= 0 && d5 <= d6) {
    out[0] = cx; out[1] = cy; out[2] = cz;
    return cpx * cpx + cpy * cpy + cpz * cpz;
  }

  f32 vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) {
    f32 w = d2 / (d2 - d6);
    out[0] = ax + acx * w; out[1] = ay + acy * w; out[2] = az + acz * w;
    f32 dx = px - out[0], dy = py - out[1], dz = pz - out[2];
    return dx * dx + dy * dy + dz * dz;
  }

  f32 va = d3 * d6 - d5 * d4;
  if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
    f32 w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
    out[0] = bx + (cx - bx) * w; out[1] = by + (cy - by) * w; out[2] = bz + (cz - bz) * w;
    f32 dx = px - out[0], dy = py - out[1], dz = pz - out[2];
    return dx * dx + dy * dy + dz * dz;
  }

  f32 denom = 1.0f / (va + vb + vc);
  f32 v = vb * denom, w = vc * denom;
  out[0] = ax + abx * v + acx * w;
  out[1] = ay + aby * v + acy * w;
  out[2] = az + abz * v + acz * w;
  f32 dx = px - out[0], dy = py - out[1], dz = pz - out[2];
  return dx * dx + dy * dy + dz * dz;
}

// Moller-Trumbore. Returns t along the unit ray, or -1.
static f32 hitTriB(i32 t, f32 ox, f32 oy, f32 oz, f32 dx, f32 dy, f32 dz) {
  const f32* p = gB.pos + t * 9;
  f32 e1x = p[3] - p[0], e1y = p[4] - p[1], e1z = p[5] - p[2];
  f32 e2x = p[6] - p[0], e2y = p[7] - p[1], e2z = p[8] - p[2];
  f32 px = dy * e2z - dz * e2y, py = dz * e2x - dx * e2z, pz = dx * e2y - dy * e2x;
  f32 det = e1x * px + e1y * py + e1z * pz;
  if (det > -1e-14f && det < 1e-14f) return -1;
  f32 inv = 1.0f / det;
  f32 tx = ox - p[0], ty = oy - p[1], tz = oz - p[2];
  f32 u = (tx * px + ty * py + tz * pz) * inv;
  if (u < -1e-7f || u > 1.0000001f) return -1;
  f32 qx = ty * e1z - tz * e1y, qy = tz * e1x - tx * e1z, qz = tx * e1y - ty * e1x;
  f32 v = (dx * qx + dy * qy + dz * qz) * inv;
  if (v < -1e-7f || u + v > 1.0000001f) return -1;
  return (e2x * qx + e2y * qy + e2z * qz) * inv;
}

// --------------------------------------------------------------- results ----

static f32* gValues = 0;   // one distance per triangle of A, -1 when not sampled
static f32* gAreas = 0;
static i32 gSampled = 0;
static i32 gHits = 0;
static i32 gInside = 0;
static f32 gStatMin = -1, gStatMedian = -1, gStatMean = -1;
static f32 gPairA[3] = {0, 0, 0}, gPairB[3] = {0, 0, 0};

static void siftDown(f32* a, i32 start, i32 end) {
  i32 root = start;
  while (root * 2 + 1 <= end) {
    i32 child = root * 2 + 1;
    if (child + 1 <= end && a[child] < a[child + 1]) child++;
    if (a[root] < a[child]) {
      f32 tmp = a[root]; a[root] = a[child]; a[child] = tmp;
      root = child;
    } else {
      return;
    }
  }
}

static void heapSort(f32* a, i32 n) {
  for (i32 start = (n - 2) / 2; start >= 0; start--) siftDown(a, start, n - 1);
  for (i32 end = n - 1; end > 0; end--) {
    f32 tmp = a[0]; a[0] = a[end]; a[end] = tmp;
    siftDown(a, 0, end - 1);
  }
}

// Is the point inside B? A ray along +x counts the cells it crosses; a
// triangle may sit in more than one cell, so the hits are made unique first.
static i32 insideB(f32 px, f32 py, f32 pz) {
  f32 hits[128];
  i32 n = 0;
  i32 iy = clampCell((i32)__builtin_floorf((py - gMinB[1]) / gCellB), gNyB);
  i32 iz = clampCell((i32)__builtin_floorf((pz - gMinB[2]) / gCellB), gNzB);
  i32 ix0 = clampCell((i32)__builtin_floorf((px - gMinB[0]) / gCellB), gNxB);

  for (i32 x = ix0; x < gNxB; x++) {
    u32 cell = (u32)(x + gNxB * (iy + gNyB * iz));
    u32 s = gStartsB[cell], e = gStartsB[cell + 1];
    for (u32 k = s; k < e; k++) {
      i32 t = (i32)gEntriesB[k];
      f32 h = hitTriB(t, px, py, pz, 1.0f, 0.0f, 0.0f);
      if (h <= 1e-5f) continue;
      // A triangle can sit in several cells, and a ray through a shared edge
      // hits two triangles at the same point. Both are one crossing.
      bool seen = false;
      for (i32 i = 0; i < n; i++) if (hits[i] - h < 1e-5f && h - hits[i] < 1e-5f) { seen = true; break; }
      if (!seen && n < 128) hits[n++] = h;
    }
  }
  for (i32 i = 0; i < gBigCountB; i++) {
    i32 t = gBigB[i];
    f32 h = hitTriB(t, px, py, pz, 1.0f, 0.0f, 0.0f);
    if (h <= 1e-5f) continue;
    bool seen = false;
    for (i32 j = 0; j < n; j++) if (hits[j] - h < 1e-5f && h - hits[j] < 1e-5f) { seen = true; break; }
    if (!seen && n < 128) hits[n++] = h;
  }
  return n & 1;
}

// Build the grid over B. Returns 0 on success.
static i32 buildGridB() {
  f32 ext = gDimsB[0];
  if (gDimsB[1] > ext) ext = gDimsB[1];
  if (gDimsB[2] > ext) ext = gDimsB[2];
  if (ext <= 0) return -2;

  i32 target = 8;
  while (target < 48 && (i32)target * target * target * 2 < gB.tris) target++;
  gCellB = ext / (f32)target;
  if (gCellB <= 0) gCellB = 1.0f;
  gNxB = (i32)__builtin_ceilf(gDimsB[0] / gCellB); if (gNxB < 1) gNxB = 1;
  gNyB = (i32)__builtin_ceilf(gDimsB[1] / gCellB); if (gNyB < 1) gNyB = 1;
  gNzB = (i32)__builtin_ceilf(gDimsB[2] / gCellB); if (gNzB < 1) gNzB = 1;
  gCellsB = gNxB * gNyB * gNzB;

  u32* counts = (u32*)alloc((u32)(gCellsB + 1) * 4u);
  if (!counts) return -3;

  gBigCountB = 0;
  const i32 kSpanCap = 4096;
  const i32 n = gB.tris;

  for (i32 t = 0; t < n; t++) {
    triBounds(gB.pos + t * 9);
    i32 x0 = clampCell((i32)__builtin_floorf((triMin[0] - gMinB[0]) / gCellB), gNxB);
    i32 x1 = clampCell((i32)__builtin_floorf((triMax[0] - gMinB[0]) / gCellB), gNxB);
    i32 y0 = clampCell((i32)__builtin_floorf((triMin[1] - gMinB[1]) / gCellB), gNyB);
    i32 y1 = clampCell((i32)__builtin_floorf((triMax[1] - gMinB[1]) / gCellB), gNyB);
    i32 z0 = clampCell((i32)__builtin_floorf((triMin[2] - gMinB[2]) / gCellB), gNzB);
    i32 z1 = clampCell((i32)__builtin_floorf((triMax[2] - gMinB[2]) / gCellB), gNzB);

    i32 span = (x1 - x0 + 1) * (y1 - y0 + 1) * (z1 - z0 + 1);
    if (span > kSpanCap) {
      if (gBigCountB < 512) gBigB[gBigCountB++] = t;
      continue;
    }
    for (i32 z = z0; z <= z1; z++)
      for (i32 y = y0; y <= y1; y++)
        for (i32 x = x0; x <= x1; x++)
          counts[x + gNxB * (y + gNyB * z) + 1]++;
  }

  for (i32 i = 0; i < gCellsB; i++) counts[i + 1] += counts[i];
  gEntriesMaxB = counts[gCellsB];
  gStartsB = counts;
  gEntriesB = (u32*)alloc(gEntriesMaxB * 4u + 4u);
  if (!gEntriesB) return -4;

  u32* cursor = (u32*)alloc((u32)gCellsB * 4u + 4u);
  if (!cursor) return -5;
  for (i32 i = 0; i < gCellsB; i++) cursor[i] = counts[i];

  for (i32 t = 0; t < n; t++) {
    triBounds(gB.pos + t * 9);
    i32 x0 = clampCell((i32)__builtin_floorf((triMin[0] - gMinB[0]) / gCellB), gNxB);
    i32 x1 = clampCell((i32)__builtin_floorf((triMax[0] - gMinB[0]) / gCellB), gNxB);
    i32 y0 = clampCell((i32)__builtin_floorf((triMin[1] - gMinB[1]) / gCellB), gNyB);
    i32 y1 = clampCell((i32)__builtin_floorf((triMax[1] - gMinB[1]) / gCellB), gNyB);
    i32 z0 = clampCell((i32)__builtin_floorf((triMin[2] - gMinB[2]) / gCellB), gNzB);
    i32 z1 = clampCell((i32)__builtin_floorf((triMax[2] - gMinB[2]) / gCellB), gNzB);

    i32 span = (x1 - x0 + 1) * (y1 - y0 + 1) * (z1 - z0 + 1);
    if (span > kSpanCap) continue;
    for (i32 z = z0; z <= z1; z++)
      for (i32 y = y0; y <= y1; y++)
        for (i32 x = x0; x <= x1; x++)
          gEntriesB[cursor[x + gNxB * (y + gNyB * z)]++] = (u32)t;
  }
  return 0;
}

static void boundsOf(const f32* pos, i32 tris, f32* mn, f32* mx) {
  mn[0] = mn[1] = mn[2] = 1e30f;
  mx[0] = mx[1] = mx[2] = -1e30f;
  for (i32 i = 0; i < tris * 9; i += 3) {
    for (i32 a = 0; a < 3; a++) {
      f32 v = pos[i + a];
      if (v < mn[a]) mn[a] = v;
      if (v > mx[a]) mx[a] = v;
    }
  }
}

extern "C" {

void fc_reset() {
  gArenaTop = 0;
  gA.pos = 0; gA.tris = 0;
  gB.pos = 0; gB.tris = 0;
  gError = 0;
  gStartsB = 0; gEntriesB = 0; gEntriesMaxB = 0; gBigCountB = 0;
  gValues = 0; gAreas = 0; gSampled = 0; gHits = 0; gInside = 0;
  gStatMin = gStatMedian = gStatMean = -1;
  gPairA[0] = gPairA[1] = gPairA[2] = 0;
  gPairB[0] = gPairB[1] = gPairB[2] = 0;
}

void* fc_alloc(u32 bytes) { return alloc(bytes); }

u32 fc_arena_used() { return gArenaTop; }

i32 fc_load_a(const u8* data, i32 len) { return loadMesh(data, len, &gA); }

i32 fc_load_b(const u8* data, i32 len) { return loadMesh(data, len, &gB); }

i32 fc_error() { return gError; }
i32 fc_triangles_a() { return gA.tris; }
i32 fc_triangles_b() { return gB.tris; }
const f32* fc_positions_a() { return gA.pos; }
const f32* fc_positions_b() { return gB.pos; }
const f32* fc_values() { return gValues; }
const f32* fc_areas() { return gAreas; }
i32 fc_sampled() { return gSampled; }
i32 fc_hits() { return gHits; }
i32 fc_inside() { return gInside; }

// Returns 0 on success, negative on failure.
i32 fc_measure(i32 maxSamples) {
  if (gA.tris <= 0 || !gA.pos || gB.tris <= 0 || !gB.pos) return -1;
  if (maxSamples <= 0) maxSamples = 6000;

  f32 mnA[3], mxA[3], mnB[3], mxB[3];
  boundsOf(gA.pos, gA.tris, mnA, mxA);
  boundsOf(gB.pos, gB.tris, mnB, mxB);
  for (i32 a = 0; a < 3; a++) {
    gMinB[a] = mnB[a];
    gMaxB[a] = mxB[a];
    gDimsB[a] = mxB[a] - mnB[a];
    gDimsA[a] = mxA[a] - mnA[a];
  }

  i32 rc = buildGridB();
  if (rc != 0) return rc;

  // A few centres of B, only to get a first upper bound for the search.
  i32 step = gB.tris / 1500;
  if (step < 1) step = 1;
  i32 coarseCount = (gB.tris + step - 1) / step;
  f32* coarse = (f32*)alloc((u32)coarseCount * 3u * 4u);
  if (!coarse) return -6;
  for (i32 i = 0, t = 0; t < gB.tris; t += step, i++) {
    const f32* p = gB.pos + t * 9;
    coarse[i * 3] = (p[0] + p[3] + p[6]) / 3.0f;
    coarse[i * 3 + 1] = (p[1] + p[4] + p[7]) / 3.0f;
    coarse[i * 3 + 2] = (p[2] + p[5] + p[8]) / 3.0f;
  }

  const i32 n = gA.tris;
  gValues = (f32*)alloc((u32)n * 4u);
  gAreas = (f32*)alloc((u32)n * 4u);
  f32* finite = (f32*)alloc((u32)n * 4u);
  if (!gValues || !gAreas || !finite) return -7;
  for (i32 i = 0; i < n; i++) gValues[i] = -1.0f;

  i32 stride = n / maxSamples;
  if (stride < 1) stride = 1;

  gSampled = 0;
  gHits = 0;
  gInside = 0;
  f32 minV = 1e30f;
  double sum = 0;
  f32 cp[3];
  const i32 maxR = gNxB + gNyB + gNzB;

  for (i32 t = 0; t < n; t += stride) {
    const f32* p = gA.pos + t * 9;
    f32 ux = p[3] - p[0], uy = p[4] - p[1], uz = p[5] - p[2];
    f32 vx = p[6] - p[0], vy = p[7] - p[1], vz = p[8] - p[2];
    f32 nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    f32 area = 0.5f * sqrtf32(nx * nx + ny * ny + nz * nz);
    gAreas[t] = area;
    if (area < 1e-12f) continue;

    f32 px = (p[0] + p[3] + p[6]) / 3.0f;
    f32 py = (p[1] + p[4] + p[7]) / 3.0f;
    f32 pz = (p[2] + p[5] + p[8]) / 3.0f;

    f32 bound2 = 1e30f;
    i32 boundTri = -1;
    for (i32 i = 0; i < coarseCount; i++) {
      f32 dx = px - coarse[i * 3];
      f32 dy = py - coarse[i * 3 + 1];
      f32 dz = pz - coarse[i * 3 + 2];
      f32 d2 = dx * dx + dy * dy + dz * dz;
      if (d2 < bound2) { bound2 = d2; boundTri = i * step; }
    }

    f32 best2 = 1e30f;
    i32 bestTri = -1;
    f32 bestPt[3] = {px, py, pz};

    if (boundTri >= 0) {
      f32 d2 = closestOnTri(gB.pos + boundTri * 9, px, py, pz, cp);
      if (d2 < best2) { best2 = d2; bestTri = boundTri; bestPt[0] = cp[0]; bestPt[1] = cp[1]; bestPt[2] = cp[2]; }
    }

    for (i32 i = 0; i < gBigCountB; i++) {
      i32 bt = gBigB[i];
      f32 d2 = closestOnTri(gB.pos + bt * 9, px, py, pz, cp);
      if (d2 < best2) { best2 = d2; bestTri = bt; bestPt[0] = cp[0]; bestPt[1] = cp[1]; bestPt[2] = cp[2]; }
    }

    i32 cx = clampCell((i32)__builtin_floorf((px - gMinB[0]) / gCellB), gNxB);
    i32 cy = clampCell((i32)__builtin_floorf((py - gMinB[1]) / gCellB), gNyB);
    i32 cz = clampCell((i32)__builtin_floorf((pz - gMinB[2]) / gCellB), gNzB);

    for (i32 r = 0; r <= maxR; r++) {
      if (r > 0) {
        f32 lb = (f32)(r - 1) * gCellB;
        if (lb * lb > best2) break;
      }
      for (i32 dz = -r; dz <= r; dz++) {
        i32 z = cz + dz;
        if (z < 0 || z >= gNzB) continue;
        i32 az = dz < 0 ? -dz : dz;
        for (i32 dy = -r; dy <= r; dy++) {
          i32 y = cy + dy;
          if (y < 0 || y >= gNyB) continue;
          i32 ay = dy < 0 ? -dy : dy;
          for (i32 dx = -r; dx <= r; dx++) {
            if (r > 0 && az != r && ay != r && (dx < 0 ? -dx : dx) != r) continue;
            i32 x = cx + dx;
            if (x < 0 || x >= gNxB) continue;
            u32 cell = (u32)(x + gNxB * (y + gNyB * z));
            u32 s = gStartsB[cell], e = gStartsB[cell + 1];
            for (u32 k = s; k < e; k++) {
              i32 bt = (i32)gEntriesB[k];
              f32 d2 = closestOnTri(gB.pos + bt * 9, px, py, pz, cp);
              if (d2 < best2) {
                best2 = d2;
                bestTri = bt;
                bestPt[0] = cp[0]; bestPt[1] = cp[1]; bestPt[2] = cp[2];
              }
            }
          }
        }
      }
    }

    gSampled++;
    if (bestTri >= 0) {
      f32 h = sqrtf32(best2);
      // A face inside B has no clearance, so it reads as zero. The distance to
      // the surface of B would only hide the overlap behind a number.
      // A face that lies on the surface is a contact, not an overlap: the
      // parity test can call such a point inside, so a face with no clearance
      // stays a touch and is not counted here. The epsilon is 0.001 mm.
      if (h > kContactMm && insideB(px, py, pz)) { gInside++; h = 0; }
      gValues[t] = h;
      finite[gHits++] = h;
      sum += (double)h;
      if (h < minV) {
        minV = h;
        gPairA[0] = px; gPairA[1] = py; gPairA[2] = pz;
        gPairB[0] = bestPt[0]; gPairB[1] = bestPt[1]; gPairB[2] = bestPt[2];
      }
    }
  }

  // Area for the faces that were not sampled, so the heat map is complete.
  for (i32 t = 0; t < n; t++) {
    if (gAreas[t] > 0) continue;
    const f32* p = gA.pos + t * 9;
    f32 ux = p[3] - p[0], uy = p[4] - p[1], uz = p[5] - p[2];
    f32 vx = p[6] - p[0], vy = p[7] - p[1], vz = p[8] - p[2];
    f32 nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    gAreas[t] = 0.5f * sqrtf32(nx * nx + ny * ny + nz * nz);
  }

  if (gHits == 0) {
    gStatMin = gStatMedian = gStatMean = -1;
    return 0;
  }

  heapSort(finite, gHits);
  gStatMin = minV;
  gStatMedian = finite[gHits / 2];
  gStatMean = (f32)(sum / (double)gHits);
  return 0;
}

// 20 floats: trisA, trisB, sampled, hits, min, median, mean, dimsA,
// dimsB, inside, closest point on A, closest point on B.
void fc_summary(f32* out) {
  out[0] = (f32)gA.tris;
  out[1] = (f32)gB.tris;
  out[2] = (f32)gSampled;
  out[3] = (f32)gHits;
  out[4] = gStatMin;
  out[5] = gStatMedian;
  out[6] = gStatMean;
  out[7] = gDimsA[0];
  out[8] = gDimsA[1];
  out[9] = gDimsA[2];
  out[10] = gDimsB[0];
  out[11] = gDimsB[1];
  out[12] = gDimsB[2];
  out[13] = (f32)gInside;
  out[14] = gPairA[0];
  out[15] = gPairA[1];
  out[16] = gPairA[2];
  out[17] = gPairB[0];
  out[18] = gPairB[1];
  out[19] = gPairB[2];
}

} // extern "C"
