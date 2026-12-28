// Script real inputs at viewing speed. The recording profile has its own
// save namespace and never writes to the normal player slots.
static u32 captureAction(void) {
  static int phase, savedLine, savedPc, previousLine = -1, previousOffset;
  static int lastMode = -1, lastScene, lastMap;
  static u64 due, pageStart, ready;
  u64 now = osGetTime();
  if (stageFail || turn || film >= 0 || panStart >= 0 || mode == PLAY) {
    lastMode = -1;
    return 0;
  }
  if (mode == ERROR || mode == MISSING)
    goto failed;
  // Start the pause on arrival. A pan or movie must not consume it.
  if (lastMode != mode || lastScene != scene || lastMap != mapOpen) {
    lastMode = mode;
    lastScene = scene;
    lastMap = mapOpen;
    if (!phase && mode != TITLE && mode != TALK) {
      due = now + (mode == GUIDE || mode == FILE_MESSAGE_WAIT ? 3000 : 1850);
      timing('U', mode, scene, mapOpen, indexStep);
    }
  }
  if (now < due)
    return 0;
  if (phase) {
    due = now + 2100;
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
      due = now + 4000;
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
      due = now + 5000;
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
      ready = 0;
      if (line == STAIRS_LINE)
        note("capture-escaped");
      if (line == STAIRS_LINE + 29)
        note("capture-group");
    }
    int dwell = 800 + 60 * (styled[line].length - offset);
    if (dwell > 4400)
      dwell = 4400;
    if (revealed < styled[line].length ||
        (audio && voice && wave.status != NDSP_WBUF_DONE) || fade[0] || fade[1]) {
      ready = 0;
      return 0;
    }
    if (!ready)
      ready = now;
    if (now < pageStart + dwell || now < pageStart + 1350 || now < ready + 420)
      return 0;
    previousLine = -1;
    if (stage == STAIRS && line >= STAIRS_LINE + 165 && safePoint()) {
      savedLine = line;
      savedPc = pc;
      phase = 1;
      due = now + 2300;
      note("capture-save-menu");
      return KEY_START;
    }
    return KEY_A;
  }
  previousLine = -1;
  due = now + (mode == DIAL ? 570 : mode == CARD ? 1100
            : mode == DOCUMENT ? 3200 : mode == CALC ? 1250 : 1350);
  timing('K', mode, scene, mapOpen, indexStep);
  if (mode == LOOK && !indexStep && !mapOpen)
    note("capture-room");
  return testInput();
failed:
  timing('!', phase, chartCursor, saveMenu, saveNotice);
  note("capture-failed");
  stageFail = 1;
  return 0;
}

// Show the touch ring on the control being pressed, before changing screens.
static u32 captureInput(void) {
  static u32 pending;
  if (tapFrames) {
    dirty = 1;
    if (--tapFrames)
      return 0;
    return pending;
  }
  u32 key = captureAction();
  if (!tapFrames)
    return key;
  pending = key;
  dirty = 1;
  return 0;
}
