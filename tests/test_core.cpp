// Native test for the Fit Check core. Builds boxes in memory and checks the
// clearance against the analytic answer.

#include <cstdio>
#include <cstring>
#include <vector>

extern "C" {
int fc_load_a(const unsigned char* data, int len);
int fc_load_b(const unsigned char* data, int len);
void fc_reset();
int fc_measure(int maxSamples);
void fc_summary(float* out);
const float* fc_values();
}

static int failures = 0;

static void check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) failures++;
}

static void push(std::vector<unsigned char>& out, const void* p, size_t n) {
  const unsigned char* b = (const unsigned char*)p;
  out.insert(out.end(), b, b + n);
}

struct Vec { float x, y, z; };

static void face(std::vector<unsigned char>& out, Vec a, Vec b, Vec c) {
  float n[3] = {0, 0, 0};
  push(out, n, 12);
  for (Vec v : {a, b, c}) { float p[3] = {v.x, v.y, v.z}; push(out, p, 12); }
  unsigned short attr = 0;
  push(out, &attr, 2);
}

static const int FACES[12][3] = {
  {0,2,1},{0,3,2},{4,5,6},{4,6,7},{0,1,5},{0,5,4},
  {1,2,6},{1,6,5},{2,3,7},{2,7,6},{3,0,4},{3,4,7}
};

static std::vector<unsigned char> boxStl(float x, float y, float z, float sx, float sy, float sz, bool inward) {
  Vec v[8] = {
    {x, y, z}, {x+sx, y, z}, {x+sx, y+sy, z}, {x, y+sy, z},
    {x, y, z+sz}, {x+sx, y, z+sz}, {x+sx, y+sy, z+sz}, {x, y+sy, z+sz}
  };
  std::vector<unsigned char> out(84, 0);
  unsigned count = 0;
  for (auto& f : FACES) {
    if (inward) face(out, v[f[0]], v[f[2]], v[f[1]]);
    else face(out, v[f[0]], v[f[1]], v[f[2]]);
    count++;
  }
  std::memcpy(out.data() + 80, &count, 4);
  return out;
}

static bool run(const std::vector<unsigned char>& a, const std::vector<unsigned char>& b, float* s) {
  fc_reset();
  if (fc_load_a(a.data(), (int)a.size()) <= 0) return false;
  if (fc_load_b(b.data(), (int)b.size()) <= 0) return false;
  if (fc_measure(6000) != 0) return false;
  fc_summary(s);
  return true;
}

int main() {
  float s[20];
  std::vector<unsigned char> seat = boxStl(0, 0, 0, 12, 12, 8, false);

  // A part 0.1 mm above the seat: the answer is 0.1 mm.
  std::vector<unsigned char> part = boxStl(2, 2, 8.1f, 8, 8, 4, false);
  check(run(part, seat, s), "0.1 mm gap loads and measures");
  check(s[4] > 0.099f && s[4] < 0.101f, "0.1 mm gap is 0.1 mm");
  check(s[13] == 0, "0.1 mm gap has no face inside the seat");
  check(s[4] < s[5], "smallest gap is below the median gap");

  // Touching: the answer is zero.
  check(run(boxStl(2, 2, 8.0f, 8, 8, 4, false), seat, s), "touching parts load and measure");
  check(s[4] < 0.002f, "touching parts give a zero gap");
  check(s[13] == 0, "touching parts report no face inside the seat");

  // Overlap 0.5 mm: surfaces cross, and some faces of the part are inside.
  check(run(boxStl(2, 2, 7.5f, 8, 8, 4, false), seat, s), "overlapping parts load and measure");
  check(s[13] > 0, "overlapping parts report faces inside the seat");
  check(s[4] >= 0 && s[4] < 1.0f, "overlapping parts report a gap under 1 mm");

  // Far above the seat: 50 - 8 = 42 mm.
  check(run(boxStl(2, 2, 50, 8, 8, 4, false), seat, s), "far part loads and measures");
  check(s[4] > 41.9f && s[4] < 42.1f, "far part reads 42 mm");

  // Side by side with a 2 mm gap.
  check(run(boxStl(14, 2, 0, 8, 8, 4, false), seat, s), "side by side loads and measures");
  check(s[4] > 1.99f && s[4] < 2.01f, "side by side reads 2 mm");

  // A small part inside a big seat: every face is inside, so every gap is 0.
  check(run(boxStl(6, 6, 6, 2, 2, 2, false), boxStl(0, 0, 0, 14, 14, 14, false), s), "part inside seat loads");
  check(s[4] < 0.002f, "part inside seat reads zero");
  check(s[13] == s[2], "part inside seat reports all faces inside");

  // A part inside an inward shell: all faces inside.
  check(run(boxStl(1, 1, 1, 2, 2, 2, false), boxStl(0, 0, 0, 4, 4, 4, true), s), "shell around part loads");
  check(s[4] < 0.002f, "shell around part reads zero");
  check(s[13] == s[2], "shell marks the part as inside");

  // Rejections.
  fc_reset();
  unsigned char junk[8] = {0};
  check(fc_load_a(junk, 8) < 0, "short file is rejected");

  std::printf("%s\n", failures ? "FAILED" : "ALL PASS");
  return failures ? 1 : 0;
}
