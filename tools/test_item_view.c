// Host regression for the actual item renderer. Read an isolated exhibits bank.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include "../src/vm.h"
static void cue(int id, int vol, int duration) {}
static void movie(int id) {}
static void adjustMusic(int v, int t) {}
static void adjust(int id, int v, int t) {}

typedef unsigned short u16;
typedef unsigned int u32;
static FILE *bank;
static int bankRead(int i, u32 pos, void *dst, u32 n) {
  assert(i == 7 && pos <= EXHIBITS_SIZE && n <= EXHIBITS_SIZE - pos);
  assert(!fseek(bank, pos, SEEK_SET));
  return fread(dst, 1, n, bank) == n;
}
static u16 bot[240 * 320];
static int inspectionWidth(void);
static void pixel(u16 *fb, int x, int y, unsigned c) {
  int border = (320 - inspectionWidth()) / 2;
  assert(fb == bot && x >= border && x < 320 - border && y >= 32 && y < 200);
  fb[y * 320 + x] = c;
}
static const void *artAt(int i) { return NULL; }
#include "../src/model.h"

int main(int argc, char **argv) {
  assert(argc == 2 && (bank = fopen(argv[1], "rb")));
  int books = 0, views = 0;
  for (int i = 0; i < LEN(roomModels); i++) {
    RoomModel m = roomModels[i];
    ItemAxis basis[3];
    itemBasis(&m, basis);
    for (int a = 0; a < 3; a++) {
      ItemAxis u = basis[a], v = basis[(a + 1) % 3];
      assert(fabsf(u.x*u.x + u.y*u.y + u.z*u.z - 1) < .0001f);
      assert(fabsf(u.x*v.x + u.y*v.y + u.z*v.z) < .0001f);
    }
    if (m.qx == -935 && m.qy == 502 && m.qz == -411 && m.qw == 3934) {
      // The three pop-up models share the same tilted initial view.
      assert(basis[0].x > .94f && basis[1].x > .24f && basis[1].z < -.40f);
      assert(basis[2].y > .45f && basis[2].z < -.86f);
      books++;
    }
    for (int step = 0; step < 6; step++) {
      yaw = (int[]){0, 30, -30, 0, 0, 180}[step];
      pitch = (int[]){0, 0, 0, 30, -30, 0}[step];
      for (previewZoom = 0; previewZoom <= 1; previewZoom++) {
        memset(bot, 0, sizeof bot);
        campaignModel(i);
        int n = 0;
        for (int j = 0; j < LEN(bot); j++)
          n += bot[j] != 0;
        if (!step && m.qx == -935 && previewZoom) {
          // Open books need the wider window at their initial angle. No
          // coloured letter or page corner should meet an edge on entry.
          int wide = 0;
          for (int y = 32; y < 200; y++) {
            for (int x = 0; x < 320; x++)
              if (bot[y * 320 + x]) {
                assert(y > 32 && y < 199 && x > 24 && x < 295);
                wide |= x < 76 || x >= 244;
              }
          }
          assert(wide);
        }
        if (!step)
          assert(n > 16);
        views++;
      }
    }
  }
  assert(books == 3);
  fclose(bank);
  printf("%d item poses, %d pop-up books, %d views within bounds\n",
         (int)LEN(roomModels), books, views);
}
