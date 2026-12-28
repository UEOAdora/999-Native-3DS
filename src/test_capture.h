// Script real inputs at viewing speed. The recording profile has its own
// save namespace and never writes to the normal player slots.
static u32 captureInput(void) {
  static int phase, savedLine, savedPc, previousLine = -1, previousOffset;
  static u64 due, pageStart;
  u64 now = osGetTime();
  if (tapFrames) {
    tapFrames--;
    if (film < 0 && panStart < 0)
      dirty = 1;
  }
  if (stageFail || turn || film >= 0 || panStart >= 0 || mode == PLAY)
    return 0;
  if (mode == ERROR || mode == MISSING)
    goto failed;
  if (now < due)
    return 0;
  if (phase) {
    due = now + 1350;
    switch (phase++) {
    case 1:
      if (!saveMenu || recordTab != TAB_SAVE)
        goto failed;
      return touch(80, 55);
    case 2:
      if (recordConfirm) {
        phase--;
        return touch(86, 145);
      }
      if (saveMenu || saveNotice != 61 || !catalog[0].valid)
        goto failed;
      note("capture-saved");
      return KEY_SELECT;
    case 3:
      if (!chart || chartCursor != 2 || !known[1])
        goto failed;
      return KEY_UP;
    case 4:
      if (chartCursor != 1)
        goto failed;
      return KEY_A;
    case 5:
      if (!confirming)
        goto failed;
      due = now + 3100;
      return KEY_A;
    case 6:
      if (chart || currentNode() != 1 || !safePoint())
        goto failed;
      note("capture-jumped");
      return KEY_START;
    case 7:
      if (!saveMenu)
        goto failed;
      return touch(115, 16);
    case 8:
      if (recordTab != TAB_READ)
        goto failed;
      return touch(80, 55);
    case 9:
      if (!recordConfirm)
        goto failed;
      due = now + 4500;
      return touch(86, 145);
    case 10:
      if (saveMenu || stage != STAIRS || mode != TALK ||
          pc != savedPc || line != savedLine || !var[PASS])
        goto failed;
      note("capture-loaded");
      timing('Z', ndspGetDroppedFrames(), musicUnderruns, var[PASS], indexStep);
      note("capture-complete");
      stageFail = 1;
      return 0;
    }
  }
  if (mode == TITLE) {
    if (frameNo < 160)
      return 0;
    note("capture-start");
    return touch(150, 33);
  }
  if (mode == TALK) {
    if (previousLine != line || previousOffset != offset) {
      previousLine = line;
      previousOffset = offset;
      pageStart = now;
      if (line == STAIRS_LINE)
        note("capture-escaped");
      if (line == STAIRS_LINE + 29)
        note("capture-group");
    }
    int dwell = 470 + 55 * (styled[line].length - offset);
    if (dwell > 3400)
      dwell = 3400;
    if (now < pageStart + dwell || revealed < styled[line].length ||
        (audio && voice && wave.status != NDSP_WBUF_DONE) || fade[0] || fade[1])
      return 0;
    previousLine = -1;
    if (stage == STAIRS && line >= STAIRS_LINE + 165 && safePoint()) {
      savedLine = line;
      savedPc = pc;
      phase = 1;
      due = now + 1800;
      note("capture-save-menu");
      return KEY_START;
    }
    return KEY_A;
  }
  previousLine = -1;
  due = now + (mode == DIAL ? 245 : mode == CARD ? 550
                              : mode == GUIDE ? 1900 : 790);
  if (mode == LOOK && !indexStep && !mapOpen)
    note("capture-room");
  return testInput();
failed:
  timing('!', phase, chartCursor, saveMenu, saveNotice);
  note("capture-failed");
  stageFail = 1;
  return 0;
}
