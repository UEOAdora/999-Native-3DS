// Compare the runtime in-place swaps with a fresh alpha composite for every
// expression. Pass the directory containing the imported SD resource banks.
#include <assert.h>
#include <stdio.h>
#include "../src/vm.h"
static void cue(int id, int vol, int duration) {}
static void movie(int id) {}
static void adjustMusic(int v, int t) {}
static void adjust(int id, int v, int t) {}
typedef uint16_t u16;
#include "../src/morton.h"
#include "../src/face_parts.h"

static u16 atlas[1024 * 1024], original[1024 * 1024], expected[1024 * 1024];

static void overlay(Part body, Part cell, int width) {
  if (!cell.w)
    return;
  int x = cell.x - body.x, y = cell.y - body.y;
  assert(x >= 0 && y >= 0 && x + cell.w <= body.w && y + cell.h <= body.h);
  for (int j = 0; j < cell.h; j++)
    for (int i = 0; i < cell.w; i++) {
      u16 v = original[morton(cell.u + i, cell.v + j, width)];
      if (v & 1)
        expected[morton(body.u + x + i, body.v + y + j, width)] = v;
    }
}
int main(int argc, char **argv) {
  assert(argc == 2);
  int akimbo = 0;
  const char *names[] = {"stairs", "m10a", "a11b", "b11b", "world"};
  for (int i = 0; i < LEN(poses); i++) {
    Pose p = poses[i];
    const Part *b = parts + p.first;
    if (p.who == 312 && p.expression % 50 == 1) {
      ++akimbo;
      assert(b->w == 386 && b->h == 472);
      for (int k = 1; k <= 3; ++k) {
        assert(b[k].x - b->x == 181 && b[k].y - b->y == 135);
        assert(b[k+3].x - b->x == 159 && b[k+3].y - b->y == 99);
      }
    }
    int bank = p.pos >= 0x40000000 ? 4 : p.pos / HALL_BANK;
    char path[1024];
    snprintf(path, sizeof path, "%s/native999-%s.bin", argv[1], names[bank]);
    FILE *file = fopen(path, "rb");
    assert(file && p.bytes <= sizeof atlas);
    assert(!fseek(file, p.pos - bank * HALL_BANK, SEEK_SET));
    assert(fread(original, 1, p.bytes, file) == p.bytes);
    fclose(file);
    memcpy(atlas, original, p.bytes);
    FaceState state = {0};
    for (int mouth = 1; mouth <= 3; mouth++)
      for (int eye = 4; eye <= 6; eye++) {
        memcpy(expected, original, p.bytes);
        overlay(b[0], b[mouth], p.width);
        overlay(b[0], b[eye], p.width);
        composeFace(atlas, p.width, b, &state, mouth, eye);
        FaceRange unchanged = composeFace(atlas, p.width, b, &state, mouth, eye);
        assert(unchanged.end <= unchanged.start);
        for (int y = 0; y < b->h; y++)
          for (int x = 0; x < b->w; x++) {
            unsigned at = morton(b->u + x, b->v + y, p.width);
            assert(at < p.bytes / 2);
            if (atlas[at] != expected[at]) {
              fprintf(stderr, "pose %d mouth %d eye %d (%d,%d) %04x vs %04x\n",
                      i, mouth, eye, x, y, atlas[at], expected[at]);
              return 1;
            }
          }
      }
    composeFace(atlas, p.width, b, &state, 0, 0);
    assert(!memcmp(atlas, original, p.bytes));
  }
  assert(akimbo);
  printf("%d poses, %d eye/mouth combinations, all atlas restores OK\n",
         LEN(poses), LEN(poses) * 9);
}
