#include "flow.h"
static int labelWidth(int pos) {
  const u8 *bits = art + pos;
  int w = 0;
  for (int y = 0; y < 20; y++)
    for (int x = 255; x >= w; x--)
      if (bits[y * 32 + (x >> 3)] & (1 << (x & 7))) {
        w = x + 1;
        break;
      }
  return w;
}
static void worldText(u16 *fb, int pos, int x, int y, int color) {
  const u8 *bits = art + pos;
  int limit = fb == top ? 400 : 320;
  for (int j = 0; j < 20; j++)
    for (int i = 0; i < 256 && x + i < limit; i++)
      if (bits[j * 32 + (i >> 3)] & (1 << (i & 7)))
        pixel(fb, x + i, y + j, color);
}
static void centerText(u16 *fb, int pos, int x, int y, int c) {
  worldText(fb, pos, x - labelWidth(pos) / 2, y, c);
}
static void outline(u16 *fb, int x, int y, int w, int h, int c) {
  box(fb, x, y, w, 1, c);
  box(fb, x, y + h - 1, w, 1, c);
  box(fb, x, y, 1, h, c);
  box(fb, x + w - 1, y, 1, h, c);
}
static int nodeColor(int j) {
  if (!known[j])
    return 0x4aab;
  return nodes[j].kind == 2   ? AQUA
         : nodes[j].kind == 3 ? GOLD
         : nodes[j].kind == 4 ? 0xf269
                              : WHITE;
}
static void menuLabel(int offset, int cx, int cy, int color);
static int chartStart(void) {
  int start = nodes[chartCursor].y - 2;
  if (start < 1)
    start = 1;
  return low(start, 29);
}
static u32 chartTouch(int x, int y) {
  if (y >= 198) {
    if (confirming && y < 216)
      return 0;
    return x < 160 ? KEY_A : KEY_B;
  }
  if (confirming)
    return 0;
  if (y < 22)
    return x < 75 ? KEY_UP : x >= 245 ? KEY_DOWN : KEY_X;
  int start = chartStart();
  for (int j = 0; j < LEN(nodes); j++) {
    int cx = nodes[j].x * 5 / 4, cy = 40 + 35 * (nodes[j].y - start);
    if (cy >= 25 && cy <= 190 && abs(x - cx) <= 30 && abs(y - cy) <= 12) {
      chartCursor = j;
      return KEY_TOUCH;
    }
  }
  return 0;
}
static void drawChart(void) {
  int start = chartStart();
  for (int small = 0; small < 2; small++) {
    u16 *fb = small ? top : bot;
    // Deep blue gradient with a viewport strip on the overview. Keep paths
    // high contrast without filling the space around unreached nodes.
    int width = small ? 400 : 320;
    for (int y = 0; y < 240; y++) {
      int light = (240 - y) / 16;
      box(fb, 0, y, width, 1, ((2 + light / 2) << 5) | (5 + light / 2));
    }
    if (small) {
      int y0 = start * 7 - 4;
      box(top, 0, y0, 192, 36, 0x094d);
      box(top, 0, y0, 192, 1, 0x220f);
      box(top, 0, y0 + 35, 192, 1, 0x220f);
      box(top, 0, y0, 2, 36, AQUA);
    }
    int scale = small ? 7 : 35;
    for (int j = 0; j < LEN(paths); j++) {
      int a = paths[j].scene, b = paths[j].fn;
      int x = small ? nodes[a].x * 3 / 4 : nodes[a].x * 5 / 4;
      int x2 = small ? nodes[b].x * 3 / 4 : nodes[b].x * 5 / 4;
      int y = small ? nodes[a].y * 7 : 40 + scale * (nodes[a].y - start);
      int y2 = y + scale * (nodes[b].y - nodes[a].y);
      int mid = y + scale / 2;
      int c = known[a] && known[b] ? 0x349c : 0x216a;
      if (y2 < 0 || y > 240)
        continue;
      box(fb, x, y, 1, mid - y, c);
      box(fb, x2, mid, 1, y2 - mid, c);
      box(fb, x < x2 ? x : x2, mid, 1 + abs(x - x2), 1, c);
    }
    for (int j = 0; j < LEN(nodes); j++) {
      int c = nodeColor(j), active = j == chartCursor;
      if (small) {
        int x = nodes[j].x * 3 / 4, y = nodes[j].y * 7;
        box(top, x - 3, y - 2, 7, 4, c);
        if (j == chartAnchor && known[j])
          box(top, x - 2, y - 1, 5, 2, AQUA);
        if (active)
          outline(top, x - 6, y - 4, 13, 8, GOLD);
      } else {
        int x = nodes[j].x * 5 / 4, y = 40 + scale * (nodes[j].y - start);
        if (y < 25 || y > 190)
          continue;
        box(bot, x - 30, y - 12, 60, 25, active ? 0x220f : INK);
        outline(bot, x - 30, y - 12, 60, 25, active ? GOLD : c);
        if (active)
          outline(bot, x - 31, y - 13, 62, 27, GOLD);
        if (j == chartAnchor && known[j]) {
          box(bot, x - 27, y + 10, 54, 1, AQUA);
          box(bot, x - 27, y - 10, 54, 1, AQUA);
        }
        if (known[j])
          centerText(bot, nodes[j].shortName, x, y - 10, active ? GOLD : c);
        else {
          box(bot, x - 3, y - 2, 7, 7, 0x638d);
          outline(bot, x - 2, y - 6, 5, 6, 0x638d);
        }
      }
    }
  }
  box(top, 192, 0, 1, 240, 0x2bb5);
  int mask = flowCrew[chartCursor], seenNode = known[chartCursor];
  centerText(top,
             !seenNode ? W_UI_0
             : mask    ? W_EXT_20
                       : W_EXT_21,
             296, 3, AQUA);
  for (int j = 0; j < 9; j++) {
    int x = 225 + (j % 3) * 50, y = 30 + (j / 3) * 50,
        active = seenNode && (!mask || (mask & (1 << j)));
    outline(top, x - 2, y - 2, 46, 46, active ? (mask ? GOLD : SEA) : 0x21ab);
    if (!active) {
      box(top, x + 17, y + 20, 8, 2, 0x4aab);
      continue;
    }
    const u16 *data = (const u16 *)(art + flowHeads[j]);
    for (int r = 0; r < 42; r++)
      for (int c = 0; c < 42; c++)
        pixel(top, x + c, y + r, data[42 * r + c]);
  }
  centerText(top, seenNode ? nodes[chartCursor].title : W_UI_1, 296, 181,
             WHITE);
  if (seenNode)
    centerText(top, W_UI_2, 296, 207, AQUA);
  box(bot, 0, 0, 320, 22, INK);
  menuLabel(chartCursor == chartAnchor ? UI_FLOW : UI_LOCATE, 160, 11, AQUA);
  box(bot, 0, 21, 320, 1, 0x2bb5);
  box(bot, 0, 198, 320, 42, INK);
  if (confirming)
    menuLabel(storyPoint() ? UI_JUMPSAFE : UI_GO, 160, 207, GOLD);
  else {
    menuLabel(UI_UP, 38, 11, WHITE);
    menuLabel(UI_DOWN, 282, 11, WHITE);
  }
  int y = confirming ? 216 : 201;
  box(bot, 3, y, 155, 238 - y, PANEL);
  box(bot, 162, y, 155, 238 - y, PANEL);
  outline(bot, 3, y, 155, 238 - y, seenNode ? GOLD : SEA);
  outline(bot, 162, y, 155, 238 - y, SEA);
  menuLabel(confirming ? UI_CONFIRM
            : seenNode ? UI_JUMP
                       : UI_LOCKED,
            80, (238 + y) / 2, seenNode ? GOLD : 0x8493);
  menuLabel(confirming ? UI_CANCEL : UI_CLOSE, 240, (238 + y) / 2, WHITE);
}
static int hitWorld(int x, int y) {
  int result = -1, best = 0x7fffffff;
  int low = 0, high = LEN(roomHits), index = actualView(world.view);
  while (low < high) {
    int m = (low + high) / 2;
    if (roomHits[m].view < index)
      low = m + 1;
    else
      high = m;
  }
  for (int j = low; j < LEN(roomHits) && roomHits[j].view == index; j++) {
    Hit h = roomHits[j];
    if (h.view != actualView(world.view) ||
        (h.layer >= 0 && !world.layers[h.layer]))
      continue;
    int in = 0, area = 0;
    Point prev = roomPoints[h.start + h.count - 1];
    for (int i = 0; i < h.count; i++) {
      Point p = roomPoints[h.start + i];
      if ((p.y > y) != (prev.y > y) &&
          x < p.x + (prev.x - p.x) * (y - p.y) / (prev.y - p.y))
        in ^= 1;
      area += prev.x * p.y - prev.y * p.x;
      prev = p;
    }
    area = abs(area) + (h.layer < 0 ? 200000 : 0);
    if (in && area < best)
      for (int i = 0; i < nopt; i++)
        if (options[i] == h.fn) {
          best = area;
          result = i;
        }
  }
  return result;
}
#include "presentation.h"
#include "records.h"
#include "device_ui.h"
static int touchDigit = -1;
static u32 worldTouch(int x, int y) {
  if (mode == RECORDS)
    return fileTouch(x, y);
  if (mode == EXPLORE) {
    if (y < 24)
      return x < 80 ? KEY_L : x >= 240 ? KEY_R : KEY_X;
    if (y >= 219)
      return x < 82 ? KEY_START : x > 230 ? KEY_SELECT : KEY_B;
    int nav = (y >= 198 && x > 125 && x < 195) ? 3
              : (y > 88 && y < 153)            ? (x <= 22    ? 1
                                                  : x >= 298 ? 2
                                                             : 0)
                                               : 0;
    if (nav)
      for (int i = 0; i < nopt; i++)
        if (roomActions[options[i]].nav == nav) {
          cur = i;
          return KEY_A;
        }
    int j = hitWorld(x, y);
    if (j < 0)
      return 0;
    cur = j;
    return KEY_A;
  }
  if (mode == INVENTORY) {
    if (previewItem) {
      if (y >= 204)
        return x < 107 ? KEY_X : x < 214 ? KEY_A : KEY_B;
      dragging = 1;
      dragX = x;
      dragY = y;
      return 0;
    }
    if (y >= 204)
      return x < 80 ? KEY_A : x < 160 ? KEY_X : x < 240 ? KEY_Y : KEY_B;
    int i = (cur / 12) * 12 + (y - 30) / 28 + (x >= 160 ? 6 : 0);
    if (y >= 30 && y < 198 && i < nopt) {
      int confirm = i == cur || selectedPair >= 0;
      cur = i;
      bagError = 0;
      return confirm ? KEY_A : KEY_TOUCH;
    }
    return 0;
  }
  if (device == MINI_A51_ANAGRAM) {
    touchDigit = -1;
    if (x >= 266 && x < 315 && y >= 8 && y < 45)
      return KEY_START;
    if (y >= 211)
      return x >= 250 ? KEY_L : x >= 178 ? KEY_X : 0;
    if (y < 6 || y >= 204)
      return 0;
    if (x >= 6 && x < 53)
      touchDigit = 1 + (y - 6) / 22;
    else if (x >= 266 && x < 315 && y >= 81 && y < 127)
      touchDigit = 0;
    else if (x >= 61 && x < 259)
      cur = (y - 6) / 22 * 9 + (x - 61) / 22;
    else
      return 0;
    return KEY_TOUCH;
  }
  if (y >= 211)
    return deviceKeyTouch(x);
  if (extendedSize())
    return boardTouch(x, y);
  if (casino() || device == MINI_B12_SLOT) {
    if (y < 57 || y >= 155)
      return 0;
    cur = x * deviceSize() / 320;
    return KEY_A;
  }
  if (device == MINI_B11_PIANO) {
    cur = x / 40;
    return KEY_A;
  }
  if (device == MINI_A11_TRICKINGPICTURE) {
    cur = y >= 112 ? 2 : x < 160 ? 0 : 1;
    return KEY_A;
  }
  if (devicePin() >= 0 && y >= 65 && y < 180) {
    cur = x / 64 + (y >= 122 ? 5 : 0);
    return KEY_A;
  }
  return 0;
}
static void worldInput(u32 k) {
  int dx = !!(k & KEY_RIGHT) - !!(k & KEY_LEFT),
      dy = !!(k & KEY_DOWN) - !!(k & KEY_UP);
  if (mode == EXPLORE) {
    if (k & KEY_L) {
      worldBag();
      return;
    }
    if (k & KEY_Y) {
      mode = CALC;
      return;
    }
    if (k & (KEY_R | KEY_X)) {
      mode = RECORDS;
      fileCursor = 0;
      recordPage = k & KEY_R ? 1 : -1;
      return;
    }
    if (!nopt)
      return;
    if (k & KEY_B && back >= 0)
      cur = back;
    else if (!(k & KEY_A)) {
      cur = (cur + dx + dy + nopt) % nopt;
      return;
    }
    worldAction(roomActions[options[cur]].start);
  } else if (mode == INVENTORY) {
    if (previewItem && nopt) {
      yaw = (yaw + dx * 30) % 360;
      pitch = (pitch + dy * 30) % 360;
      if (k & KEY_X)
        previewZoom ^= 1;
      if (k & (KEY_B | KEY_L | KEY_Y | KEY_A)) {
        dragging = previewItem = 0;
        if (k & KEY_A) {
          world.inspect = 1;
          worldAction(roomItems[options[cur]].start);
        }
      }
      return;
    }
    if (k & (KEY_B | KEY_L)) {
      if (selectedPair >= 0)
        selectedPair = -1;
      else {
        cur = 0;
        explore();
      }
    } else if (nopt) {
      if (dx || dy) {
        cur = (cur + dx + dy + nopt) % nopt;
        bagError = 0;
        return;
      }
      RoomItem it = roomItems[options[cur]];
      if (k & KEY_Y) {
        previewItem = !!banks[7];
        if (previewItem) {
          yaw = -12;
          pitch = 8;
          previewZoom = 0;
        } else {
          world.inspect = 1;
          worldAction(it.start);
        }
      } else if (k & (KEY_A | KEY_X)) {
        if (selectedPair >= 0)
          worldCombine(selectedPair, it.key);
        else if (k & KEY_X)
          selectedPair = it.key;
        else {
          world.hand = it.key;
          cur = 0;
          explore();
        }
      }
    }
  } else if (mode == RECORDS) {
    fileInput(k, dx, dy);
  } else if (mode == MACHINE) {
    if (device == MINI_A51_ANAGRAM && (k & KEY_TOUCH)) {
      if (touchDigit >= 0)
        enterDigit(touchDigit);
      touchDigit = -1;
      return;
    }
    if (k & KEY_B) {
      if (device != MINI_A51_ANAGRAM)
        finishDevice(0);
      return;
    }
    if (k & KEY_L) {
      resetDevice();
      return;
    }
    if (device == MINI_B32_OSHIGURUMA) {
      cartMove(cur + dx + 5 * dy);
      return;
    }
    if ((k & KEY_Y) && extendedSize()) {
      const int *ans;
      if (signalLength(&ans) && used) {
        used--;
        wrong = 0;
      }
      return;
    }
    int size = deviceSize();
    cur = (cur + dx +
           dy * (extendedSize() && size > 5 && boardColumns() != size
                     ? boardColumns()
                 : size == 81 ? 9
                 : size == 10 ? 5
                              : 1) +
           size) %
          size;
    if (k & (KEY_A | KEY_X))
      machineStep(!!(k & KEY_X));
  }
}
static void worldDraw(int *t, int *b) {
  if (mode == CREDITS) {
    *t = *b = -1;
    staffDraw();
    return;
  }
  if (banks[7] && mode == MACHINE)
    for (int i = 0; i < LEN(devicePictures); i++)
      if (devicePictures[i].scene == device)
        *t = devicePictures[i].fn;
  if (mode == RECORDS && recordPage == -1) {
    showArea(t);
    return;
  }
  if (mode == RECORDS && recordPage)
    *t = BOOK_BG;
  else if (banks[7] && mode == RECORDS)
    for (int i = 0; i < LEN(roomPlans); i++)
      if (roomPlans[i].scene == world.room)
        *t = roomPlans[i].fn;
  if (mode == EXPLORE) {
    box(bot, 0, 0, 320, 23, INK);
    worldText(bot, W_UI_9, 8, 1, AQUA);
    int i = itemSlot(world.hand);
    if (i >= 0)
      itemName(bot, i, 160, 6, GOLD, 1);
    else
      centerText(bot, nodes[world.node].title, 160, 1, GOLD);
    caption(bot, filesKey, 276, 1, AQUA);
    box(bot, 0, 219, 320, 21, INK);
    if (nopt)
      objectTitle(options[cur]);
    worldText(bot, W_UI_0, 254, 219, AQUA);
    caption(top, exploreHelp, 200, 217, WHITE);
    return;
  }
  if (mode == ENDING) {
    *b = -1;
    centerText(bot, W_UI_22, 160, 104, GOLD);
    centerText(bot, W_UI_6, 160, 142, AQUA);
    return;
  }
  if (mode == INVENTORY) {
    if (previewItem && nopt) {
      *b = -1;
      inspection();
      return;
    }
    *b = BAG_BG;
    panel(2, 2, 316, 236);
    centerText(bot,
               bagError            ? W_UI_14
               : selectedPair >= 0 ? W_UI_10
                                   : W_UI_9,
               160, 4, AQUA);
    if (!nopt)
      centerText(bot, W_UI_11, 160, 95, WHITE);
    for (int j = cur / 12 * 12; j < nopt && j < cur / 12 * 12 + 12; j++) {
      int x = j % 12 >= 6 ? 162 : 7, y = 30 + j % 6 * 28;
      RoomItem i = roomItems[options[j]];
      if (j == cur)
        outline(bot, x, y, 149, 26, GOLD);
      itemName(bot, options[j], x + 3, y + 7,
               i.key == world.hand     ? GOLD
               : i.key == selectedPair ? AQUA
                                       : WHITE,
               0);
    }
    caption(bot, holdHelp, 40, 210, WHITE);
    caption(bot, combineHelp, 120, 210, WHITE);
    caption(bot, inspectKey, 200, 210, WHITE);
    caption(bot, backKey, 280, 210, WHITE);
    return;
  }
  if (mode == RECORDS) {
    *b = FILE_BG;
    panel(3, 3, 314, 234);
    if (recordPage) {
      fileDraw();
      return;
    }
    caption(bot, mapHelp, 160, 211, AQUA);
    caption(bot, deckHelp, 160, 13, AQUA);
    for (int j = 0; j < LEN(decks); j++) {
      Deck d = decks[j];
      int y = 50 + j * 34;
      worldText(bot, deckNames[j], 28, y, world.v[d.map] ? GOLD : 0x74b0);
      if (world.v[d.map]) {
        worldText(bot, W_UI_17, 86, y, WHITE);
        for (int i = 0; i < d.count; i++)
          box(bot, 160 + 20 * i, y + 5, 12, 10,
              world.v[d.flags[i]] ? AQUA : INK);
      } else
        worldText(bot, W_UI_1, 86, y, 0x74b0);
    }
    int files = 0;
    for (int j = 0; j < LEN(records); j++)
      files += !!world.v[recordFlags[j]];
    centerText(bot, W_UI_36, 142, 181, WHITE);
    centerText(bot, digitLabels[files], 182, 181, GOLD);
    return;
  }
  if (extendedSize()) {
    *b = -1;
    drawBoard();
    return;
  }
  if (device == MINI_A11_TRICKINGPICTURE) {
    *t = W_BG2_MAIN;
    *b = -1;
    box(bot, 0, 0, 320, 211, INK);
    for (int j = 0; j < 3; j++) {
      int x = j == 2 ? 118 : 65 + j * 106, y = j == 2 ? 119 : 14;
      const u16 *data = (const u16 *)(art + tileArt[tile[j]]);
      for (int r = 0; r < 84; r++)
        for (int c = 0; c < 84; c++) {
          int px = c, py = r;
          for (int turn = 0; turn < angle[tile[j]]; turn++) {
            int old = px;
            px = 83 - py;
            py = old;
          }
          u16 rgb = data[r * 84 + c];
          if (rgb)
            pixel(bot, x + px, y + py, rgb);
        }
      outline(bot, x - 2, y - 2, 88, 88, j == cur ? GOLD : WHITE);
    }
  } else if (device == MINI_B11_PIANO) {
    *t = -1;
    *b = W_BG_PIANO;
    const u16 *data = (const u16 *)(art + W_SCORE);
    for (int y = 0; y < 109; y++)
      for (int x = 0; x < 384; x++)
        pixel(top, x + 8, y + 48, data[y * 384 + x]);
    for (int j = 0; j < 16; j++)
      box(top, 40 + 20 * j, 183, 16, 8,
          j >= used                   ? PANEL
          : playKeys[j] == wANSWER[j] ? AQUA
                                      : 0xf185);
    for (int j = 0; j < 8; j++) {
      box(bot, j * 40, 30, 39, 168, j == cur ? GOLD : WHITE);
      centerText(bot, pianoNames[j], j * 40 + 20, 166, INK);
      if (j != 2 && j != 6 && j != 7)
        box(bot, 30 + j * 40, 30, 19, 92, INK);
    }
    if (used == 16 && wrong)
      centerText(top, W_UI_24, 200, 200, GOLD);
  } else if (device == MINI_A51_ANAGRAM) {
    *t = *b = -1;
    if (banks[7])
      puzzlePiece(top, finalPortrait, 1, 0, 40, 0, 320, 240, 0);
    box(bot, 0, 0, 320, 240, INK);
    for (int i = 0; i < 81; i++) {
      int x = 61 + 22 * (i % 9), y = 6 + 22 * (i / 9);
      box(bot, x, y, 22, 22, cur == i ? 0x7305 : PANEL);
      if (grid[i])
        centerText(bot, digitLabels[grid[i]], x + 11, y,
                   game_DRAW_STARTPNL[i] ? WHITE : AQUA);
      outline(bot, x, y, 23, 23, SEA);
    }
    for (int i = 0; i < 4; i++) {
      box(bot, 61 + 66 * i, 6, 2, 200, WHITE);
      box(bot, 61, 6 + 66 * i, 200, 2, WHITE);
    }
    outline(bot, 61 + 22 * (cur % 9), 6 + 22 * (cur / 9), 23, 23, GOLD);
    for (int i = 1; i <= 9; i++) {
      int y = 6 + 22 * (i - 1);
      box(bot, 6, y, 47, 21, grid[cur] == i ? 0x7305 : PANEL);
      centerText(bot, digitLabels[i], 29, y, grid[cur] == i ? GOLD : AQUA);
    }
    outline(bot, 266, 8, 49, 37, SEA);
    menuLabel(UI_TABWRITE, 290, 26, AQUA);
    outline(bot, 266, 81, 49, 46, SEA);
    caption(bot, eraseHelp, 290, 94, game_DRAW_STARTPNL[cur] ? SEA : WHITE);
    caption(bot, sudokuHelp, 88, 213, WHITE);
    caption(bot, clearKey, 214, 213, AQUA);
    caption(bot, resetKey, 283, 213, GOLD);
    return;
  } else if (device == MINI_B12_SLOT || casino()) {
    int slot = device == MINI_B12_SLOT, n = deviceSize();
    panel(3, 5, 314, 200);
    centerText(bot, slot ? W_EXT_3 : n == 7 ? W_EXT_2 : W_EXT_1, 160, 16, AQUA);
    for (int i = 0; i < n; i++) {
      int x = i * 320 / n + 4, w = 320 / n - 8, at = -1;
      for (int j = 0; j < used; j++)
        if (typed[j] == i)
          at = j;
      int own = slot || worldItem(casinoCardIds[i]) == 1;
      box(bot, x, 57, w, 98, at >= 0 ? 0x236d : own ? WHITE : INK);
      outline(bot, x, 57, w, 98, cur == i ? GOLD : SEA);
      if (cur == i)
        outline(bot, x - 1, 56, w + 2, 100, GOLD);
      if (slot && banks[7])
        puzzlePiece(bot, suits, LEN(suits), i, x + (w - 64) / 2, 61, 64, 64, 0);
      else
        centerText(bot, digitLabels[i + (slot ? 1 : 2)], x + w / 2, 92,
                   at >= 0 ? WHITE
                   : own   ? INK
                           : 0x52ac);
      if (at >= 0)
        centerText(bot, digitLabels[at + 1], x + w / 2, 129, GOLD);
    }
    if (wrong)
      centerText(bot, W_UI_24, 160, 172, GOLD);
    else
      for (int i = 0; i < used; i++)
        centerText(bot, digitLabels[typed[i] + (slot ? 1 : 2)], 140 + i * 20,
                   170, AQUA);
  } else if (devicePin() >= 0) {
    *b = W_BG_NYURYOKU;
    panel(20, 7, 280, 45);
    for (int j = 0; j < used; j++)
      worldText(bot, digitLabels[typed[j]], 82 + j * 23, 20, GOLD);
    if (wrong)
      centerText(bot, W_UI_24, 160, 20, GOLD);
    for (int i = 0; i < 10; i++) {
      int x = i % 5 * 64, y = 65 + i / 5 * 57;
      panel(x, y, 63, 56);
      centerText(bot, digitLabels[i], x + 31, y + 18, i == cur ? GOLD : WHITE);
    }
  } else {
    panel(8, 80, 304, 60);
    centerText(bot, W_UI_21, 160, 99, GOLD);
    return;
  }
  drawDeviceKeys();
}
