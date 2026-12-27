// Records are a modal overlay. Never use the VM's inventory/choice cursor here.
enum { TAB_SAVE, TAB_READ, TAB_AUTO, TAB_SPECIAL };
static int recordTab, recordIndex, recordConfirm, cancelRecord;
static const int tabNames[] = {UI_TABWRITE, UI_TABREAD, UI_AUTO, UI_SPECIAL};
static const int recordNames[] = {
    UI_SLOT0, UI_SLOT1, UI_SLOT2, UI_SLOT3, UI_SLOT4,  UI_SLOT5,
    UI_SLOT6, UI_SLOT7, UI_SLOT8, UI_SLOT9, UI_SLOT10, UI_SLOT11,
    UI_AUTO0, UI_AUTO1, UI_AUTO2, UI_AUTO3, UI_RETURN, UI_DOOR};
static int firstRecord(int tab) {
  return tab < 2 ? 0 : tab == TAB_AUTO ? MANUAL_COUNT : RETURN_SLOT;
}
static int recordCount(int tab) {
  return tab < 2 ? MANUAL_COUNT : tab == TAB_AUTO ? AUTO_COUNT : 2;
}
static int rowBase(void) {
  return recordIndex - (recordIndex - firstRecord(recordTab)) % 4;
}
static void setRecordTab(int tab) {
  recordTab = tab;
  int first = firstRecord(tab);
  recordIndex = first;
  for (int i = first; i < first + recordCount(tab); i++) {
    if (tab == TAB_SAVE && !catalog[i].valid) {
      recordIndex = i;
      return;
    }
    if (tab != TAB_SAVE && catalog[i].valid &&
        (!catalog[recordIndex].valid ||
         catalog[i].order > catalog[recordIndex].order))
      recordIndex = i;
  }
}
static void openRecords(int writing) {
  if (!catalogReady)
    scanCatalog();
  saveMenu = 1;
  noticeFrames = recordConfirm = 0;
  setRecordTab(writing                      ? TAB_SAVE
               : recentSlot >= MANUAL_COUNT ? TAB_AUTO
                                            : TAB_READ);
}
static void closeRecords(void) {
  saveMenu = recordConfirm = 0;
  nextGlyph = osGetTime() + textStep();
}
static void useRecord(void) {
  int writing = recordTab == TAB_SAVE;
  if (!writing && !catalog[recordIndex].valid)
    return;
  if (!recordConfirm && catalog[recordIndex].valid &&
      (writing || mode != TITLE)) {
    recordConfirm = cancelRecord = 1;
    return;
  }
  closeRecords();
  int pair = slotPair(recordIndex);
  int ok = writing ? writePair(pair) : travelTo(pair);
  if (ok <= 0) {
    scanCatalog();
    if (mode == TITLE)
      setupTitle();
    saveNotice = (writing || ok < 0) ? 62 : 63;
    noticeFrames = 95;
  } else if (writing) {
    saveNotice = 61;
    noticeFrames = 65;
  }
}
static void slotsInput(u32 k) {
  if (recordConfirm) {
    if (k & (KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN))
      cancelRecord ^= 1;
    if ((k & KEY_B) || ((k & KEY_A) && cancelRecord))
      recordConfirm = 0;
    else if (k & KEY_A)
      useRecord();
    return;
  }
  if (k & (KEY_B | KEY_START)) {
    closeRecords();
    return;
  }
  int dt = !!(k & KEY_R) - !!(k & KEY_L);
  if (dt) {
    int tab = recordTab;
    do {
      tab = (tab + 4 + dt) % 4;
    } while (mode == TITLE && tab == TAB_SAVE);
    setRecordTab(tab);
    return;
  }
  int dy = !!(k & KEY_DOWN) - !!(k & KEY_UP);
  int dx = !!(k & KEY_RIGHT) - !!(k & KEY_LEFT);
  int start = firstRecord(recordTab), count = recordCount(recordTab);
  if (dy || (dx && recordTab < 2))
    recordIndex = start + (recordIndex - start + count + dy +
                           (recordTab < 2 ? dx * 4 : 0)) %
                              count;
  if (k & KEY_A)
    useRecord();
}
static u32 slotsTouch(int x, int y) {
  if (recordConfirm) {
    if (y < 131 || y >= 165 || x < 33 || x >= 287 || (x >= 155 && x < 165))
      return 0;
    cancelRecord = x >= 165;
    return KEY_A;
  }
  if (y >= 3 && y < 34) {
    int tab = x / 80;
    if (tab >= 4 || (mode == TITLE && tab == TAB_SAVE))
      return 0;
    setRecordTab(tab);
    dirty = 1;
    return 0;
  }
  if (y >= 38 && y < 206 && x >= 7 && x < 313 && (y - 38) % 42 < 39) {
    int id = rowBase() + (y - 38) / 42;
    if (id >= SLOT_COUNT)
      return 0;
    recordIndex = id;
    dirty = 1;
    return KEY_A;
  }
  if (y < 209)
    return 0;
  if (x >= 231)
    return KEY_B;
  if (recordTab < 2)
    return x < 83 ? KEY_LEFT : x >= 140 ? KEY_RIGHT : 0;
  return 0;
}
// osGetTime uses local calendar days since 1900-01-01.
static void recordStamp(const SlotInfo *item, int x, int y) {
  static const int digits[] = {UI_N0, UI_N1, UI_N2, UI_N3, UI_N4,  UI_N5,
                               UI_N6, UI_N7, UI_N8, UI_N9, UI_N10, UI_N11};
  static const int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int day = item->day, year = 1900, month = 0, leap;
  if (day <= 0 || day > 365242 || item->minute < 0 || item->minute >= 1440)
    return;
  for (;; year++) {
    leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    if (day < 365 + leap)
      break;
    day -= 365 + leap;
  }
  while (month < 11 && day >= lengths[month] + (month == 1 && leap)) {
    day -= lengths[month] + (month == 1 && leap);
    month++;
  }
  int hr = item->minute / 60, mn = item->minute % 60;
  int stamp[] = {year / 1000,
                 year / 100 % 10,
                 year / 10 % 10,
                 year % 10,
                 10,
                 (month + 1) / 10,
                 (month + 1) % 10,
                 10,
                 (day + 1) / 10,
                 (day + 1) % 10,
                 -1,
                 hr / 10,
                 hr % 10,
                 11,
                 mn / 10,
                 mn % 10};
  for (int i = 0; i < LEN(stamp); i++)
    if (stamp[i] >= 0)
      menuLabel(digits[stamp[i]], x + 8 * i, y, 0xae7b);
}
static void drawSlots(void) {
  box(bot, 0, 0, 320, 240, INK);
  for (int i = 0; i < 4; i++)
    metal(80 * i + 1, 3, 78, 31, tabNames[i], i == recordTab,
          i || mode != TITLE);
  int base = rowBase();
  for (int i = base; i < base + 4 && i < SLOT_COUNT; i++) {
    SlotInfo *s = catalog + i;
    int y = 38 + (i - base) * 42, active = i == recordIndex;
    box(bot, 7, y, 306, 39, active ? 0x124e : 0x08e6);
    outline(bot, 7, y, 306, 39, active ? GOLD : 0x220f);
    box(bot, 10, y + 3, 2, 33, active ? GOLD : s->valid ? SEA : PANEL);
    box(bot, 83, y + 4, 1, 31, SEA);
    menuLabel(recordNames[i], 47, y + 19,
              active     ? GOLD
              : s->valid ? AQUA
                         : 0x8472);
    if (!s->valid) {
      menuLabel(UI_EMPTY, 195, y + 19, 0x8472);
      continue;
    }
    int title = s->node >= 0 ? nodes[s->node].title : -1;
    if (title >= 0) {
      if (labelWidth(title) > 208)
        title = nodes[s->node].shortName;
      worldText(bot, title, 94, y + 1, WHITE);
    } else
      menuLabel(UI_OLD, 121, y + 10, WHITE);
    recordStamp(s, 98, y + 29);
    if (i == recentSlot)
      menuLabel(UI_NEWEST, 280, y + 28, GOLD);
    else
      menuLabel(s->kind == MACHINE  ? UI_GRID
                : s->kind == CHOOSE ? UI_BRANCH
                : s->kind == TALK   ? UI_STORY
                                    : UI_ESCAPE,
                280, y + 28, AQUA);
  }
  if (recordTab < 2) {
    static const int pages[] = {UI_PG0, UI_PG1, UI_PG2};
    metal(6, 209, 78, 28, UI_PREV, 0, 1);
    menuLabel(pages[base / 4], 113, 223, AQUA);
    metal(142, 209, 78, 28, UI_NEXT, 0, 1);
  } else
    menuLabel(UI_RECORDS, 112, 223, AQUA);
  metal(230, 209, 84, 28, UI_CLOSE, 0, 1);
  if (recordConfirm) {
    box(bot, 16, 59, 288, 121, INK);
    outline(bot, 16, 59, 288, 121, AQUA);
    menuLabel(recordTab == TAB_SAVE ? UI_OVER : UI_LOADQ, 160, 81, WHITE);
    menuLabel(recordTab == TAB_SAVE ? recordNames[recordIndex] : UI_LOADSAFE,
              160, 109, GOLD);
    metal(33, 131, 122, 34, UI_YES, !cancelRecord, 1);
    metal(165, 131, 122, 34, UI_NO, cancelRecord, 1);
  }
}
