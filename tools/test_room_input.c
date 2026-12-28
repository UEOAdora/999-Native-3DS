// Compile with -Ilocal after import. Exercises both inspection engines.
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
#include "test_save.h"
typedef uint32_t u32;
enum { KEY_ZL = 256 };
static int bot[240][320];
static void pixel(int fb[][320], int x, int y, int c) {
  if ((unsigned)x < 320 && (unsigned)y < 240)
    fb[y][x] = c;
}
#include "../src/room_input.h"

static int arrows, highlights;
static void checkDirections(void) {
  int original = cur;
  for (int dir = 1; dir <= 2; dir++) {
    int slot = roomArrow(dir);
    u32 key = roomDirection(dir == 1 ? KEY_LEFT : KEY_RIGHT);
    if (slot < 0) {
      assert(!key && cur == original);
    } else {
      assert(key == KEY_A && cur == slot);
      assert(roomTouch(dir == 1 ? 10 : 310, 115) == KEY_A);
      assert(cur == slot && !touchedShape);
      arrows++;
    }
    cur = original;
  }
  assert(roomDirection(KEY_DOWN) == (back >= 0 ? KEY_B : KEY_ZL));
  if (back >= 0) {
    assert(roomTouch(160, 225) == KEY_A && cur == back && !touchedShape);
    cur = original;
    arrows++;
  }
}

static void feedbackTest(int x, int y) {
  assert(roomTouch(x,y) == KEY_A && touchedShape);
  memset(bot, 0, sizeof bot);
  u32 start = UINT32_MAX - 150;
  startFlash(x, y, start);
  drawFlash();
  assert(bot[y][x] == 0xffff);
  assert(!tickFlash(start + 90) && !flash.cross);
  memset(bot, 0, sizeof bot);
  drawFlash();
  int gold = 0;
  for (int j = 0; j < 240; j++)
    for (int i = 0; i < 320; i++)
      gold += bot[j][i] == 0xffe0;
  assert(gold);
  assert(!tickFlash(start + 199));
  assert(tickFlash(start + 200) == KEY_A && !flash.shape);
  assert(!tickFlash(start + 201));
  highlights++;
}

int main(void) {
  startroom();
  for (int j = 0; j < 2000 && mode != LOOK; j++) {
    if (mode == GUIDE) mapOpen = 0, mode = PLAY;
    if (mode == TALK) mode = PLAY;
    delay = waitTrack = 0;
    panStart = -1;
    run();
  }
  assert(mode == LOOK && back < 0);
  checkDirections();
  assert(actions[options[roomArrow(1)]].fn == 22);
  assert(actions[options[roomArrow(2)]].fn == 23);
  feedbackTest(48, 88);
  startfn(actions[options[cur]].fn);
  for (int j = 0; j < 2000 && mode == PLAY; j++) {
    delay = waitTrack = 0;
    panStart = -1;
    run();
  }
  assert(mode == LOOK && back >= 0);
  checkDirections();
  feedbackTest(158, 103);
  int rooms = 0, extras = 0;
  int reached[LEN(roomActions)] = {0};
  for (int i = 0; i < LEN(roomViews); i++) {
    world.room = roomViews[i].id;
    world.home = world.view = i;
    memset(world.layers, 1, sizeof world.layers);
    explore();
    if (mode != EXPLORE) continue;
    rooms++;
    checkDirections();
    assert(extraCount <= 4);
    for (int row = 0; row < extraCount; row++) {
      int slot = extraSlots[row], action = options[slot];
      assert(!roomTouch(160, 15) && extraOpen);
      assert(roomTouch(160, extraTop() + 34 * row + 15) == KEY_A);
      assert(!extraOpen && cur == slot && !firstHit[action]);
      if (!reached[action]++)
        extras++;
    }
    const Hit *h;
    for (int y = 32; y < 210; y += 8)
      for (int x = 32; x < 290; x += 8)
        if (roomPick(x, y, &h) >= 0) {
          feedbackTest(x,y);
          goto next;
        }
    next:;
  }
  assert(rooms > 100 && arrows > 100 && highlights > 100);
  printf("%d extra actions reachable by touch\n", extras);
  assert(extras == 19);
  printf("%d views, %d arrows, %d highlight and single dispatch checks OK\n",
         rooms, arrows, highlights);
}
