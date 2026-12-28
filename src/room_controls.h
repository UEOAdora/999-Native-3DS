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
    roomSprite(H_ITEM, 5, 5, HUD_ITEM);
  else
    roomSprite(H_ITEM, 5, 5, HUD_ITEM_OFF);
  if (files)
    roomSprite(H_FILE, 250, 5, HUD_FILE);
  else
    roomSprite(H_FILE, 250, 5, HUD_FILE_OFF);
  roomSprite(H_MAP, 264, 218, HUD_MAP);
  if (left)
    roomSprite(H_PREV, 5, 93, HUD_LEFT);
  if (right)
    roomSprite(H_NEXT, 300, 93, HUD_RIGHT);
  if (down)
    roomSprite(H_BACK, 133, 220, HUD_BACK);
  if (slot >= 0)
    roomSprite(H_HELD, 5, 205, HUD_ITEMS + slot * 72 * 72, 72, 72);
}
