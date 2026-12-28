// Index from the current checkpoint on every open. Never carry a document
// index over from a different route. Guides do not count towards collection.
enum { FILE_ROWS = 6 };
static int fileCursor;
static int fileCount(void) {
  int n = LEN(handbook);
  for (int i = 0; i < LEN(records); i++)
    n += !!world.v[recordFlags[i]];
  return n;
}
static int fileIndex(int which) {
  for (int i = 0; i < LEN(records); i++)
    if (world.v[recordFlags[i]] && which-- == 0)
      return LEN(handbook) + i;
  return which;
}
// X shows the DS camera map. R then X opens the broader deck record.
static const MapView *currentMapView(void) {
  int views[] = {actualView(world.view), world.view, actualView(world.home),
                 world.home};
  for (int i = 0; i < LEN(views); i++) {
    RoomView v = roomViews[views[i]];
    for (int j = 0; j < LEN(mapViews); j++) {
      const MapView *m = mapViews + j;
      if (m->room == world.room && (m->view == v.key || m->view == v.base))
        return m;
    }
  }
  return NULL;
}
static void showArea(int *t) {
  const MapView *m = currentMapView();
  if (!m) {
    for (int j = 0; j < LEN(roomPlans); j++)
      if (roomPlans[j].scene == world.room)
        *t = roomPlans[j].fn;
    return;
  }
  *t = m->texture;
  // The DS origin is the top left of a 16x16 camera. The PC top view
  // has 118 pixels of horizontal padding before the same 4:3 canvas.
  int cx = 40 + (m->x + 8) * 320 / 256, cy = (m->y + 8) * 240 / 192;
  static const int unit[] = {0, 181, 256, 181, 0, -181, -256, -181};
  int dx = unit[m->angle], dy = -unit[(m->angle + 2) % 8];
  for (int y = -13; y <= 13; y++)
    for (int x = -13; x <= 13; x++) {
      int f = (dx * x + dy * y) / 256, s = abs(dx * y - dy * x) / 256;
      if ((f >= -7 && f <= 4 && s <= 6) || (f >= 3 && f <= 10 && s <= 10 - f)) {
        int inner =
            (f >= -5 && f <= 3 && s <= 4) || (f >= 3 && f <= 8 && s <= 8 - f);
        pixel(top, cx + x, cy + y, inner ? (f >= 4 ? GOLD : 0x0252) : WHITE);
      }
    }
  int left = 392 - 12 * m->chars;
  int row = cy > 202 && cx >= left - 14 ? 7 : 215;
  box(top, left - 5, row, 12 * m->chars + 10, 20, SHADE);
  dsString(top, m->name, m->chars, left, row + 4, WHITE);
}
static u32 directoryTouch(int x, int y, int *cursor, int count, int reading) {
  if (y < 36)
    return x < 84 ? KEY_L : x >= 236 ? KEY_A : 0;
  if (y >= 207)
    return x < 85 ? KEY_LEFT : x >= 235 ? KEY_RIGHT : 0;
  if (x < 50 || x > 269 || y < 42 || y >= 204)
    return 0;
  int index = *cursor / FILE_ROWS * FILE_ROWS + (y - 42) / 27;
  if (index >= count)
    return 0;
  *cursor = index;
  // The touch is already decoded. An open document just needs repainting.
  dirty = 1;
  return reading ? 0 : KEY_A;
}
static u32 fileTouch(int x, int y) {
  if (recordPage == -1)
    return y < 25 && x >= 240 ? KEY_R : KEY_B;
  if (!recordPage)
    return y < 205 || x < 105 ? KEY_R : x < 215 ? KEY_B : KEY_Y;
  return directoryTouch(x, y, &fileCursor, fileCount(), recordPage == 2);
}
static void fileInput(u32 k, int dx, int dy) {
  if (recordPage == -1) {
    if (k & KEY_R)
      recordPage = 1;
    else if (k & KEY_Y)
      mode = CALC;
    else if (k & (KEY_X | KEY_B | KEY_A))
      explore();
    return;
  }
  if ((k & KEY_L) && recordPage) {
    explore();
    return;
  }
  if (k & KEY_Y) {
    mode = CALC;
    return;
  }
  if (k & KEY_X) {
    recordPage = !recordPage;
    return;
  }
  if ((k & KEY_R) && recordPage)
    k = KEY_A;
  if (k & KEY_R) {
    recordPage = 1;
    return;
  }
  if (k & KEY_B) {
    if (recordPage == 2)
      recordPage = 1;
    else
      explore();
    return;
  }
  if (k & KEY_A) {
    recordPage = recordPage == 2 ? 1 : recordPage + 1;
    return;
  }
  if (!recordPage || (!dx && !dy))
    return;
  int count = fileCount();
  if (dx) {
    int pages = (count + FILE_ROWS - 1) / FILE_ROWS;
    fileCursor = (fileCursor / FILE_ROWS + pages + dx) % pages * FILE_ROWS;
  } else
    fileCursor = (fileCursor + dx + dy + count) % count;
  cue(S_SE_A32D_FILE_PAGE, 90, 0);
}
enum { CABIN_DOCS = 1 + LEN(guideLabels) + LEN(filePages) };
_Static_assert(CABIN_DOCS == 11 && LEN(handbook) == 10, "DS file tab order");
static int cabinReading;
static void directoryDraw(int cabin, int cursor, int count) {
  toolPage = INDEX_PAGE;
  int page = cursor / FILE_ROWS;
  for (int row = 0; row < FILE_ROWS; row++) {
    int i = page * FILE_ROWS + row;
    if (i >= count)
      break;
    int index = cabin ? i : fileIndex(i);
    int tab = cabin ? index : index < LEN(handbook) ? index + 1 : CABIN_DOCS;
    toolTabs[toolRows++] = tab;
    int y = 42 + 27 * row;
    if (tab == CABIN_DOCS) {
      const u16 *title = (const u16 *)artAt(recordTitles[index - LEN(handbook)]);
      int len = 0;
      while (len < 21 && title[len])
        len++;
      // Fit the original 12px characters inside the index tab.
      for (int j = 0; j < len; j++) {
        const Glyph *g = glyphs + title[j];
        int w = low(12, 198 / len);
        for (int v = 0; v < 11; v++)
          for (int u = 0; u < w; u++)
            if ((g->row[v] >> (u * 12 / w)) & 1)
              pixel(bot, 61 + j*w + u, y + 7 + v, INK);
      }
    }
    if (i == cursor) {
      for (int j = 0; j < 9; j++)
        box(bot, 33+j, y+5+j/2, 1, 14-j, WHITE);
      outline(bot, 32, y+4, 13, 16, INK);
    }
  }
  int pages = (count + FILE_ROWS - 1) / FILE_ROWS;
  centerText(bot, digitLabels[page+1], 144, 215, WHITE);
  centerText(bot, digitLabels[pages], 176, 215, WHITE);
  for (int y = 0; y < 13; y++)
    box(bot, 163-y/2, 219+y, 2, 1, WHITE);
}
static void readDocument(int index) {
  box(top, 28, 8, 344, 224, SHADE);
  if (index < 0) {
    for (int i = 0; i < LEN(bookLines); i++)
      glyphRow(top, (const u16 *)artAt(bookLines[i]), 50, 18 + 17*i, 25);
    return;
  }
  if (index < LEN(handbook))
    caption(top, handbook[index][0], 200, 14, GOLD);
  else
    glyphRow(top, (const u16 *)artAt(recordTitles[index - LEN(handbook)]), 50, 20, 25);
  if (index < LEN(handbook) - LEN(filePages)) {
    for (int j = 1; handbook[index][j]; j++)
      caption(top, handbook[index][j], 200, 36 + j*28, WHITE);
  } else {
    const FilePage *doc = index >= LEN(handbook)
        ? records + (index - LEN(handbook))
        : filePages + (index - (LEN(handbook) - LEN(filePages)));
    for (int j = 0; j < doc->n; j++)
      glyphRow(top, (const u16 *)artAt(doc->rows[j]), 50, 44 + 16*j, 25);
  }
}
static void fileDraw(void) {
  directoryDraw(0, fileCursor, fileCount());
  if (recordPage == 2)
    readDocument(fileIndex(fileCursor));
}
