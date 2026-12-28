// The HUD lives outside art[] so adding icons cannot shift saved scene offsets.
#include "room_hud.h"
__asm__(".section .rodata.assets,\"a\"\n.balign 4\n.global hudPixels\n"
        "hudPixels:\n.incbin \"local/room-hud.bin\"\n.text");
extern const u16 hudPixels[];
_Static_assert(HUD_COUNT == LEN(items) + LEN(roomItems), "HUD item order");

static void roomSprite(int x, int y, int pos, int w, int h) {
  const u16 *src = hudPixels + pos;
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      u16 c = *src++;
      if ((c & 15) && x + i < 320 && y + j < 240)
        bot[morton(x + i, y + j, 512)] = c;
    }
}

static void drawRoomControls(void) {
  int slot = -1, any = 0, files = 0, left = 0, right = 0, down = 0;
  if (mode == LOOK) {
    for (int i = 0; i < LEN(items); i++)
      if (held[items[i]]) {
        any = 1;
        if (items[i] == hand)
          slot = i;
      }
    files = var[BOOK_FLAG];
    down = back >= 0;
    left = right = !down;
  } else {
    for (int i = 0; i < LEN(roomItems); i++)
      if (roomItems[i].id == world.room && world.bag[i] == 1) {
        any = 1;
        if (roomItems[i].key == world.hand)
          slot = LEN(items) + i;
      }
    files = fileCount() > 0;
    for (int j = 0; j < nopt; j++) {
      int nav = roomActions[options[j]].nav;
      left |= nav == 1;
      right |= nav == 2;
      down |= nav == 3;
    }
  }
  if (any)
    roomSprite(5, 5, HUD_ITEM);
  else
    roomSprite(5, 5, HUD_ITEM_OFF);
  if (files)
    roomSprite(250, 5, HUD_FILE);
  else
    roomSprite(250, 5, HUD_FILE_OFF);
  roomSprite(264, 218, HUD_MAP);
  if (left)
    roomSprite(5, 93, HUD_LEFT);
  if (right)
    roomSprite(300, 93, HUD_RIGHT);
  if (down)
    roomSprite(133, 220, HUD_BACK);
  if (slot >= 0)
    roomSprite(5, 205, HUD_ITEMS + slot * 900, 30, 30);
}
