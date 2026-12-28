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
static u32 fileTouch(int x, int y) {
  if (recordPage == -1)
    return y < 25 && x >= 240 ? KEY_R : KEY_B;
  if (y >= 205) {
    if (!recordPage)
      return x < 105 ? KEY_R : x < 215 ? KEY_B : KEY_Y;
    if (recordPage == 1)
      return x < 105 ? KEY_A : x < 215 ? KEY_X : KEY_B;
    return x < 105 ? KEY_LEFT : x < 215 ? KEY_B : KEY_RIGHT;
  }
  if (!recordPage)
    return KEY_R;
  if (y < 30)
    return x < 160 ? KEY_LEFT : KEY_RIGHT;
  if (y >= 198)
    return 0;
  int index = fileCursor / FILE_ROWS * FILE_ROWS + (y - 30) / 28;
  if (index >= fileCount())
    return 0;
  fileCursor = index;
  return recordPage == 2 ? KEY_TOUCH : KEY_A;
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
  if (k & KEY_Y) {
    mode = CALC;
    return;
  }
  if (k & KEY_X) {
    recordPage = !recordPage;
    return;
  }
  if (k & KEY_R) {
    if (recordPage == 0)
      recordPage = 1;
    else
      explore();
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
  if (recordPage == 1 && dx) {
    int pages = (count + FILE_ROWS - 1) / FILE_ROWS;
    fileCursor = (fileCursor / FILE_ROWS + pages + dx) % pages * FILE_ROWS;
  } else
    fileCursor = (fileCursor + dx + dy + count) % count;
  cue(S_SE_A32D_FILE_PAGE, 90, 0);
}
static void fileTitle(int index, int x, int y, int color) {
  if (index < LEN(handbook))
    caption(bot, handbook[index][0], x, y, color);
  else
    glyphRow(bot, (const u16 *)(artAt(recordTitles[index - LEN(handbook)])),
             x - 126, y + 3, 21);
}
static void fileDraw(void) {
  int count = fileCount();
  {
    caption(bot, libraryHelp, 160, 6, AQUA);
    int page = fileCursor / FILE_ROWS;
    if (count > FILE_ROWS) {
      centerText(bot, digitLabels[1 + page], 28, 6, GOLD);
      centerText(bot, digitLabels[(count + FILE_ROWS - 1) / FILE_ROWS], 292, 6,
                 WHITE);
    }
    for (int row = 0; row < FILE_ROWS; row++) {
      int i = page * FILE_ROWS + row, y = 30 + 28 * row;
      if (i >= count)
        break;
      box(bot, 14, y, 292, 26, PANEL);
      if (i == fileCursor)
        outline(bot, 14, y, 292, 26, GOLD);
      fileTitle(fileIndex(i), 160, y + 2, i == fileCursor ? GOLD : WHITE);
    }
    caption(bot, recordPage == 1 ? fileHelp : pageHelp, 160, 210, WHITE);
  }
  if (recordPage == 1)
    return;
  int i = fileIndex(fileCursor);
  box(top, 28, 8, 344, 224, SHADE);
  outline(top, 28, 8, 344, 224, SEA);
  if (i < LEN(handbook))
    caption(top, handbook[i][0], 200, 14, GOLD);
  else
    glyphRow(top, (const u16 *)(artAt(recordTitles[i - LEN(handbook)])), 50, 20,
             25);
  if (i < LEN(handbook) - LEN(filePages)) {
    for (int j = 1; handbook[i][j]; j++)
      caption(top, handbook[i][j], 200, 36 + j * 28, WHITE);
  } else {
    const FilePage *doc =
        i >= LEN(handbook) ? records + (i - LEN(handbook))
                           : filePages + (i - (LEN(handbook) - LEN(filePages)));
    for (int j = 0; j < doc->n; j++)
      glyphRow(top, (const u16 *)artAt(doc->rows[j]), 50, 44 + 16 * j, 25);
  }
}
