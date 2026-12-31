// Host regression using the imported ACG route and 3DS touch coordinates.
#define main worldTestMain
#include "test_world.c"
#undef main
enum { KEY_ZL = 256 };
static int bot;
static int cardOutline;
static void pixel(int fb, int x, int y, int color) {
  if (x == 108 && y == 201 && color == 0xffe0) cardOutline = 1;
}
#include "../src/room_input.h"
#include "../src/casino_layers.h"

static void tapEvent(int x, int y, int action) {
  assert(mode == EXPLORE && roomTouch(x, y) == KEY_A);
  assert(touchedShape && touchedShape->fn == action && options[cur] == action);
  startFlash(x, y, 100);
  cardOutline = 0;
  drawFlash();
  assert(cardOutline == (action == HUD_SLOT_CARD));
  assert(!tickFlash(299) && tickFlash(300) == KEY_A && !tickFlash(301));
  worldAction(roomActions[options[cur]].start);
  advance();
}

int main(void) {
  worldReady = stairsReady = doorsReady = hallReady = 1;
  start(EP_B11, 1);
  roomRoute(viaFive, LEN(viaFive));
  int i = 0;
  while (i < LEN(casinoRoute) && casinoRoute[i] != HUD_SLOT_TRAY) i++;
  assert(i+1 < LEN(casinoRoute) && casinoRoute[i+1] == HUD_SLOT_CARD);
  roomRoute(casinoRoute, i);
  assert(!worldItem(casinoCardIds[0]));
  tapEvent(160, 190, HUD_SLOT_TRAY);
  assert(!worldItem(casinoCardIds[0]));
  assert(roomTouch(160, 226) == KEY_A && cur == back);
  assert(roomTouch(174, 204) == KEY_A && options[cur] == HUD_SLOT_CARD);
  assert(roomTouch(112, 204) == KEY_A && options[cur] == HUD_SLOT_CARD);
  tapEvent(120, 205, HUD_SLOT_CARD);
  assert(worldItem(casinoCardIds[0]) == 1);
  assert(roomTouch(160, 190) == KEY_A && options[cur] == HUD_SLOT_TRAY);
  for (i += 2; i < LEN(casinoRoute); ++i) {
    int final = mode == MACHINE && device == MINI_B12_EXITLOCKINGDEVICE2 &&
                casinoRoute[i] == 10;
    assert(apply(casinoRoute[i]));
    advance();
    if (final) {
      int pic = actualView(world.view), lid = -1, a = -1, b = -1;
      for (int j = layerStart(pic); j >= 0; j = nextLayer[j]) {
        if (roomLayers[j].obj == HUD_LID) lid = j;
        if (roomLayers[j].obj == HUD_OPEN234) a = j;
        if (roomLayers[j].obj == HUD_OPEN567) b = j;
      }
      assert(lid >= 0 && a >= 0 && b >= 0 && world.layers[lid]);
      assert(!panelVisible(pic, lid) && panelVisible(pic, b));
      world.layers[b] = 0;
      assert(panelVisible(pic, lid));
      world.layers[a] = 1;
      assert(!panelVisible(pic, lid) && panelVisible(pic, a));
      world.layers[a] = 0;
      world.layers[b] = 1;
    }
  }
  assert(world.id == EP_M20A);
  puts("Casino: open tray, pick up once, exit via original script OK");
}
