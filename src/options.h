// User preferences live beside each profile's saves. They are independent
// of timeline snapshots: a jump cannot change the current mixer levels.
static const int levelLimit[OPT_COUNT] = {15, 10, 10, 10, 3, 1};
enum { OPTION_TOP = 34, OPTION_STEP = 25, FONT_LEFT = 100, FONT_SPLIT = 202 };
static u8 previousLevels[OPT_COUNT];
static int settingRow, settingsError;
static void applyLevels(void) {
  selectTextFont(levels[OPT_FONT]);
  if (!audio)
    return;
  mixVoice();
  for (int i = 1; i < LEN(ch); i++)
    if (ch[i].id)
      mixTrack(i);
}
static int readOptions(u8 *dst) {
  Handle f;
  if (R_FAILED(FSUSER_OpenFileDirectly(
          &f, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""),
          fsMakePath(PATH_ASCII, SAVE_BASE "options.bin"), FS_OPEN_READ, 0)))
    return 0;
  u8 data[4 + 2 * OPT_COUNT];
  u32 got = 0;
  int ok = R_SUCCEEDED(FSFILE_Read(f, &got, 0, data, sizeof data));
  FSFILE_Close(f);
  // Keep the original five values and complements at their old offsets.
  // Older builds can read this prefix and ignore the optional font pair.
  if (!ok || got < 4 + 2 * OPT_FONT || memcmp(data, "OPT1", 4))
    return 0;
  for (int i = 0; i < OPT_FONT; i++)
    if (data[i + 4] > levelLimit[i] ||
        data[i + 4] + data[i + 4 + OPT_FONT] != 255)
      return 0;
  memcpy(dst, data + 4, OPT_FONT);
  dst[OPT_FONT] = defaultLevels[OPT_FONT];
  if (got == sizeof data && data[got-2] <= levelLimit[OPT_FONT] &&
      data[got-2] + data[got-1] == 255)
    dst[OPT_FONT] = data[got-2];
  return 1;
}
static int storeOptions(void) {
  Handle f;
  if (R_FAILED(FSUSER_OpenFileDirectly(
          &f, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""),
          fsMakePath(PATH_ASCII, SAVE_BASE "options.bin"),
          FS_OPEN_WRITE | FS_OPEN_CREATE, 0)))
    return 0;
  u8 data[4 + 2 * OPT_COUNT] = "OPT1";
  u32 put = 0;
  for (int i = 0; i < OPT_FONT; i++) {
    data[4 + i] = levels[i];
    data[4 + i + OPT_FONT] = 255 - levels[i];
  }
  data[sizeof data-2] = levels[OPT_FONT];
  data[sizeof data-1] = 255 - levels[OPT_FONT];
  int ok = R_SUCCEEDED(
               FSFILE_Write(f, &put, 0, data, sizeof data, FS_WRITE_FLUSH)) &&
           put == sizeof data;
  FSFILE_Close(f);
  u8 check[OPT_COUNT];
  return ok && readOptions(check) && !memcmp(levels, check, OPT_COUNT);
}
static void loadOptions(void) {
  if (!readOptions(levels))
    memcpy(levels, defaultLevels, OPT_COUNT);
  applyLevels();
}
static void openOptions(void) {
  memcpy(previousLevels, levels, OPT_COUNT);
  settingRow = settingsError = 0;
  settingsOpen = 1;
}
static void setLevel(int amount) {
  int max = levelLimit[settingRow];
  levels[settingRow] = amount < 0 ? 0 : amount > max ? max : amount;
  applyLevels();
  settingsError = 0;
  dirty = 1;
}
static void optionsInput(u32 k) {
  int dir = !!(k & KEY_DOWN) - !!(k & KEY_UP);
  int dx = !!(k & KEY_RIGHT) - !!(k & KEY_LEFT);
  if (k & KEY_B) {
    memcpy(levels, previousLevels, OPT_COUNT);
    applyLevels();
    settingsOpen = 0;
  } else if (k & KEY_A) {
    settingsError = !storeOptions();
    settingsOpen = settingsError;
  } else if (k & KEY_X) {
    memcpy(levels, defaultLevels, OPT_COUNT);
    applyLevels();
    settingsError = 0;
  } else if (dir)
    settingRow = (settingRow + dir + OPT_COUNT) % OPT_COUNT;
  else if (dx)
    setLevel(levels[settingRow] + dx);
  if (k != KEY_TOUCH)
    cue(S_SE_SYS_CLICK, 60, 0);
}
static u32 optionsTouch(int x, int y) {
  if (y >= 187 && y < 216 && x >= 13 && x < 307 && (x - 13) % 100 < 94)
    return x < 107 ? KEY_X : x < 213 ? KEY_B : KEY_A;
  if (y < OPTION_TOP || y >= OPTION_TOP + OPT_COUNT * OPTION_STEP)
    return 0;
  settingRow = (y - OPTION_TOP) / OPTION_STEP;
  if (settingRow == OPT_FONT) {
    if (x >= FONT_LEFT && x < 304)
      setLevel(x >= FONT_SPLIT);
  } else if (x >= 96) {
    int max = levelLimit[settingRow];
    setLevel(((x - 100) * max + 68) / 136);
  }
  return KEY_TOUCH;
}
