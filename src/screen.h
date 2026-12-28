static void panel(int x, int y, int w, int h) {
  box(bot, x, y, w, h, SHADE);
  const u8 *frame = artAt(DS_FRAME);
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      if (i == 8 && w > 16 && j >= 8 && j < h - 8)
        i = w - 8;
      int tx = i < 8        ? 0
               : i >= w - 8 ? 2
                            : 1,
          ty = j < 8        ? 0
               : j >= h - 8 ? 2
                            : 1;
      int tile = ty * 3 + tx - (ty == 2 || (ty == 1 && tx == 2));
      int ix = (tx == 2 ? i - w + 8 : i) & 7,
          iy = (ty == 2 ? j - h + 8 : j) & 7;
      int c =
          frame[tile * 32 + iy * 4 + ix / 2] >> (4 * (ix & 1)) & 15;
      if (c)
        pixel(bot, x + i, y + j, framePal[c]);
    }
}
static void glyphRow(u16 *fb, const u16 *str, int x, int y, int count) {
  for (int k = 0; k < count && str[k]; k++) {
    const Glyph *g = glyphs + str[k];
    for (int j = 0; j < 11; j++)
      for (int i = 0; i < 12; i++)
        if ((g->row[j] >> i) & 1) {
          int tx = x + k * (count == 25 ? 12 : 13) + i;
          pixel(fb, tx + 1, y + j + 1, 0);
          pixel(fb, tx, y + j + 1, 0);
          pixel(fb, tx, y + j, count == 28 ? GOLD : WHITE);
        }
  }
}
#include "calc.h"
#include "dialog.h"
#include "model.h"
static void rotateItem(int x, int y) {
  if (dragging && (dragX != x || dragY != y)) {
    yaw = (yaw + (x - dragX) * 2) % 360;
    pitch = (pitch + (dragY - y) * 2) % 360;
    dragX = x;
    dragY = y;
    dirty = 1;
  }
}
static void bagDraw(void) {
  panel(0, 0, 79, 34);
  glyph(bot, 0x4005, 9, 11, WHITE);
  label(501, 33, 6, WHITE);
  panel(241, 0, 79, 34);
  glyph(bot, 0x4006, 250, 11, WHITE);
  label(502, 274, 6, nin ? WHITE : SEA);
  if (nin > 1) {
    panel(114, 0, 92, 31);
    glyph(bot, 0x4007, 128, 9, WHITE);
    label(pairReady ? LABEL_EXECUTE : 503, 154, 4,
          combining >= 0 ? GOLD : AQUA);
  }
  for (int j = 0; j < nin; j++) {
    int x = j >= 5 ? 277 : 7, y = 41 + 39 * (j % 5);
    box(bot, x - 2, y - 2, 38, 38,
        inventory[j] == combining ? AQUA
        : j == cur                ? GOLD
                                  : SEA);
    box(bot, x, y, 34, 34, PANEL);
  }
  if (!nin) {
    panel(79, 101, 162, 40);
    label(24, 118, 109, WHITE);
    return;
  }
  if (combining < 0)
    modelDraw(inventory[cur]);
  else {
    panel(78, 78, 64, 64);
    panel(178, 78, 64, 64);
    label(539, 155, 99, WHITE);
    if (!pairReady)
      label(506, 183, 100, AQUA);
  }
  panel(49, 201, 158, 37);
  label(pairReady        ? LABEL_EXECUTE + 1
        : bagError       ? 51
        : combining >= 0 ? 507
                         : 14 + inventory[cur],
        combining >= 0 ? 65 : 81, 208, bagError ? GOLD : WHITE);
  if (held[hand] && combining < 0) {
    panel(209, 201, 62, 37);
    label(504, 224, 208, AQUA);
  }
}
static int option(int j) {
  for (int i = 0; i < nopt; i++)
    if (actions[options[i]].fn == j)
      return i;
  return -1;
}
static int pick(int x, int y) {
  int best = -1, rank = 0x7fffffff;
  for (int i = 0; i < LEN(hits); i++) {
    Hit h = hits[i];
    if (h.view != view || (h.layer >= 0 && !shown[h.layer]))
      continue;
    int o = option(h.fn);
    if (o < 0)
      continue;
    int in = 0, area = 0;
    Point last = points[h.start + h.count - 1];
    for (int j = 0; j < h.count; j++) {
      Point p = points[h.start + j];
      if ((p.y > y) != (last.y > y) &&
          x < p.x + (last.x - p.x) * (y - p.y) / (last.y - p.y))
        in ^= 1;
      area += last.x * p.y - last.y * p.x;
      last = p;
    }
    if (area < 0)
      area = -area;
    if (h.layer < 0)
      area += 200000;
    if (in && area < rank) {
      rank = area;
      best = o;
    }
  }
  return best;
}
#include "world_ui.h"
#include "menu.h"
#include "room_controls.h"
#ifdef CAPTURE_RUN
static int tapX, tapY, tapFrames;
#endif
static u32 touch(int x, int y) {
#ifdef CAPTURE_RUN
  tapX = x;
  tapY = y;
  tapFrames = 14;
#endif
  if (mode == INTERLUDE) {
    if (noticeKind == F_System_MoveIcon)
      return abs(x - moveX) <= 24 && abs(y - moveY) <= 21 ? KEY_A : KEY_B;
    return KEY_A;
  }
  if (chart)
    return chartTouch(x, y);
  if (settingsOpen)
    return optionsTouch(x, y);
  if (saveMenu)
    return slotsTouch(x, y);
  if (menuTool)
    return menuTool == CALC ? calcTouch(x, y) : fileTouch(x, y);
  if (menuOpen)
    return systemTouch(x, y);
  if (!saveMenu && !mapOpen && !bagOpen && !historyPage &&
      (mode == TALK || mode == CHOOSE) &&
      x < 65 && y >= 211)
    return KEY_ZL;
  if ((mode == LOOK || mode == EXPLORE) && !mapOpen) {
    usingPad = 0;
    if (y < 28 && x < 75)
      return KEY_L;
    if (y < 28 && x >= 248)
      return KEY_R;
    if (y >= 211 && x >= 261)
      return KEY_X;
    if (y >= 204 && x < 36 &&
        (mode == LOOK ? held[hand] : worldItem(world.hand) == 1))
      return 0;
  }
  if (!saveMenu && (mode == EXPLORE || mode == INVENTORY || mode == RECORDS ||
                    mode == MACHINE))
    return worldTouch(x, y);
  usingPad = 0;
  if (historyPage) {
    if (y < 30 && x >= 196 && reviewVoice())
      return KEY_Y;
    if (y < 204 || x >= 216)
      return KEY_B;
    return x < 106 ? KEY_UP : KEY_DOWN;
  }
  if (mode == CALC)
    return calcTouch(x, y);
  if (mapOpen)
    return KEY_X;
  if (mode == TALK && stage != 1 && !bagOpen && y < 24)
    return KEY_UP;
  if (mode == CLEAR && stage >= A11B) {
    if (x < 33 || x >= 287)
      return 0;
    if (y >= 99 && y < 135)
      return KEY_A;
    if (y >= 140 && y < 176)
      return KEY_X;
    return 0;
  }
  if (mode == TALK || mode == CLEAR || mode == MISSING || mode == ERROR)
    return KEY_A;
  if (mode == FILE_MESSAGE_WAIT)
    return KEY_A;
  if (mode == DOCUMENT) {
    if (!var[BOOK_FLAG])
      return KEY_B;
    if (y < 206)
      return 0;
    return x < 100 ? KEY_LEFT : x >= 220 ? KEY_RIGHT : KEY_B;
  }
  if (mode == CHOOSE) {
    int row = y - questionTop();
    if (x < 40 || x >= 280 || row < 0 ||
        row >= questions[question].count * questionStep ||
        row % questionStep >= questionStep - 2)
      return 0;
    cur = row / questionStep;
    return KEY_A;
  }
  if (mode == TITLE)
    return titleTouch(x, y);
  if (mode == LOOK) {
    if (back >= 0 && y >= 211 && x >= 123 && x < 197)
      return KEY_B;
    int i = -1;
    if (back < 0 && (x < 25 || x >= 295) && y >= 85 && y < 155) {
      for (int j = 0; j < nopt; j++) {
        int id = actions[options[j]].fn;
        if (x < 25 ? (id == 22 || id == 37 || id == 48)
                   : (id == 23 || id == 38 || id == 49))
          i = j;
      }
    } else
      i = pick(x, y);
    if (i < 0) {
      dirty = 1;
      return 0;
    }
    cur = i;
    return KEY_A;
  }
  if (mode == BAG) {
    if (y < 34)
      return x < 80                           ? KEY_L
             : x >= 240                       ? KEY_R
             : x >= 114 && x < 206 && nin > 1 ? KEY_X
                                              : 0;
    if (y >= 39 && (x < 48 || x >= 272)) {
      int i = (x >= 272 ? 5 : 0) + (y - 39) / 39;
      if (i < nin && y < 234) {
        cur = i;
        return KEY_SELECT;
      }
    }
    if (y >= 201 && x >= 209 && x < 271 && combining < 0 && held[hand])
      return KEY_Y;
    if (nin && y < 201 && x >= 48 && x < 272) {
      dragging = 1;
      dragX = x;
      dragY = y;
    }
    return 0;
  }
  if (mode == DIAL || mode == CARD) {
    if (y >= 210)
      return x < 105    ? KEY_B
             : x >= 204 ? (mode == DIAL ? KEY_A : KEY_X)
                        : KEY_L;
    if (mode == DIAL) {
      if (x >= 201 && x < 280 && y >= 80 && y <= 158)
        return KEY_A;
      if (x >= 56 && x < 201 && y >= 70 && y < 180) {
        cur = (x - 56) / 37;
        return KEY_UP;
      }
    } else {
      if (x >= 255 && y >= 43 && y < 185)
        return KEY_X;
      if (x >= 6 && x < 144 && y >= 43 && y < 175) {
        cur = (x - 6) / 46 + 3 * (y >= 109);
        return KEY_A;
      }
    }
  }
  return 0;
}
static void render(void) {
  beginUI();
  if (chart) {
    drawChart();
    present(-1, -1);
    return;
  }
  if (menuTool) {
    int resume = mode, t = picture, b = FILE_BG;
    mode = menuTool;
    if (mode == RECORDS) {
      if (recordPage == -1) {
        b = secondary;
        box(bot, 0, 211, 320, 29, INK);
        menuLabel(UI_CLOSE, 160, 225, WHITE);
      }
      worldDraw(&t, &b);
    } else
      calcDraw();
    present(t, b);
    mode = resume;
    return;
  }
  int t = picture < 0 ? pictures[CABIN] : picture, b = t;
  if (stage == 1 && mode != CLEAR && mode != ERROR)
    t = pictures[homeView()];
  if (bagOpen)
    b = BAG_BG;
  switch (mode) {
  case PLAY:
    if ((stage == 0 || stage >= STAIRS) && picture < 0)
      t = -1;
    if (stage != 1)
      b = secondary;
    if (film < 0 && (novelCount || spoken >= 0))
      textPage();
    break;
  case TALK:
    if (stage >= STAIRS && picture < 0)
      t = -1;
    if (stage != 1)
      b = secondary;
    textPage();
    break;
  case CHOOSE: {
    t = picture;
    b = secondary;
    textPage();
    Question q = questions[question];
    panel(40, questionTop() - 5, 240, questionStep * q.count + 9);
    for (int j = 0; j < q.count; j++) {
      int y = questionTop() + questionStep * j;
      int id = q.first + j, left = 160 - styled[id].length * 6;
      typeset(id, bot, left, y + 11, 204, 1, 0, 120, WHITE);
      if (cur != j)
        continue;
      const u16 *pointer = (const u16 *)(artAt(DS_POINTER));
      for (int r = 0; r < 10; r++)
        for (int col = 0; col < 10; col++) {
          int c = pointer[10 * r + col];
          if (c) {
            pixel(bot, left - 18 + col, y + 12 + r, c);
            pixel(bot, 319 - left + 18 - col, y + 12 + r, c);
          }
        }
    }
    if (question == 3 && !menuOpen && doorRecorded) {
      panel(92, 185, 136, 29);
      label(727, 111, 189, AQUA);
    }
    break;
  }
  case CALC:
    b = FILE_BG;
    calcDraw();
    break;
  case GUIDE:
    t = roomMaps[mapDir];
    panel(96, 8, 128, 32);
    label(LABEL_EXECUTE + 3, 130, 13, GOLD);
    panel(59, 199, 202, 34);
    label(LABEL_EXECUTE + 2, 84, 205, WHITE);
    break;
  case LOOK:
    if (mapOpen)
      t = roomMaps[mapDir];
    if (usingPad) {
      panel(83, 0, 150, 26);
      label(LABEL_BASE + options[cur], 94, 1, GOLD);
    }
    break;
  case INTERLUDE: {
    t = picture;
    b = secondary;
    if (noticeKind == F_System_MoveIcon) {
      int w = moveSide == 1 ? 28 : 38, h = moveSide == 1 ? 22 : 16;
      puzzlePiece(bot, moveIcons, LEN(moveIcons), moveSide, moveX - w / 2,
                  moveY - h / 2, w, h, 0);
      box(bot, 0, 219, 320, 21, INK);
      caption(bot, movePrompt, 160, 218, AQUA);
      break;
    }
    if (noticeKind != F_System_KeyWait) {
      Clip s = awardLines[noticeKind == F_Call_MapGetMessage];
      u16 *tmp = bot;
      bot = top;
      panel(0, 179, 400, 61);
      bot = tmp;
      dsString(top, s.pos, s.n, 16, 192, WHITE);
    }
    arrow(top, 375, 221);
    break;
  }
  case FILE_MESSAGE_WAIT: {
    u16 *tmp = bot;
    bot = top;
    panel(0, 179, 400, 61);
    bot = tmp;
    glyphRow(top, (const u16 *)(artAt(FILE_MESSAGE)), 10, 188, 28);
    arrow(top, 375, 221);
    break;
  }
  case DOCUMENT:
    b = FILE_BG;
    if (var[BOOK_FLAG]) {
      t = BOOK_BG;
      panel(2, 1, 316, 205);
      if (!filePage) {
        for (int i = 0; i < LEN(bookLines); i++)
          glyphRow(bot, (const u16 *)(artAt(bookLines[i])), 10, 8 + 17 * i, 25);
      } else if (filePage <= LEN(guideLabels)) {
        Clip g = guideLabels[filePage - 1];
        for (int i = 0; i < g.n; i++)
          label(g.pos + i, 15, 10 + i * 26, i ? WHITE : AQUA);
      } else {
        const FilePage *doc = filePages + (filePage - 1 - LEN(guideLabels));
        for (int i = 0; i < doc->n; i++)
          glyphRow(bot, (const u16 *)artAt(doc->rows[i]), 18, 10 + 17 * i, 25);
      }
      panel(0, 209, 97, 31);
      label(521, 25, 213, AQUA);
      panel(222, 209, 98, 31);
      label(522, 248, 213, AQUA);
    } else {
      panel(39, 88, 242, 48);
      label(41, 116, 98, WHITE);
    }
    panel(99, 209, 121, 31);
    label(32, 130, 213, WHITE);
    break;
  case BAG:
    break;
  case CARD:
  case DIAL:
    b = mode == CARD ? CARD_BG : blue ? BLUE_BG : RED_BG;
    panel(0, 0, 320, 28);
    label(mode == CARD ? 7 : 5 + blue, 12, 1, WHITE);
    if (wrong)
      label(35, 207, 1, GOLD);
    if (mode == DIAL)
      box(bot, 59 + 37 * cur, 146, 29, 2, GOLD);
    else
      box(bot, 9 + 46 * (cur % 3), 104 + 66 * (cur / 3), 36, 2, GOLD);
    panel(0, 210, 105, 30);
    label(32, 24, 211, WHITE);
    panel(106, 210, 98, 30);
    label(43, 140, 211, WHITE);
    panel(205, 210, 115, 30);
    label(42, 248, 211, AQUA);
    if (!wrong)
      label(mode == DIAL ? 45 : 53, 154, 1, AQUA);
    break;
  case CREDITS:
  case EXPLORE:
  case MACHINE:
  case INVENTORY:
  case RECORDS:
  case ENDING:
    t = picture;
    b = secondary;
    worldDraw(&t, &b);
    break;
  case TITLE:
    t = b = -1;
    if (!settingsOpen && !saveMenu)
      drawTitle();
    break;
  case CLEAR:
  case MISSING:
    if (mode == CLEAR && stage >= A11B) {
      if (secondary >= 0)
        b = secondary;
      panel(33, 58, 254, 36);
      label(stage == A11B ? 720 : 721, 111, 66, GOLD);
      panel(33, 99, 254, 36);
      menuLabel(UI_HOME, 160, 117, WHITE);
      panel(33, 140, 254, 36);
      label(723, 111, 148, AQUA);
      break;
    }
    // Missing resources and interpreter failures must leave a way back.
    /* fall through */
  case ERROR:
  default:
    t = b = -1;
    box(bot, 0, 0, 320, 240, INK);
    outline(bot, 19, 64, 282, 112, SEA);
    menuLabel(mode == ERROR ? UI_STOPPED : UI_ERROR, 160, 92, GOLD);
    metal(68, 118, 184, 34, UI_HOME, 1, 1);
    break;
  }
  if ((mode == LOOK || mode == EXPLORE) && !saveMenu && !menuOpen && !settingsOpen)
    drawRoomControls();
  if (bagOpen)
    bagDraw();
  if (historyPage)
    historyDraw();
  if (settingsOpen)
    drawOptions();
  else if (menuOpen)
    systemDraw();
  if (saveMenu)
    drawSlots();
  else if (noticeFrames) {
    panel(56, 85, 208, 50);
    label(saveNotice, saveNotice >= 720 ? 102 : 123, 98, WHITE);
  }
#ifdef CAPTURE_RUN
  if (tapFrames && film < 0 && panStart < 0) {
    int r = 12 - tapFrames / 2;
    for (int dy = -r; dy <= r; dy++)
      for (int dx = -r; dx <= r; dx++) {
        int d = dx * dx + dy * dy;
        if (d <= r * r && d >= (r - 2) * (r - 2))
          pixel(bot, tapX + dx, tapY + dy, d > (r - 1) * (r - 1) ? INK : AQUA);
      }
  }
#endif
  present(t, b);
}
