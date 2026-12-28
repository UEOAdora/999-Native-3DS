// Host-only regression checks. No access to the player's save directories.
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
#include "../src/room_items.h"

enum { GPU_ETC1 = 12, GPU_TEXTURE_ETC1_PARAM = 1 << 5 };
typedef struct {
  void *data;
  unsigned fmt, size, width, height, param;
} C3D_Tex;
#include "../src/scene_texture.h"

static void sampler(void) {
  C3D_Tex image = {&image, 3, 2097152, 1024, 1024, 0xb};
  C3D_Tex view = sceneTexture(&image, &view);
  assert(view.fmt == GPU_ETC1 && view.size == 524288);
  assert(view.data == &view && view.param == 0x2b);
  assert(image.data == &image && image.param == 0xb && image.fmt == 3);
  assert(image.size == 2097152);
  assert(LEN(modelsHD) == LEN(models) + LEN(roomModels));
  for (int i = 0; i < LEN(modelsHD); i++)
    assert(modelsHD[i] && modelsHD[i] <= EXHIBITS_SIZE - 256*256*2);
}
static void itemsTest(void) {
  mode = LOOK;
  assert(!cycleRoomItem());
  nopt = 5;
  cur = 3;
  held[items[2]] = held[items[7]] = 1;
  assert(cycleRoomItem() && hand == items[2]);
  assert(cycleRoomItem() && hand == items[7]);
  assert(cycleRoomItem() && hand == items[2]);
  assert(nopt == 5 && cur == 3);
  held[items[2]] = held[items[7]] = hand = 0;
  mode = EXPLORE;
  for (int k = 0; k < LEN(roomItems); k++) {
    world.room = roomItems[k].id;
    memset(world.bag, 2, sizeof world.bag);
    world.hand = 0;
    assert(!cycleRoomItem());
    world.bag[k] = 1;
    assert(cycleRoomItem() && world.hand == roomItems[k].key);
    assert(!cycleRoomItem());
    memset(world.bag, 0, sizeof world.bag);
    for (int j = 0; j < LEN(roomItems); j++)
      if (roomItems[j].id != world.room || j == k)
        world.bag[j] = 1;
    assert(!cycleRoomItem());
    for (int j = 0; j < LEN(roomItems); j++)
      if (j != k && roomItems[j].id == world.room) {
        world.bag[j] = 1;
        assert(cycleRoomItem() && world.hand == roomItems[j].key);
        assert(cycleRoomItem() && world.hand == roomItems[k].key);
        break;
      }
  }
  memset(&world, 0, sizeof world);
  assert(nopt == 5 && cur == 3);
  nopt = cur = 0;
}

static void transition(void) {
  stairsReady = 1;
  startStairs();
  int checked = 0;
  for (int step = 0; step < 500 && checked < 5; step++) {
    delay = waitTrack = 0;
    run();
    if (mode == TALK) {
      if (line >= STAIRS_LINE + 11 && line < STAIRS_LINE + 16) {
        assert(secondary == picture && picture >= SCENE_BANK);
        captureState(&latest);
        transfer(&latest, 1);
        assert(!shade[0] && !shade[1]);
        checked++;
      }
      mode = PLAY;
    }
  }
  assert(checked == 5);
  mode = TALK;
  tint(3, -255, 0);
  captureState(&latest);
  restoreLoaded(MANUAL_PAIR);
  assert(!shade[0] && !shade[1]);
  line = STAIRS_LINE + 10;
  tint(3, -255, 0);
  captureState(&latest);
  restoreLoaded(MANUAL_PAIR);
  assert(shade[0] == -255 && shade[1] == -255);
}
int main(void) {
  sampler();
  itemsTest();
  transition();
  puts("ETC1 view, item cycle, A01e arrival and black cut verified");
}
