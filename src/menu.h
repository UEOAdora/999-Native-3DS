// The title and system menus never borrow the script's choice/item cursor.
enum { T_NEW, T_LOAD, T_RECORDS, T_FLOW, T_SETUP, T_COUNT };
enum { M_SAVE, M_MAP, M_CALC, M_FILE, M_LOG, M_FLOW, M_SETTINGS, M_HOME };
static int titleRow, systemRow, menuTool, homeChoice;
static const int titleNames[] = {UI_TITLE_NEW, UI_TITLE_LOAD, UI_TITLE_READ,
                                 UI_TITLE_FLOW, UI_TITLE_SET};
static const int systemNames[] = {UI_SAVE, UI_MAP,  UI_CALC, UI_FILE,
                                  UI_LOG,  UI_FLOW, UI_SET,  UI_HOME};
static const int valuesUI[] = {UI_P0,  UI_P1,  UI_P2,  UI_P3, UI_P4,  UI_P5,
                               UI_P6,  UI_P7,  UI_P8,  UI_P9, UI_P10, UI_P11,
                               UI_P12, UI_P13, UI_P14, UI_P15};
static void setupTitle(void) {
  if (!catalogReady)
    scanCatalog();
  titleRow = recentSlot >= 0 ? T_LOAD : T_NEW;
  settingsOpen = homePrompt = menuTool = 0;
}
static int titleAvailable(int id) { return id != T_LOAD || recentSlot >= 0; }
// Small local mask atlas. Actual game text continues using the DS glyphs.
static void menuLabel(int offset, int cx, int cy, int color) {
  const u8 *data = menuFont + offset;
  int w = data[0] + 256 * data[1], h = data[2];
  data += 3;
  int x = cx - w / 2, y = cy - h / 2;
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      int a = data[j * w + i];
      if (!a)
        continue;
      if (a == 255) {
        pixel(bot, x + i, y + j, color);
        continue;
      }
      // Only the large title lettering has partial coverage. Blend it into
      // the button's actual RGBA4 texel instead of outlining each stroke.
      if ((unsigned)(x + i) >= 320 || (unsigned)(y + j) >= 240)
        continue;
      u16 *dst = bot + morton(x + i, y + j, 512);
      int fg = packedUI(color), bg = *dst, result = 15;
      for (int shift = 4; shift <= 12; shift += 4) {
        int p = (fg >> shift) & 15, q = (bg >> shift) & 15;
        result |= ((p * a + q * (255 - a) + 127) / 255) << shift;
      }
      *dst = result;
    }
}
static void metal(int x, int y, int w, int h, int name, int selected,
                  int enabled) {
  for (int j = 0; j < h; j++) {
    int v = j * 24 / h;
    for (int i = 0; i < w; i++) {
      int u = i < 10 ? 48 + i : i >= w - 10 ? 208 + i - w : 62 + i % 20;
      int edge = low(i, w - 1 - i);
      if (edge + low(v, 23 - v) < 5)
        continue;
      int c = titleButton[v * 256 + u], r = c & 31, g = (c >> 5) & 31,
          b = (c >> 10) & 31;
      if (!enabled) {
        r /= 4;
        g /= 3;
        b /= 3;
      } else if (!selected) {
        r /= 4;
        g = g * 2 / 3;
        b = b * 3 / 4;
      } else if (edge >= 5 && v >= 2 && v < 22) {
        r = r * 2 / 3;
        g = low(31, g + 3);
        b = low(31, b + 6);
      }
      pixel(bot, x + i, y + j, (r << 11) | (g << 6) | b);
    }
  }
  if (selected) {
    for (int j = -6; j <= 6; j++)
      for (int i = 0; i <= 6 - abs(j); i++) {
        pixel(bot, x + 7 + i, y + h / 2 + j, GOLD);
        pixel(bot, x + w - 8 - i, y + h / 2 + j, GOLD);
      }
  }
  menuLabel(name, x + w / 2, y + h / 2,
            !enabled ? 0xad75 : selected ? INK : WHITE);
}
#include "slots.h"
static void drawTitle(void) {
  for (int i = 0; i < T_COUNT; i++)
    metal(42, 16 + i * 40, 236, 34, titleNames[i], titleRow == i,
          titleAvailable(i));
}
static u32 titleTouch(int x, int y) {
  if (x < 42 || x >= 278 || y < 16 || y >= 210 || (y - 16) % 40 >= 34)
    return 0;
  int id = (y - 16) / 40;
  if (!titleAvailable(id))
    return 0;
  titleRow = id;
  return KEY_A;
}
static int titleInput(u32 k) {
  int dy = !!(k & KEY_DOWN) - !!(k & KEY_UP);
  noticeFrames = 0;
  if (dy) {
    do {
      titleRow = (titleRow + T_COUNT + dy) % T_COUNT;
    } while (!titleAvailable(titleRow));
    cue(S_SE_SYS_CLICK, 60, 0);
  }
  if (!(k & (KEY_A | KEY_START)))
    return 0;
  switch (titleRow) {
  case T_LOAD:
    if (recentSlot < 0 || !resumePair(slotPair(recentSlot))) {
      scanCatalog();
      setupTitle();
      saveNotice = 63;
      noticeFrames = 90;
    }
    break;
  case T_RECORDS:
    openRecords(0);
    break;
  case T_FLOW:
    chartInput(KEY_SELECT);
    break;
  case T_SETUP:
    openOptions();
    break;
  default:
    cur = 0;
    mode = PLAY;
    return 1;
  }
  return 0;
}
static void drawOptions(void) {
  static const int names[] = {UI_VOICE, UI_MUSIC, UI_SE, UI_MOVIE, UI_SPEED};
  static const int speeds[] = {UI_SLOW, UI_NORMAL, UI_FAST, UI_INSTANT};
  if (mode != TITLE)
    box(bot, 0, 0, 320, 240, INK);
  box(bot, 6, 3, 308, 218, INK);
  outline(bot, 6, 3, 308, 218, 0x43b7);
  menuLabel(settingsError ? UI_WRITE_ERR : UI_SET, 160, 19,
            settingsError ? GOLD : AQUA);
  for (int i = 0; i < OPT_COUNT; i++) {
    int y = OPTION_TOP + i * OPTION_STEP, active = i == settingRow, limit = levelLimit[i],
        col = active ? GOLD : AQUA;
    box(bot, 13, y, 294, 24, active ? 0x124e : 0x08e6);
    if (active)
      outline(bot, 13, y, 294, 24, GOLD);
    if (i == OPT_FONT) {
      for (int k = 0; k < 4; k++)
        dsLetter(bot, fontLabels[k], 23 + 16*k, y+4, active ? GOLD : WHITE);
      for (int dot = 0; dot < 2; dot++) {
        int x = dot ? FONT_SPLIT : FONT_LEFT;
        int selected = levels[i] == dot;
        box(bot, x, y+2, 100, 20, selected ? 0x0232 : INK);
        outline(bot, x, y+2, 100, 20, selected ? col : 0x322e);
        for (int k = 0; k < 2; k++) {
          dsLetter(bot, fontLabels[4+2*dot+k], x+12+16*k, y+4, selected ? col : WHITE);
          dsLetter(bot, fontLabels[8+2*dot+k], x+56+(16-dot)*k, y+4, WHITE);
        }
      }
      continue;
    }
    menuLabel(names[i], 55, y + 12, active ? GOLD : WHITE);
    for (int j = 0; j < limit; j++) {
      int x = 100 + 136 * j / limit;
      box(bot, x, y + 8, 100 + 136 * (j + 1) / limit - x - 2, 9,
          j < levels[i] ? col : 0x322e);
    }
    menuLabel(i == OPT_TEXT ? speeds[levels[i]] : valuesUI[levels[i]], 271,
              y + 12, WHITE);
  }
  metal(13, 187, 94, 29, UI_DEFAULT, 0, 1);
  metal(113, 187, 94, 29, UI_CANCEL, 0, 1);
  metal(213, 187, 94, 29, UI_APPLY, 1, 1);
}
static int systemAvailable(int id) {
  if (id == M_LOG)
    return historyCount > 0;
  if (id == M_MAP) {
    if (mode == LOOK || mode == EXPLORE)
      return 1;
    if (stage != WORLD)
      return 0;
    for (int j = 0; j < LEN(decks); j++)
      if (world.v[decks[j].map])
        return 1;
    return 0;
  }
  if (id == M_FILE || id == M_CALC)
    return mode == EXPLORE ||
           (stage == WORLD ? world.v[WV_FILE_ENABLE] : var[BOOK_FLAG]);
  return 1;
}
static void systemDraw(void) {
  if (homePrompt) {
    box(bot, 19, 60, 282, 122, INK);
    outline(bot, 19, 60, 282, 122, SEA);
    menuLabel(UI_TO_TITLE, 160, 82, WHITE);
    menuLabel(UI_LOST, 160, 108, GOLD);
    metal(33, 133, 122, 34, UI_YES, !homeChoice, 1);
    metal(165, 133, 122, 34, UI_NO, homeChoice, 1);
    return;
  }
  box(bot, 0, 129, 320, 111, INK);
  box(bot, 0, 129, 320, 1, AQUA);
  menuLabel(systemAvailable(systemRow) ? UI_HELP : UI_LOCK, 160, 143,
            systemAvailable(systemRow) ? AQUA : GOLD);
  for (int i = 0; i < 8; i++) {
    int x = (i % 4) * 80, y = i >= 4 ? 158 : 200;
    int enabled = systemAvailable(i), selected = systemRow == i;
    box(bot, x + 2, y, 76, 36, !enabled ? 0x10e6 : selected ? 0x126f : 0x11ac);
    outline(bot, x + 2, y, 76, 36, selected ? GOLD : enabled ? 0x4c19 : 0x294b);
    if (selected)
      box(bot, x + 2, y + 33, 76, 3, GOLD);
    menuLabel(systemNames[i], x + 40, y + (selected ? 17 : 18),
              selected  ? GOLD
              : enabled ? WHITE
                        : 0x7bf0);
  }
}
static u32 systemTouch(int x, int y) {
  if (homePrompt) {
    if (y < 133 || y >= 167 || x < 33 || x >= 287 || (x >= 155 && x < 165))
      return 0;
    homeChoice = x >= 165;
  } else {
    if (y < 129)
      return KEY_B;
    if (y < 158 || y >= 236 || (y >= 194 && y < 200))
      return 0;
    systemRow = x / 80 + (y < 200 ? 4 : 0);
  }
  return KEY_A;
}
static void systemInput(u32 k) {
  if (homePrompt) {
    if (k & (KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN))
      homeChoice ^= 1;
    if ((k & KEY_A) && !homeChoice) {
      homePrompt = menuOpen = 0;
      if (autoRecord())
        resetTitle();
      else {
        saveNotice = 62;
        noticeFrames = 100;
      }
    } else if (k & (KEY_B | KEY_A))
      homePrompt = 0;
    return;
  }
  if (k & (KEY_B | KEY_ZL)) {
    menuOpen = 0;
    nextGlyph = osGetTime() + textStep();
    return;
  }
  int dx = !!(k & KEY_RIGHT) - !!(k & KEY_LEFT);
  if (k & (KEY_UP | KEY_DOWN))
    systemRow ^= 4;
  if (dx)
    systemRow = (systemRow & 4) | ((systemRow + dx + 4) % 4);
  if (k & KEY_START)
    systemRow = M_SAVE;
  if (k & KEY_SELECT)
    systemRow = M_FLOW;
  if (!(k & (KEY_A | KEY_START | KEY_SELECT)) || !systemAvailable(systemRow))
    return;
  switch (systemRow) {
  case M_SETTINGS:
    openOptions();
    return;
  case M_HOME:
    homeChoice = homePrompt = 1;
    return;
  case M_FLOW:
    menuOpen = 0;
    chartInput(KEY_SELECT);
    return;
  case M_LOG:
    menuOpen = 0;
    historyStart = 0;
    historyPage = 1;
    return;
  case M_SAVE:
    menuOpen = 0;
    openRecords(1);
    return;
  case M_CALC:
    menuTool = CALC;
    return;
  default:
    if (systemRow == M_MAP && mode == LOOK) {
      menuOpen = 0;
      mapOpen = 1;
      return;
    }
    menuTool = RECORDS;
    recordPage = systemRow == M_FILE ? 1 : mode == EXPLORE ? -1 : 0;
    fileCursor = 0;
    return;
  }
}
// Keep the script cursor intact when closing a utility from a dialogue page.
static void toolInput(u32 k) {
  int dx = !!(k & KEY_RIGHT) - !!(k & KEY_LEFT),
      dy = !!(k & KEY_DOWN) - !!(k & KEY_UP);
  if (menuTool == CALC) {
    if (k & (KEY_B | KEY_Y))
      menuTool = 0;
    else
      calcButton(k, dx, dy);
  } else if (recordPage == -1) {
    if (k & KEY_R)
      recordPage = 1;
    else if (k & (KEY_B | KEY_A | KEY_X))
      menuTool = 0;
  } else if (k & KEY_Y) {
    if (systemAvailable(M_CALC))
      menuTool = CALC;
  } else if (((k & KEY_B) && recordPage != 2) || (k & KEY_L))
    menuTool = 0;
  else if ((k & KEY_X) && recordPage &&
           (stage != WORLD || !systemAvailable(M_MAP)))
    return;
  else if (!recordPage && (k & (KEY_A | KEY_X | KEY_R)) &&
           !systemAvailable(M_FILE))
    return;
  else
    fileInput(k, dx, dy);
}
