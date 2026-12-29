// Fast route test in Azahar. Only the test executable includes the drivers.
// Exercise actual UI entry points, draw sampled stops and skip timed playback.
// The separate real-time cinema pass checks unskipped playback with the DSP.
static void qaLog(const char *name, int a, int b, int c) {
  char text[180];
  int n = snprintf(text, sizeof text,
                   "campaign-%s %d %d %d mode=%d node=%d pc=%d\n", name, a, b,
                   c, mode, world.node, pc);
  svcOutputDebugString(text, n);
}
static void campaignFail(int line) {
  qaLog("failed", line, world.room, device);
  dumpFrame("sdmc:/failure.raw");
  while (aptMainLoop())
    gspWaitForVBlank();
  exit(1);
}
#undef assert
#define assert(expr)                                                           \
  do {                                                                         \
    if (!(expr))                                                               \
      campaignFail(__LINE__);                                                  \
  } while (0)
static int checkedRoom[LEN(episodes)], checkedPuzzle[LEN(filmTargets)],
    checkedCredits[LEN(rolls)], checkedTalk[LEN(nodes)];
static int nRooms, nPuzzles, nCredits, nTalk, checks3D;
static void displayQA(const char *image) {
  render();
  gspWaitForVBlank();
  if (image) {
    gspWaitForVBlank();
    dumpFrame(image);
  }
  assert(mode != MISSING && mode != ERROR);
}
static int nGates, nMaps, nFiles, nMoves;
static void campaignVisit(void) {
  film = -1;
  startFilm = 0;
  // Fast-forward a timed scene to the same final camera and tint as a skip.
  stageTick(1);
  for (int i = 0; i < 2; i++)
    if (fade[i]) {
      fade[i] = 0;
      shade[i] = fadeGoal[i];
    }
  if (mode == PLAY)
    return;
  if (mode == INTERLUDE) {
    assert(!safePoint());
    if (noticeKind == F_System_MoveIcon) {
      assert(touch(moveX, moveY) == KEY_A && touch(0, 0) == KEY_B);
      assert(moveSide >= 0 && moveSide < LEN(moveIcons));
      displayQA(nMoves++ ? NULL : "sdmc:/move.raw");
      return;
    }
    assert(touch(100, 100) == KEY_A);
    if (noticeKind == F_System_KeyWait) {
      nGates++;
      displayQA(NULL);
    } else if (noticeKind == F_Call_MapGetMessage)
      displayQA(nMaps++ ? NULL : "sdmc:/map-notice.raw");
    else if (noticeKind == F_Call_FileGetMessage)
      displayQA(nFiles++ ? NULL : "sdmc:/file-notice.raw");
    else
      assert(0);
  }
  assert(mode != ERROR && mode != MISSING);
  if (mode == CREDITS && !checkedCredits[staffAt]++) {
    nCredits++;
    staffTime = 360;
    button(KEY_A);
    button(KEY_B);
    button(KEY_TOUCH);
    assert(mode == CREDITS && staffTime == 360);
    displayQA(nCredits == 1 ? "sdmc:/staff.raw" : NULL);
    qaLog("credits", staffAt, nCredits, rolls[staffAt].count);
  }
  if (stage == HALL && mode == CHOOSE && question == 3) {
    play();
    assert(doorRecorded && !pendingDoorSave);
    int oldPC = pc, oldChoice = cur;
    button(KEY_X);
    assert(menuOpen);
    button(touch(29, 220));
    assert(saveMenu && !menuOpen);
    button(KEY_B);
    assert(!saveMenu && cur == oldChoice && pc == oldPC);
  }
  if (stage != WORLD)
    return;
  if (mode == TALK && world.node >= 0 && !checkedTalk[world.node]++) {
    beginLine();
    revealed = styled[line].length;
    displayQA(NULL);
    nTalk++;
  }
  if (mode == EXPLORE) {
    int j = 0;
    while (j < LEN(episodes) && episodes[j].id != world.room)
      j++;
    assert(j < LEN(episodes) && nopt > 0);
    if (checkedRoom[j]++)
      return;
    nRooms++;
    displayQA(world.room == EP_A11   ? "sdmc:/entry4.raw"
              : world.room == EP_B11 ? "sdmc:/entry5.raw"
              : nRooms == 3          ? "sdmc:/room3.raw"
                                     : NULL);
    int startView = world.view;
    if (world.room == EP_A11) {
      int cursor = cur, heldNow = world.hand;
      assert(touch(290, 224) == KEY_X && touch(28, 12) == KEY_L &&
             touch(292, 12) == KEY_R);
      button(KEY_ZL);
      assert(menuOpen && systemAvailable(M_FILE));
      displayQA("sdmc:/room-menu.raw");
      button(touch(282, 221));
      assert(menuTool == RECORDS && recordPage == 1);
      displayQA(NULL);
      button(KEY_B);
      assert(systemAvailable(M_MAP));
      button(touch(120, 219));
      assert(menuTool == RECORDS && recordPage == -1);
      displayQA("sdmc:/menu-map.raw");
      button(KEY_B);
      button(KEY_B);
      assert(!menuOpen && !menuTool && mode == EXPLORE &&
             world.view == startView && cur == cursor && world.hand == heldNow);
      u32 probe = worldTouch(205, 148);
      assert(probe == KEY_A);
      worldInput(probe);
      run();
      assert(mode == INTERLUDE && noticeKind == F_System_MoveIcon &&
             world.view == startView);
      assert(touch(205, 148) == KEY_A && touch(5, 5) == KEY_B);
      button(KEY_B);
      assert(mode == EXPLORE && world.view == startView);
    }
    worldInput(KEY_X);
    assert(mode == RECORDS && recordPage == -1 && currentMapView());
    displayQA(world.room == EP_A11   ? "sdmc:/map4.raw"
              : world.room == EP_B11 ? "sdmc:/map5.raw"
                                     : NULL);
    worldInput(KEY_X);
    assert(mode == EXPLORE && world.view == startView);
    if (world.room == EP_A11 || world.room == EP_B11) {
      int oldAngle = currentMapView()->angle;
      for (int pass = 0; pass < 2; pass++) {
        u32 key = worldTouch(pass ? 10 : 307, 115);
        assert(key == KEY_A);
        worldInput(key);
        for (int k = 0; k < 40 && mode == PLAY; k++)
          run();
        assert(mode == EXPLORE);
        if (!pass) {
          assert(world.view != startView && currentMapView() &&
                 currentMapView()->angle != oldAngle);
          displayQA(world.room == EP_A11 ? "sdmc:/right4.raw"
                                         : "sdmc:/right5.raw");
        }
      }
      assert(world.view == startView && currentMapView()->angle == oldAngle);
    }
    worldInput(KEY_R);
    assert(mode == RECORDS && recordPage == 1);
    displayQA(NULL);
    int count = fileCount();
    assert(count >= LEN(handbook));
    for (int i = 0; i < count; i++) {
      assert(fileIndex(i) < LEN(handbook) + LEN(records));
      worldInput(KEY_A);
      assert(recordPage == 2);
      if (i == 0 && world.room == EP_A11)
        displayQA("sdmc:/files4.raw");
      else if (i == 0 && world.room == EP_B11)
        displayQA("sdmc:/files5.raw");
      else if (nRooms == 1 || fileIndex(i) >= LEN(handbook))
        displayQA(NULL);
      worldInput(KEY_B);
      assert(recordPage == 1);
      worldInput(KEY_DOWN);
    }
    assert(fileCursor == 0);
    worldInput(KEY_X);
    assert(recordPage == 0);
    displayQA(world.room == EP_A11   ? "sdmc:/plan.raw"
              : world.room == EP_B11 ? "sdmc:/plan5.raw"
                                     : NULL);
    worldInput(KEY_B);
    assert(mode == EXPLORE);
    qaLog("room", world.room, nRooms, nopt);
  }
  if (mode == MACHINE) {
    for (int j = 0; j < nPuzzles; j++)
      if (device == checkedPuzzle[j])
        return;
    assert(nPuzzles < LEN(checkedPuzzle));
    checkedPuzzle[nPuzzles++] = device;
    if (device == MINI_A51_ANAGRAM) {
      rememberNode();
      assert(known[58]);
      int pos = 0;
      while (pos < 81 && game_DRAW_STARTPNL[pos])
        pos++;
      assert(pos < 81);
      cur = pos;
      enterDigit(4);
      button(touch(281, 26));
      assert(saveMenu && recordTab == TAB_SAVE);
      int slot = recordIndex;
      button(KEY_A);
      if (recordConfirm)
        button(KEY_LEFT), button(KEY_A);
      assert(!saveMenu && recentSlot == slot);
      resetDevice();
      assert(!grid[pos]);
      assert(resumePair(slotPair(slot)) && cur == pos && grid[pos] == 4);
      assert(travelTo(flowSlot(4)) == 1 && mode == CHOOSE);
      assert(travelTo(RETURN_PAIR) == 1 && mode == MACHINE && grid[pos] == 4 &&
             cur == pos);
      assert(resumePair(flowSlot(58)) && mode == MACHINE && !grid[pos]);
      qaLog("grid-record", 1, 1, 1);
    }
    if (device != MINI_A51_ANAGRAM) {
      DeviceKey keys[5];
      int count = deviceKeys(keys);
      assert(count >= 3 && count <= 5 && keys[count - 2].key == KEY_L &&
             keys[count - 1].key == KEY_B);
      for (int i = 0; i < count; i++) {
        assert(worldTouch((i * 320 + 160) / count, 225) == keys[i].key);
        assert(keys[i].text[0] + 256 * keys[i].text[1] < 320 / count);
      }
    }
    const char *path = device == MINI_A41_BOOKSHELF      ? "sdmc:/shelf.raw"
                       : device == MINI_A41_CYLINDERLOCK ? "sdmc:/cylinder.raw"
                       : device == MINI_B31_GEAR         ? "sdmc:/gear.raw"
                       : device == MINI_B12_SLOT         ? "sdmc:/slot.new.raw"
                       : device == MINI_A51_ANAGRAM      ? "sdmc:/sudoku.raw"
                       : device == MINI_C31_PANEL        ? "sdmc:/panel.raw"
                                                         : NULL;
    displayQA(path);
    qaLog("puzzle", world.room, nPuzzles, device);
  }
}
static void pickItem(int key) {
  for (int j = 0; j < nopt; j++) {
    if (roomItems[options[cur]].key == key)
      return;
    worldInput(KEY_RIGHT);
  }
  campaignFail(__LINE__);
}
static int campaignItem(int cmd) {
  int a = cmd < 0 ? -cmd : cmd < 100000 ? cmd - 50000 : (cmd - 100000) / 10000;
  worldInput(KEY_L);
  assert(mode == INVENTORY && nopt > 0);
  pickItem(a);
  if (!checks3D || (cmd >= 50000 && cmd < 100000)) {
    displayQA(!checks3D ? "sdmc:/inventory.raw" : NULL);
    worldInput(KEY_Y);
    assert(previewItem);
    displayQA(!checks3D ? "sdmc:/mesh.raw" : NULL);
    worldInput(KEY_RIGHT);
    worldInput(KEY_X);
    displayQA(NULL);
    checks3D++;
    if (cmd >= 50000 && cmd < 100000) {
      worldInput(KEY_A);
      return mode == PLAY;
    }
    worldInput(KEY_B);
    assert(mode == INVENTORY && !previewItem);
  }
  if (cmd >= 100000) {
    worldInput(KEY_X);
    pickItem((cmd - 100000) % 10000);
  }
  worldInput(KEY_A);
  return !bagError;
}
#include "../tools/replay_driver.h"
static void speechQA(void) {
  resetTitle();
  // Other module checks can load scene layers before the speech probes.
  int previousHits = warmHits, previousMisses = warmMisses;
  stage = WORLD;
  mode = TALK;
  int checked = 0;
  for (int i = WORLD_OP; i < LEN(ops) && checked < 4; i++) {
    if (ops[i].code != 47 || !planSpeech(i) || speechPlan[0].at != i ||
        speechPlan[0].bytes <= 40960)
      continue;
    Clip c = clips[lines[ops[i].value].voice];
    int bytes = c.n * 2;
    u8 *direct = malloc(bytes), *cached = malloc(bytes);
    assert(direct && cached && bankRead(5, c.pos - 0x10000000, direct, bytes));
    pc = i;
    warmStory();
    int hits = warmHits;
    assert(readSamples(cached, c.pos, 0, bytes) &&
           !memcmp(cached, direct, bytes));
    for (int k = 40960; k < bytes; k += 40960)
      warmStory();
    assert(readSamples(cached, c.pos, 0, bytes) &&
           !memcmp(cached, direct, bytes) && warmHits == hits + 1);
    free(direct);
    free(cached);
    mode = EXPLORE;
    warmStory();
    mode = TALK;
    checked++;
  }
  assert(checked == 4);
  qaLog("speech", checked, warmHits - previousHits,
        warmMisses - previousMisses);
}
static void cameraQA(void) {
  int pans = 0, gray = 0, wide = 0;
  resetTitle();
  mode = PLAY;
  stage = WORLD;
  for (int j = 0; j < LEN(cameraImages); j++) {
    const CameraImage *cam = cameraImages + j;
    int out = 0;
    picture = secondary = cam->id;
    beginCamera(3, picture, 0);
    if (cam->color) {
      int horizontal = cam->width > 960;
      int distance = horizontal ? 256 : 192;
      const char *first = horizontal ? "sdmc:/sweep-start.raw" : NULL;
      displayQA(first);
      assert(worldCall(F_BG_Slide, 0, distance, 30, 0, &out) == 1);
      for (int tick = 1; tick <= 30; tick++) {
        stageTick(0);
        assert(direction.camera[0].value >= 0 &&
               direction.camera[0].value <= distance);
        if (tick == 15)
          displayQA(horizontal ? "sdmc:/sweep-middle.raw" : NULL);
      }
      assert(direction.camera[0].value == distance &&
             !direction.camera[1].value);
      displayQA(horizontal ? "sdmc:/sweep-end.raw" : NULL);
      if (horizontal)
        wide++;
      pans++;
    }
    if (cam->gray) {
      assert(worldCall(F_View_MonoIn, 0, 0, 0, 0, &out) == 1);
      displayQA(gray++ ? NULL : "sdmc:/flashback.raw");
      assert(grayCache[0] && !grayCache[1]);
      assert(worldCall(F_View_MonoOut, 0, 0, 0, 0, &out) == 1);
    }
  }
  assert(pans == 6 && wide == 1 && gray == 35);
  qaLog("cameras", pans, wide, gray);
}
// Render the localized ACG clues in all three independent code paths.
static void clueQA(void) {
  const char *names[] = {"sdmc:/cn-photo.raw", "sdmc:/cn-red.raw",
                         "sdmc:/cn-blue.raw"};
  const char *views[] = {"sdmc:/cn-wide.raw", "sdmc:/cn-near.raw",
                         "sdmc:/cn-home.raw", "sdmc:/cn-sink.raw",
                         "sdmc:/cn-bed.raw"};
  assert(LEN(names) == LEN(clueModels) && LEN(views) == LEN(clueDecals));
  for (int i = 0; i < LEN(clueModels); i++) {
    resetTitle();
    stage = 1;
    scene = view = CABIN;
    picture = sceneImage = pictures[CABIN];
    int item = clueModels[i].scene;
    held[items[item]] = 1;
    showItems(0);
    if (item == 8 || item == 6) {
      button(KEY_R);
      assert(mode == TALK && bagOpen);
      revealed = styled[line].length;
    }
    displayQA(names[i]);
    if (item == 8) {
      // Re-inspecting immediately is the dialogue shown in the bug report.
      for (int k = 0; k < 12 && mode == TALK; k++)
        button(KEY_A);
      assert(mode == BAG);
      button(KEY_R);
      assert(mode == TALK && bagOpen);
      revealed = styled[line].length;
      displayQA("sdmc:/cn-red-again.raw");
    }
    if (item == 0) {
      dragging = 1;
      dragX = 100;
      dragY = 100;
      rotateItem(196, 104);
      dragging = 0;
      assert(yaw == 180 && pitch == 0);
      displayQA("sdmc:/cn-back.raw");
    }
  }
  for (int i = 0; i < LEN(clueDecals); i++) {
    resetTitle();
    ClueDecal d = clueDecals[i];
    scene = view = d.scene;
    picture = sceneImage = pictures[view];
    assert(picture >= 0);
    if (d.object < 0) {
      stage = 0;
      mode = PLAY;
      secondary = picture;
      displayQA(views[i]);
      continue;
    }
    stage = 1;
    mode = LOOK;
    int layer = -1;
    for (int j = 0; j < LEN(layers); j++)
      if (layers[j].scene == view && layers[j].obj == d.object)
        layer = j;
    assert(layer >= 0);
    shown[layer] = 1;
    displayQA(views[i]);
    int slot = homeView() == view ? 0 : 1;
    assert(textureMask[slot] & (1u << layer));
    shown[layer] = 0;
    displayQA(i == 3 ? "sdmc:/cn-taken.raw" : NULL);
    assert(!(textureMask[slot] & (1u << layer)));
  }
  for (int i = 0; i < LEN(clueLayers); i++) {
    resetTitle();
    stage = WORLD;
    int id = -1;
    for (int j = 0; j < LEN(roomLayers); j++)
      if (roomLayers[j].pos == clueLayers[i].original)
        id = j;
    assert(id >= 0);
    int v = roomLayers[id].pic;
    world.id = world.room = roomViews[v].id;
    world.home = v;
    world.layers[id] = 1;
    setWorldView(v);
    mode = PLAY;
    displayQA(i ? "sdmc:/cn-desk.raw" : "sdmc:/cn-drawer.raw");
    world.layers[id] = 0;
    displayQA(NULL);
    if (!i) {
      changeItem(CLUE_MEMO, 1);
      worldBag();
      assert(nopt == 1);
      worldInput(KEY_Y);
      displayQA("sdmc:/cn-memo.raw");
    }
  }
  resetTitle();
  qaLog("clues", LEN(clueModels) + 1, LEN(clueIcons),
        LEN(clueDecals) + LEN(clueLayers));
}

// Compare the first ~200 ms of the actual stereo DSP mix against playing
// the destination line on its own. Only keep peaks, never export speech.
enum { VOICE_BINS = 40 };
static void voicePeaksQA(int start, int *peaks) {
  for (int i = 0; i < 15; i++)
    gspWaitForVBlank();
  assert((capture.offset + 32000 - start) % 32000 >= VOICE_BINS * 160);
  for (int i = 0; i < VOICE_BINS; i++) {
    peaks[i] = 0;
    for (int j = 0; j < 160; j++) {
      int x = abs(samples[2 * ((start + 160 * i + j) % 32000)]);
      if (x > peaks[i])
        peaks[i] = x;
    }
  }
}
static int startVoiceQA(int at) {
  resetTitle();
  for (int i = 0; i < 5; i++)
    gspWaitForVBlank();
  assert(at < LEN(ops) && ops[at].code == 47);
  pc = at;
  mode = PLAY;
  run();
  assert(mode == TALK && voice);
  lastNode = currentNode(); // Never save a synthetic checkpoint.
  int pos = capture.offset;
  play();
  return pos;
}
static void silenceQA(void) {
  int peaks[VOICE_BINS];
  voicePeaksQA(capture.offset, peaks);
  for (int i = 5; i < VOICE_BINS; i++)
    assert(!peaks[i]);
}
static void interruptQA(int at, int advances, u32 key) {
  int reference[VOICE_BINS], actual[VOICE_BINS];
  voicePeaksQA(startVoiceQA(at + advances), reference);
  int target = voice;
  startVoiceQA(at);
  int pos = 0;
  for (int i = 0; i < advances; i++) {
    int before = voice;
    button(key == KEY_TOUCH ? touch(160, 120) : key); // Reveal only.
    assert(voice && voice == before && revealed == styled[line].length);
    for (int j = 0; j < (i ? 2 : 13); j++)
      gspWaitForVBlank();
    assert(wave.status == NDSP_WBUF_PLAYING);
    pos = capture.offset;
    button(key == KEY_TOUCH ? touch(160, 120) : key);
    assert(mode == TALK && voice != before);
  }
  assert(voice == target);
  voicePeaksQA(pos, actual);
  // Allow a few DSP ticks of scheduling jitter and ignore the outgoing tick.
  int best = 0x7fffffff, total = 0;
  for (int i = 6; i < VOICE_BINS - 5; i++)
    total += reference[i];
  for (int shift = -5; shift <= 5; shift++) {
    int diff = 0;
    for (int i = 6; i < VOICE_BINS - 5; i++)
      diff += abs(reference[i] - actual[i + shift]);
    if (diff < best)
      best = diff;
  }
  qaLog("voice-switch", target, best, total);
  assert(total > 1000 && best < total / 20);
  resetTitle();
  silenceQA();
}
static void liveVolumeQA(void) {
  startVoiceQA(366);
  int peaks[VOICE_BINS], peak = 0;
  voicePeaksQA(capture.offset, peaks);
  for (int i = 0; i < VOICE_BINS; i++)
    if (peaks[i] > peak)
      peak = peaks[i];
  assert(peak > 1000);
  button(KEY_DOWN);
  button(touch(195, 173));
  assert(settingsOpen);
  button(touch(100, 47));
  assert(levels[OPT_VOICE] == 0);
  unsigned start = ndspChnGetSamplePos(0);
  silenceQA();
  button(touch(236, 47));
  assert(levels[OPT_VOICE] == 15);
  voicePeaksQA(capture.offset, peaks);
  peak = 0;
  for (int i = 0; i < VOICE_BINS; i++)
    if (peaks[i] > peak)
      peak = peaks[i];
  assert(peak > 1000 && ndspChnGetSamplePos(0) > start);
  button(KEY_B);
  assert(!settingsOpen && levels[OPT_VOICE] == 10);
  qaLog("live-mix", start, ndspChnGetSamplePos(0), peak);
  resetTitle();
}
static void menuQA(void) {
  resetTitle();
  displayQA("sdmc:/main-menu.raw");
  button(touch(164, 113));
  assert(saveMenu && mode == TITLE && recordTab != TAB_SAVE);
  button(touch(30, 13));
  assert(recordTab != TAB_SAVE);
  button(touch(122, 13));
  displayQA("sdmc:/records-menu.raw");
  button(KEY_B);
  button(touch(164, 151));
  assert(chart);
  int initialNode = chartCursor;
  int cx = nodes[initialNode].x * 5 / 4,
      cy = 40 + 35 * (nodes[initialNode].y - chartStart());
  assert(touch(cx, cy) == KEY_TOUCH && chartCursor == initialNode);
  button(initialNode == 0 ? KEY_DOWN : KEY_UP);
  assert(chartCursor != initialNode);
  button(touch(160, 12));
  assert(chartCursor == initialNode);
  button(touch(258, 229));
  assert(!chart && mode == TITLE);
  button(touch(154, 190));
  assert(settingsOpen);
  button(KEY_X);
  button(KEY_RIGHT);
  button(KEY_DOWN);
  button(KEY_LEFT);
  button(touch(236, 146));
  button(touch(255, 171));
  assert(levels[OPT_FONT] == 1 && textCell == 15);
  assert(levels[0] == 11 && levels[1] == 9 && levels[OPT_TEXT] == 3);
  displayQA("sdmc:/options.raw");
  button(KEY_A);
  assert(!settingsOpen);
  memset(levels, 0, sizeof levels);
  loadOptions();
  assert(levels[OPT_FONT] == 1 && textCell == 15);
  assert(levels[0] == 11 && levels[1] == 9 && levels[OPT_TEXT] == 3);
  button(KEY_A);
  assert(settingsOpen);
  button(KEY_X);
  assert(textCell == 16);
  button(KEY_B);
  assert(textCell == 15);
  assert(levels[0] == 11 && levels[1] == 9);
  button(KEY_A);
  button(KEY_X);
  button(KEY_A);
  assert(!memcmp(defaultLevels, levels, OPT_COUNT));
  startVoiceQA(366);
  picture = secondary = pictures[CABIN];
  int savedPc = pc, savedLine = line, savedCursor = cur;
  button(KEY_A);
  button(touch(20, 222));
  assert(menuOpen && !systemAvailable(M_FILE));
  displayQA("sdmc:/story-menu.raw");
  button(touch(270, 219));
  assert(!menuTool && menuOpen);
  button(touch(200, 174));
  assert(settingsOpen);
  button(KEY_B);
  button(touch(279, 175));
  assert(homePrompt && homeChoice);
  button(KEY_A);
  assert(menuOpen && !homePrompt);
  button(touch(120, 170));
  assert(chart);
  button(KEY_B);
  button(KEY_DOWN);
  button(touch(37, 173));
  assert(historyPage);
  button(KEY_B);
  var[BOOK_FLAG] = 1;
  button(KEY_DOWN);
  button(touch(267, 219));
  assert(menuTool == RECORDS);
  button(KEY_A);
  button(KEY_B);
  button(KEY_B);
  assert(menuOpen && !menuTool);
  button(touch(189, 219));
  assert(menuTool == CALC);
  button(KEY_B);
  button(KEY_B);
  assert(!menuOpen && !menuTool && mode == TALK && pc == savedPc &&
         line == savedLine && cur == savedCursor);
  button(KEY_DOWN);
  button(touch(30, 221));
  assert(saveMenu && recordTab == TAB_SAVE);
  button(touch(25, 15));
  while (rowBase() != 0)
    button(KEY_LEFT);
  button(touch(76, 50));
  if (recordConfirm)
    button(touch(76, 142));
  assert(!saveMenu && saveNotice == 61 && recentSlot == 0);
  button(KEY_START);
  while (rowBase() != 0)
    button(KEY_LEFT);
  button(touch(76, 50));
  assert(recordConfirm && cancelRecord);
  displayQA("sdmc:/overwrite-menu.raw");
  button(KEY_A);
  assert(!recordConfirm && saveMenu);
  button(KEY_LEFT);
  assert(rowBase() == 8);
  button(touch(70, 184));
  if (recordConfirm)
    button(touch(76, 142));
  assert(!saveMenu && recentSlot == 11);
  var[BOOK_FLAG] = 0;
  button(KEY_START);
  button(KEY_R);
  assert(recordTab == TAB_READ && recordIndex == 11);
  button(KEY_A);
  button(KEY_LEFT);
  button(KEY_A);
  assert(!saveMenu && var[BOOK_FLAG] && catalog[RETURN_SLOT].valid);
  button(KEY_START);
  button(KEY_L);
  assert(recordTab == TAB_SPECIAL);
  displayQA("sdmc:/return-menu.raw");
  button(touch(92, 50));
  button(touch(57, 145));
  assert(!var[BOOK_FLAG] && !saveMenu);
  button(KEY_START);
  button(KEY_L);
  button(touch(92, 50));
  button(touch(57, 145));
  assert(var[BOOK_FLAG] && !saveMenu);
  button(KEY_DOWN);
  button(touch(280, 169));
  button(KEY_LEFT);
  button(KEY_A);
  assert(mode == TITLE && !menuOpen && !homePrompt &&
         recentSlot >= MANUAL_COUNT && titleRow == T_LOAD);
  displayQA("sdmc:/continue-menu.raw");
  button(KEY_A);
  assert(mode == TALK && savedPc == pc && savedLine == line && var[BOOK_FLAG]);
  resetTitle();
  button(touch(154, 112));
  assert(recordTab == TAB_AUTO && recordIndex == recentSlot);
  displayQA("sdmc:/auto-menu.raw");
  button(KEY_A);
  assert(mode == TALK && savedPc == pc && var[BOOK_FLAG]);
  resetTitle();
  button(touch(156, 33));
  assert(mode != TITLE && stage == 0);
  film = -1;
  startFilm = 0;
  resetTitle();
  qaLog("menus", 1, 1, 1);
}
static void campaignQA(void) {
  assert(audio);
  // Fixed sets of consecutive message opcodes in the imported ACG scripts.
  interruptQA(366, 1, KEY_A);      // Wake-up dialogue.
  interruptQA(2612, 2, KEY_TOUCH); // Rapid triple in the cabin.
  interruptQA(34250, 1, KEY_B);    // External speech bank.
  startVoiceQA(10991);             // Spoken line to silent narration.
  button(KEY_A);
  for (int i = 0; i < 10; i++)
    gspWaitForVBlank();
  assert(wave.status == NDSP_WBUF_PLAYING);
  button(KEY_A);
  assert(mode == TALK && !voice && lines[line].novel == 1);
  silenceQA();
  qaLog("voice-cut", line, voice, wave.status);
  resetTitle();
  liveVolumeQA();
  startVoiceQA(366);
  int oldPc = pc, oldLine = line, oldVoice = voice;
  button(KEY_UP);
  assert(historyPage == 1 && reviewVoice() == oldVoice);
  button(touch(255, 15));
  for (int i = 0; i < 9; i++)
    gspWaitForVBlank();
  assert(reviewAudio && wave.status == NDSP_WBUF_PLAYING);
  button(KEY_Y);
  assert(!reviewAudio);
  silenceQA();
  button(KEY_Y);
  assert(reviewAudio);
  button(KEY_B);
  assert(!reviewAudio && !historyPage && pc == oldPc && line == oldLine &&
         voice == oldVoice);
  silenceQA();
  qaLog("voice-review", 1, 1, 1);
  resetTitle();
  int hadAudio = audio;
  audio = 0;
  assert(worldReady && banks[6] && banks[7]);
  menuQA();
  clueQA();
  speechQA();
  cameraQA();
  memset(known, 0, sizeof known);
  memset(earned, 0, sizeof earned);
  verifySave = 1;
  const int routes[][5] = {{0, 0, 0, 1, EP_PREA}, {1, 1, 2, 0, EP_PREB},
                           {0, 0, 0, 1, EP_AED3}, {0, 1, 0, 0, EP_ABAD},
                           {0, 0, 2, 0, EP_BBAD}, {1, 2, 1, 0, EP_CED1}};
  for (int i = 0; i < LEN(routes); i++) {
    resetTitle();
    var[BOOK_FLAG] = var[PASS] =
        1; // This driver begins at the hall after the cabin.
    const int *p = routes[i];
    int end = completeRoute(p[0], p[1], p[2], p[3]);
    assert(end == p[4]);
    displayQA(NULL);
    qaLog("ending", i + 1, end, endingIndex());
  }
  qaLog("moves", nMoves, 0, 0);
  assert(nMoves > 0);
  qaLog("waits", nGates, nMaps, nFiles);
  assert(nGates == 6 && nMaps > 0 && nFiles > 0);
  qaLog("summary", nRooms, nPuzzles, nCredits);
  assert(nRooms == 15 && nPuzzles == 30 && nCredits == 3);
  for (int i = 0; i < LEN(earned); i++)
    assert(earned[i]);
  resetTitle();
  assert(catalog[0].valid && catalog[DOOR_SLOT].valid);
  button(touch(90, 112));
  button(touch(270, 10));
  button(touch(80, 91));
  assert(mode == CHOOSE && stage == HALL && question == 3);
  qaLog("menu-door", pc, question, doorRecorded);
  audio = hadAudio;
  resetTitle();
  displayQA(NULL);
  qaLog("passed", checks3D, nTalk, LEN(routes));
  dumpFrame("sdmc:/campaign-finish.raw");
}
