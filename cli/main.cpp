// fitcheck - command line front end for the Fit Check core.
//
// Usage: fitcheck part.stl seat.stl [--limit 0.05] [--max-samples 6000] [--json]

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

extern "C" {
int fc_load_a(const unsigned char* data, int len);
int fc_load_b(const unsigned char* data, int len);
void fc_reset();
int fc_measure(int maxSamples);
void fc_summary(float* out);
const float* fc_values();
const float* fc_areas();
int fc_triangles_a();
int fc_triangles_b();
int fc_sampled();
int fc_hits();
int fc_inside();
}

static bool readFile(const char* path, std::vector<unsigned char>& out) {
  FILE* f = std::fopen(path, "rb");
  if (!f) return false;
  std::fseek(f, 0, SEEK_END);
  long size = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  if (size <= 0) { std::fclose(f); return false; }
  out.resize((size_t)size);
  size_t got = std::fread(out.data(), 1, out.size(), f);
  std::fclose(f);
  return got == out.size();
}

static void usage() {
  std::fprintf(stderr, "usage: fitcheck part.stl seat.stl [--limit 0.05] [--max-samples 6000] [--json]\n");
}

int main(int argc, char** argv) {
  const char* files[2] = {0, 0};
  int fileCount = 0;
  float limit = 0.05f;
  int maxSamples = 6000;
  bool json = false;

  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--json")) json = true;
    else if (!std::strcmp(argv[i], "--limit") && i + 1 < argc) limit = (float)std::atof(argv[++i]);
    else if (!std::strcmp(argv[i], "--max-samples") && i + 1 < argc) maxSamples = std::atoi(argv[++i]);
    else if (argv[i][0] != '-' && fileCount < 2) files[fileCount++] = argv[i];
  }

  if (fileCount < 2) { usage(); return 2; }

  std::vector<unsigned char> a, b;
  if (!readFile(files[0], a)) {
    std::fprintf(stderr, "fitcheck: cannot read %s\n", files[0]);
    return 2;
  }
  if (!readFile(files[1], b)) {
    std::fprintf(stderr, "fitcheck: cannot read %s\n", files[1]);
    return 2;
  }

  fc_reset();
  int trisA = fc_load_a(a.data(), (int)a.size());
  if (trisA <= 0) {
    std::fprintf(stderr, "fitcheck: %s is not a usable STL (error %d)\n", files[0], trisA);
    return 1;
  }
  int trisB = fc_load_b(b.data(), (int)b.size());
  if (trisB <= 0) {
    std::fprintf(stderr, "fitcheck: %s is not a usable STL (error %d)\n", files[1], trisB);
    return 1;
  }
  if (fc_measure(maxSamples) != 0) {
    std::fprintf(stderr, "fitcheck: measurement failed\n");
    return 1;
  }

  float s[20];
  fc_summary(s);
  const float* values = fc_values();
  const float* areas = fc_areas();

  double near = 0, total = 0;
  int nearFaces = 0, measured = 0;
  for (int t = 0; t < trisA; t++) {
    float v = values[t];
    if (v < 0) continue;
    measured++;
    total += areas[t];
    if (v < limit) { near += areas[t]; nearFaces++; }
  }
  double share = total > 0 ? 100.0 * near / total : 0.0;
  int sampled = fc_sampled();
  int inside = fc_inside();

  if (json) {
    std::printf("{\n");
    std::printf("  \"part\": \"%s\",\n", files[0]);
    std::printf("  \"seat\": \"%s\",\n", files[1]);
    std::printf("  \"trianglesPart\": %d,\n", trisA);
    std::printf("  \"trianglesSeat\": %d,\n", trisB);
    std::printf("  \"sampled\": %d,\n", sampled);
    std::printf("  \"measured\": %d,\n", measured);
    std::printf("  \"sizePartMm\": [%.4f, %.4f, %.4f],\n", s[7], s[8], s[9]);
    std::printf("  \"sizeSeatMm\": [%.4f, %.4f, %.4f],\n", s[10], s[11], s[12]);
    std::printf("  \"smallestGapMm\": %.4f,\n", s[4]);
    std::printf("  \"medianGapMm\": %.4f,\n", s[5]);
    std::printf("  \"meanGapMm\": %.4f,\n", s[6]);
    std::printf("  \"limitMm\": %.3f,\n", limit);
    std::printf("  \"facesWithinLimit\": %d,\n", nearFaces);
    std::printf("  \"areaWithinLimitPercent\": %.2f,\n", share);
    std::printf("  \"facesInsideSeat\": %d,\n", inside);
    std::printf("  \"closestOnPart\": [%.4f, %.4f, %.4f],\n", s[14], s[15], s[16]);
    std::printf("  \"closestOnSeat\": [%.4f, %.4f, %.4f]\n", s[17], s[18], s[19]);
    std::printf("}\n");
    return 0;
  }

  std::printf("part        %s (%d triangles, %d of %d measured)\n", files[0], trisA, measured, sampled);
  std::printf("seat        %s (%d triangles)\n", files[1], trisB);
  std::printf("size part   %.3f x %.3f x %.3f mm\n", s[7], s[8], s[9]);
  std::printf("size seat   %.3f x %.3f x %.3f mm\n", s[10], s[11], s[12]);
  std::printf("smallest    %.3f mm\n", s[4]);
  std::printf("median      %.3f mm\n", s[5]);
  std::printf("mean        %.3f mm\n", s[6]);
  std::printf("within %.3f  %d faces, %.2f %% of the area\n", limit, nearFaces, share);
  std::printf("inside seat %d faces (overlap)\n", inside);
  std::printf("closest     part (%.3f, %.3f, %.3f) seat (%.3f, %.3f, %.3f)\n",
              s[14], s[15], s[16], s[17], s[18], s[19]);
  return 0;
}
