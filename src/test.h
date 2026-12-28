static int route[] = {15,  52,  55,  60,  23,  45,  122, 115, -1,  -2,  119,
                      49,  24,  74,  73,  72,  34,  62,  65,  33,  80,  81,
                      79,  37,  39,  84,  86,  92,  100, 0,   92,  94,  93,
                      88,  45,  118, 126, 128, 127, 119, 44,  103, 111, 0,
                      103, 104, 105, 49,  34,  61,  66,  66,  0,   70,  62};
static int indexStep, waitAudio, stageFail;
static ndspWaveBuf capture;
static s16 samples[64000];
#ifdef FULL_RUN
// Measure the final DSP mix, after resampling and channel volume, without
// saving audio. One 160-sample bin is ~4.9 ms. Bin 23 is the clock harmonic.
static void monitorMix(void) {
  static int readPos, played, peak, clipped;
  static u64 next;
  if (!audio)
    return;
  const int writePos = capture.offset;
  while ((writePos + 32000 - readPos) % 32000 >= 160) {
    float a = 0, b = 0;
    int clock = film == 0 && clockFrame() >= 195 && clockFrame() <= 400;
    for (int j = 0; j < 160; j++) {
      int sample = samples[(readPos + j) * 2];
      if (abs(sample) > peak)
        peak = abs(sample);
      if (sample <= -32768 || sample == 32767)
        clipped++;
      if (clock) {
        float v = sample + 1.2381879f * a - b;
        b = a;
        a = v;
      }
    }
    if (clock) {
      int power = (int)((a * a + b * b - 1.2381879f * a * b) / 25600);
      if (power > 2500)
        timing('P', played, power, filmFrame, writePos);
    }
    readPos = (readPos + 160) % 32000;
    played += 160;
  }
  if (osGetTime() >= next) {
    next = osGetTime() + 1000;
    timing('A', played, peak, clipped, writePos);
    peak = clipped = 0;
  }
}
#endif
static void dumpFrame(const char *path) {
#ifdef FULL_RUN
  (void)path;
  return;
#endif
  C3D_FrameSync();
  u8 *f1 = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
  u8 *f2 = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
  render();
  C3D_FrameSync();
  gspWaitForVBlank();
  static const char hex[] = "0123456789ABCDEF";
  for (int y = 0; y < 480; y++)
    for (int x = 0; x < (y < 240 ? 400 : 320); x += 80) {
      char row[410];
      int n = snprintf(row, sizeof row, "PIX %s %d %d ", path, y, x);
      for (int i = 0; i < 80; i++) {
        const u8 *c = (y < 240 ? f1 : f2) + 3 * ((x + i) * 240 + 239 - y % 240);
        unsigned a = RGB8_to_565(c[2], c[1], c[0]);
        for (int j = 12; j >= 0; j -= 4)
          row[n++] = hex[(a >> j) & 15];
      }
      row[n++] = '\n';
      svcOutputDebugString(row, n);
    }
}
#ifdef WORLD_RUN
#include "test_world.h"
#endif
#ifdef REPLAY_RUN
// Host routes produce actual saves through writePair in a dedicated QA
// namespace. Visit each through the in-game chart and allow both screens to
// render.
static u32 replayInput(void) {
  static int node = 0, phase, wait, rooms, spokenPages;
  if (stageFail || frameNo < 3)
    return 0;
  if (wait) {
    --wait;
    return 0;
  }
  if (phase == 0) {
    if (!known[node])
      return routeFailure("missing checkpoint", node);
    button(KEY_SELECT);
    if (!chart)
      return routeFailure("select", node);
    chartCursor = node;
    dirty = 1;
    phase = 1;
    return 0;
  }
  if (phase == 1) {
    phase = 2;
    if (!node)
      dumpFrame("sdmc:/flow-menu.raw");
    return node % 2 ? KEY_A : touch(83, 225);
  }
  if (phase == 2) {
    if (!confirming)
      return routeFailure("confirm", node);
    phase = 3;
    wait = 5;
    return node % 2 ? KEY_A : touch(83, 225);
  }
  if (chart || !known[node] || currentNode() != node || !safePoint())
    return routeFailure("load", node);
  if (mode == EXPLORE) {
    if (!nopt)
      return routeFailure("room actions", node);
    int expected = 0;
    for (int i = 0; i < LEN(records); i++)
      expected += !!world.v[recordFlags[i]];
    int savedView = world.view, held = world.hand;
    button(KEY_R);
    if (mode != RECORDS || recordPage != 1 ||
        fileCount() != expected + LEN(handbook))
      return routeFailure("restored files", node);
    for (int i = 0; i < expected; i++) {
      int file = fileIndex(i) - LEN(handbook);
      if ((unsigned)file >= LEN(records) || !world.v[recordFlags[file]])
        return routeFailure("unexpected file", node);
    }
    button(KEY_X);
    button(KEY_B);
    if (mode != EXPLORE || !nopt || world.view != savedView ||
        world.hand != held)
      return routeFailure("restored room", node);
    rooms++;
  }
  if (mode == TALK && voice) {
    if (!audio || !wave.nsamples || wave.nsamples != clips[voice].n)
      return routeFailure("speech", node);
    spokenPages++;
  }
  char msg[100];
  int n = snprintf(
      msg, sizeof msg,
      "replay-ok node=%d mode=%d room=%d pc=%d voice=%d rooms=%d spoken=%d\n",
      node, mode, world.room, pc, voice, rooms, spokenPages);
  svcOutputDebugString(msg, n);
  if (++node == LEN(nodes)) {
    if (rooms != 15)
      return routeFailure("room count", rooms);
    note("checkpoint-replay-ok");
    note("complete");
    stageFail = 1;
    resetTitle();
    // A regular frame dump also flushes the last block of event diagnostics.
    dumpFrame("sdmc:/replay-final.raw");
    return 0;
  }
  phase = 0;
  return 0;
}
#endif
static u32 testInput(void) {
#ifdef FACE_RUN
  if (mode == TALK && stage == STAIRS) {
    static int last = -1, until, finished;
    int n = line - STAIRS_LINE;
    if (n != last) {
      last = n;
      until = frameNo;
      if (n == 43 || n == 49 || n == 56 || n == 61 || n == 66 || n == 74 ||
          n == 91 || n == 102 || n == 119 || n == 154) {
        timing('Q', n, cast[0].pose, cast[1].pose, frameNo);
        until += 100;
      }
    }
    if (n >= 165) {
      if (!finished++)
        note("faces-complete");
      return 0;
    }
    return frameNo >= until ? KEY_A : 0;
  }
#endif
#ifdef CAMPAIGN_RUN
  return 0;
#endif
#ifdef REPLAY_RUN
  return replayInput();
#endif
#ifdef WORLD_RUN
#ifdef RESUME_DOOR_TEST
  if (mode == TITLE && !stageFail && frameNo >= 3) {
    if (!resumePair(DOOR_PAIR))
      return routeFailure("door", 0);
#ifdef ALT_ROUTE
    cur = 1;
#else
    cur = 0;
#endif
    note("world-from-door");
    return KEY_A;
  }
  if ((stage == A11B || stage == B11B) && !stageFail)
    return mode == TALK ? KEY_A : 0;
#endif
  if (stage == WORLD && !stageFail)
    return testWorldInput();
#endif
  if (frameNo < 3)
    return 0;
#ifdef CINEMA_RUN
  static int next, presses[3];
  if (film >= 0 && mode == PLAY) {
    // Repeated raw input, including the last frame. A regression must
    // shorten a clip or leave a non-zero skip flag in the trace.
    static const u32 keys[] = {KEY_A, KEY_TOUCH, KEY_B};
    int which = frameNo % LEN(keys);
    presses[which]++;
    return keys[which];
  }
  if (mode == TITLE && !stageFail) {
    if (!nativeVideo) {
      note("movie-cache-missing");
      stageFail = 1;
      return 0;
    }
#ifdef STORY_CINEMA_RUN
    if (!banks[6]) {
      note("no-movie-bank");
      stageFail = 1;
      return 0;
    }
    if (next == LEN(filmTargets)) {
#else
    if (next == BASE_FILMS) {
#endif
      timing('K', presses[0], presses[1], presses[2], next);
      timing('Z', ndspGetDroppedFrames(), musicUnderruns, 0, 0);
      note("complete");
      stageFail = 1;
      return 0;
    }
    mode = PLAY;
#ifdef STORY_CINEMA_RUN
    stage = WORLD;
    Choice pair = filmTargets[next++];
    lowerMovie = !!(pair.fn & 2);
    movie(pair.scene == SEEK_ALIAS ? -1 : pair.scene);
    if (film < 0) {
      note("missing-film");
      stageFail = 1;
      mode = TITLE;
      return 0;
    }
    timing('T', next, film, lowerMovie, filmCount);
#else
    movie(filmAt(next++).id);
#endif
    dirty = 1;
    return 0;
  }
#endif
#ifdef JOURNEY_RUN
  // Same transitions and movie timing as the regular player. Only the reading
  // interval is shortened after the first spoken line.
  if (mode == EXPLORE && !stageFail) {
    int id = currentNode(), room = world.room, v = world.view;
    button(KEY_SELECT);
    if (!chart || !known[4] || !known[id]) {
      note("journey-chart-fail");
      stageFail = 1;
      return 0;
    }
    chartCursor = 4;
    button(KEY_A);
    button(KEY_A);
    if (chart || mode != CHOOSE || stage != HALL || question != 3) {
      note("journey-choice-fail");
      stageFail = 1;
      return 0;
    }
    button(KEY_START);
    button(KEY_L);
    button(touch(80, 56));
    button(touch(80, 142));
    if (mode != EXPLORE || world.room != room || world.view != v ||
        currentNode() != id || !var[PASS]) {
      note("journey-return-fail");
      stageFail = 1;
      return 0;
    }
    note("journey-return-ok");
    timing('Z', ndspGetDroppedFrames(), musicUnderruns, var[PASS], indexStep);
    note("complete");
    stageFail = 1;
    return 0;
  }
#endif
  if (frameNo == 3)
    dumpFrame("sdmc:/title.raw");
  if (stageFail) {
    if (stageFail++ < 180)
      note("end");
    return 0;
  }
  if (mode == PLAY) {
    static int sampled;
    if (!sampled && film == 0 && clockFrame() >= 249) {
      sampled = 1;
      if (channel(-1) && ndspChnGetSamplePos(2) > 0)
        note("movie-audio");
      dumpFrame("sdmc:/intro.raw");
    }
    static int lastFilm = -1;
    if (film >= 0 && film != lastFilm) {
      lastFilm = film;
      note("movie");
      if (film == 1)
        dumpFrame("sdmc:/water.raw");
    }
    return 0;
  }
  if (mode == GUIDE) {
#ifdef FULL_RUN
    static u64 guideEnd;
    if (!guideEnd)
      guideEnd = osGetTime() + 1400;
    if (osGetTime() < guideEnd)
      return 0;
#endif
    dumpFrame("sdmc:/guide-map.raw");
    return touch(166, 214);
  }
  if (mode == TITLE) {
#ifdef HALL_RUN
    startHall();
    run();
    play();
    dirty = 1;
    return 0;
#elif defined(STAIRS_RUN)
    startStairs();
    run();
    play();
    dirty = 1;
    return 0;
#else
    return touch(150, 33);
#endif
  }
  if (mode == CHOOSE) {
    static unsigned checked;
#ifdef ALT_ROUTE
    const int answers[] = {1, 2, 0, 1};
#else
    const int answers[] = {2, 0, 2, 0};
#endif
    int pick = answers[question];
    if (!(checked & (1u << question))) {
      checked |= 1u << question;
      note("question");
      if (question == 0)
        dumpFrame("sdmc:/partners.raw");
      if (question == 1)
        dumpFrame("sdmc:/rule.raw");
      if (question == 2)
        dumpFrame("sdmc:/root.raw");
      if (question == 3) {
        dumpFrame("sdmc:/door.raw");
        int saved = pc, root = hallVar[DIGITAL_ROOT];
        hallVar[DIGITAL_ROOT] = !root;
        if (!resumePair(DOOR_PAIR) || mode != CHOOSE || pc != saved ||
            question != 3 || hallVar[DIGITAL_ROOT] != root) {
          stageFail = 1;
          note("checkpoint-failed");
          return 0;
        }
        note("checkpoint-ok");
        button(touch(30, 225));
        if (!menuOpen) {
          note("menu-touch-failed");
          stageFail = 1;
          return 0;
        }
        button(touch(30, 219));
        if (!saveMenu || menuOpen) {
          note("menu-touch-failed");
          stageFail = 1;
          return 0;
        }
        while (rowBase() != 0)
          button(KEY_LEFT);
        button(touch(70, 55));
        if (recordConfirm)
          button(touch(76, 142));
        int ok = saveNotice == 61;
        hallVar[DIGITAL_ROOT] = !root;
        if (!ok || !resumeGame() || mode != CHOOSE || pc != saved ||
            question != 3 || hallVar[DIGITAL_ROOT] != root ||
            root != (answers[2] == 2)) {
          stageFail = 1;
          note("hall-save-failed");
        } else
          note("hall-save-ok");
        return 0;
      }
    }
    if (question & 1)
      return touch(150, questionTop() + questionStep * pick + 12);
    return cur == pick ? KEY_A : KEY_DOWN;
  }
  if (mode == TALK) {
#ifdef FULL_RUN
    static int lastLine = -1;
    if (lastLine != line) {
      lastLine = line;
      timing('T', line, voice, voice && audio ? ndspChnGetSamplePos(0) : 0, 0);
    }
#ifdef JOURNEY_RUN
    if (line != 89 && revealed < styled[line].length)
      return KEY_A;
    if (line == 89)
#endif
      if ((line == BELL_LINE && osGetTime() < nextGlyph + 100000 / 60) ||
          revealed < styled[line].length ||
          (audio && voice && wave.status != NDSP_WBUF_DONE) || fade[0] ||
          fade[1])
        return 0;
#else
    if (line != 89 && revealed < styled[line].length)
      return KEY_A;
#endif
    if (stage >= A11B) {
      int n = line - (stage == A11B ? A11B_LINE : B11B_LINE);
      if (!n)
        note(stage == A11B ? "entered-a11b" : "entered-b11b");
      static int checkedBranch;
      if (!checkedBranch && n >= 10 && voice) {
        checkedBranch = 1;
        int saved = pc, path = stage, pass = var[PASS];
        int ok = writeSave();
        hallVar[ROUTE_A] = hallVar[ROUTE_B] = 0;
        if (!ok || !resumeGame() || pc != saved || stage != path ||
            var[PASS] != pass || !hallVar[path == A11B ? ROUTE_A : ROUTE_B]) {
          stageFail = 1;
          note("branch-save-failed");
        } else
          note("branch-save-ok");
        return 0;
      }
      if (n == 18)
        dumpFrame("sdmc:/branch-start.raw");
      if (n == (stage == A11B ? 176 : 107))
        dumpFrame("sdmc:/branch.raw");
      return KEY_A;
    }
    if (stage == HALL) {
      int n = line - HALL_LINE;
      if (n == 0)
        note("entered-hall");
      if (n == 17)
        dumpFrame("sdmc:/corners.raw");
      if (n == 90)
        dumpFrame("sdmc:/duo.raw");
      if (n == 351)
        dumpFrame("sdmc:/stacked.raw");
      if (n == 397 || n == 402 || n == 407 || n == 528 || n == 537 ||
          n == 543 || n == 806 || n == 807 || n == 808 || n == 814)
        note("answer-branch");
      if (n == 169 || n == 332 || n == 520 || n == 700)
        note("hall-progress");
      timing('N', line, voice, wave.status, 0);
      return KEY_A;
    }
    if (stage == STAIRS) {
      if (line == STAIRS_LINE)
        note("entered-stairs");
      if (line == STAIRS_LINE + 1)
        dumpFrame("sdmc:/hallway.raw");
      static int together;
      if (line == STAIRS_LINE + 61 && !together++)
        dumpFrame("sdmc:/together.raw");
      if (line == STAIRS_LINE + 102)
        dumpFrame("sdmc:/closeup.raw");
      static int checked;
      if (!checked && cast[0].pose && cast[1].pose && voice) {
        checked = 1;
        int saved = line, a = cast[0].pose, b = cast[1].pose;
        int ok = writeSave();
        if (ok) {
          cast[0].pose = cast[1].pose = 0;
          line = 0;
          ok = resumeGame() && line == saved && cast[0].pose == a &&
               cast[1].pose == b;
        }
        note(ok ? "stairs-save-ok" : "stairs-save-failed");
        if (!ok)
          stageFail = 1;
        return 0;
      }
      timing('N', line, voice, wave.status, 0);
      return KEY_A;
    }
    if (line == FIRST_ROOM_LINE + 81) {
      static int taught;
      if (!taught++)
        dumpFrame("sdmc:/tutorial.raw");
    }
    if (fn == 1 && indexStep == 10 && line > 246 && line < 250) {
      static int done;
      if (!done++) {
        dumpFrame("sdmc:/clue.raw");
      }
    }
#ifndef FULL_RUN
    if (line == 89 && waitAudio < 85) {
      if (waitAudio == 15) {
        note("wave");
        dumpFrame("sdmc:/voice.raw");
      }
      if (waitAudio == 78) {
        int peak = 0;
        for (int i = 0; i < 64000; i++)
          if (samples[i] > peak)
            peak = samples[i];
        char msg[72];
        snprintf(msg, sizeof msg, "peak=%d pos=%u dspFrames=%u", peak,
                 ndspChnGetSamplePos(0), ndspGetFrameCount());
        note(msg);
      }
      waitAudio++;
      return 0;
    }
#endif
    if (bagOpen && pickup && indexStep == 2) {
      static int inspected;
      if (!inspected++) {
        dumpFrame("sdmc:/inspect.raw");
        note("inspect-on-pickup");
      }
    }
    if (line == 90) {
      static int menus;
      switch (menus++) {
      case 0:
        return touch(20, 230);
      case 1:
        dumpFrame("sdmc:/menu.raw");
        return touch(144, 66);
      case 2:
        return KEY_UP;
      case 3:
        dumpFrame("sdmc:/history.raw");
        return KEY_B;
      }
    }
    timing('N', line, voice, wave.status, 0);
    return KEY_A;
  }
  if (mode == CLEAR) {
    if (stage >= A11B) {
      note(hallVar[ROUTE_A] ? "door-four" : "door-five");
      char stats[96];
      snprintf(stats, sizeof stats, "hall-end underruns=%d dropped=%d",
               musicUnderruns, (int)ndspGetDroppedFrames());
      note(stats);
    }
    timing('W', warmHits, warmMisses, linearSpaceFree(), 0);
    timing('Z', ndspGetDroppedFrames(), musicUnderruns, var[PASS], indexStep);
    dumpFrame("sdmc:/clear.raw");
    if (stage >= A11B) {
      int path = stage, pass = var[PASS];
      button(touch(160, 156));
      if (mode != CHOOSE || hallVar[ROUTE_A] || hallVar[ROUTE_B] ||
          var[PASS] != pass) {
        note("checkpoint-touch-failed");
        stageFail = 1;
        return 0;
      }
      resetTitle();
      button(touch(160, 112));
      button(touch(270, 10));
      button(touch(80, 91));
      if (mode != CHOOSE || stage != HALL || question != 3 ||
          hallVar[ROUTE_A] || hallVar[ROUTE_B] || var[PASS] != pass ||
          !resumeGame() || stage != path || mode != TALK ||
          !hallVar[path == A11B ? ROUTE_A : ROUTE_B]) {
        stageFail = 1;
        note("checkpoint-return-failed");
        return 0;
      }
      note("checkpoint-return-ok");
    }
    note("complete");
    stageFail = 1;
    return 0;
  }
  if (mode == ERROR || indexStep >= LEN(route)) {
    note("error");
    stageFail = 1;
    return 0;
  }
  int j = route[indexStep];
  static int readbook;
  if (mode == FILE_MESSAGE_WAIT) {
    dumpFrame("sdmc:/notice.raw");
    note("file-message");
    return touch(152, 180);
  }
  if (mode == DOCUMENT) {
    static int pages;
    if (!pages) {
      note("document");
      dumpFrame("sdmc:/file.raw");
    }
    if (pages && (!cabinReading || filePage != (pages - 1) % CABIN_DOCS)) {
      stageFail = 1;
      note("file-pages-fail");
      return 0;
    }
    if (pages == 1)
      dumpFrame("sdmc:/guide.raw");
    if (pages == 8)
      dumpFrame("sdmc:/help.raw");
    if (pages++ == 0)
      return touch(147, 51);
    if (pages == 7)
      return touch(276, 226);
    if (pages == 12)
      return touch(41, 226);
    if (pages <= 11)
      return touch(147, 51 + 27 * ((pages - 1) % 6));
    note("file-pages-ok");
    return touch(39, 18);
  }
  if (mode == CALC) {
    static int step;
    switch (step++) {
    case 0: return touch(112, 172);
    case 1: return touch(245, 133);
    case 2: return touch(112, 172);
    case 3: return touch(284, 172);
    case 4: return touch(142, 216);
    default:
      if (number != 16 || !rootShown || strcmp(lcdText[0], "16") ||
          strcmp(lcdText[1], "7")) {
        note("bad-calc");
        stageFail = 1;
        return 0;
      }
      dumpFrame("sdmc:/calc.raw");
      note("calculator");
      return touch(42, 224);
    }
  }
  if (mode == LOOK && var[BOOK_FLAG] && readbook == 1) {
    readbook++;
    return KEY_Y;
  }
  if (mode == LOOK && var[BOOK_FLAG] && !readbook++) {
    return touch(289, 12);
  }
  if (mode == LOOK) {
    static int capturedHand;
    if (!capturedHand && hand == FRAME && held[FRAME] && !mapOpen) {
      capturedHand = 1;
      dumpFrame("sdmc:/held-frame.raw");
    }
    static int mapTest;
    if (indexStep == 0 && mapTest == 0) {
      mapTest++;
      return touch(291, 222);
    }
    if (mapOpen) {
      dumpFrame("sdmc:/map.raw");
      return touch(291, 222);
    }
#ifndef CAPTURE_RUN
    static int saved;
    if (!saved && indexStep == 10 && held[PHOTO]) {
      saved = 1;
      if (!writeSave()) {
        note("save-fail");
        stageFail = 1;
        return 0;
      }
      int remembered = historyCount;
      historyCount = 0;
      held[PHOTO] = 0;
      hand = 0;
      scene = -1;
      if (!resumeGame() || !held[PHOTO] || scene < 0 || !remembered ||
          historyCount != remembered) {
        note("resume-fail");
        stageFail = 1;
        return 0;
      }
      note("resume-ok");
      return 0;
    }
#endif
    if (indexStep == 0 && cur == 0) {
      if (channel(S_M04_BGM_D_04) && ndspChnGetSamplePos(1) > 0)
        note("music-running");
      if (channel(S_SE_A01D_WATER_LOOP))
        note("water-running");
      dumpFrame("sdmc:/room.raw");
    }
    if (indexStep == 1)
      dumpFrame("sdmc:/zoom.raw");
    if (j < 0)
      return touch(25, 12);
    if (j == 66 && indexStep && route[indexStep - 1] == 66 && hand != RSET)
      return touch(25, 12);
    for (int i = 0; i < nopt; i++)
      if (actions[options[i]].fn == j) {
        int x = -1, y = -1;
        if (is_back[options[i]]) {
          x = 160;
          y = 227;
        } else if (j == 22 || j == 37 || j == 48) {
          x = 10;
          y = 115;
        } else if (j == 23 || j == 38 || j == 49) {
          x = 310;
          y = 115;
        } else
          for (int yy = 3; yy < 240 && x < 0; yy += 3)
            for (int xx = 3; xx < 320; xx += 3) {
              if (yy >= 211 && (xx < 123 || xx >= 261))
                continue;
              if ((yy < 28 && (xx < 75 || xx >= 248)) ||
                  (yy >= 211 && xx >= 123 && xx < 197) ||
                  (yy >= 85 && yy < 155 && (xx < 25 || xx >= 295)))
                continue;
              const Hit *probe;
              if (roomPick(xx, yy, &probe) == i) {
                x = xx;
                y = yy;
                break;
              }
            }
        if (x < 0) {
          note("touch-missing");
          stageFail = 1;
          return 0;
        }
        u32 k = touch(x, y);
        if (k != KEY_A && k != KEY_B) {
          note("touch-fail");
          stageFail = 1;
          return 0;
        }
        note("touch-select");
        indexStep++;
        return k;
      }
  } else if (mode == BAG) {
    if (pickup) {
      static int first;
      if (!first) {
        if (writeSave()) {
          stageFail = 1;
          note("save-during-item");
          return 0;
        }
        first = 1;
        dumpFrame("sdmc:/pickup.raw");
        touch(138, 113);
        rotateItem(171, 129);
        return 0;
      }
      if (first == 1) {
        first++;
        dumpFrame("sdmc:/rotated.raw");
        return touch(22, 51);
      }
      if (first == 2) {
        first++;
        return touch(271, 15);
      }
      return touch(21, 18);
    }
    if (j >= 0 && j != 66)
      return touch(21, 18);
    if (pairReady) {
      dumpFrame("sdmc:/pair.raw");
      note("inventory");
      indexStep++;
      return touch(160, 15);
    }
#ifndef CAPTURE_RUN
    if (j == -1) {
      static int attempted;
      if (!attempted && combining >= 0) {
        for (int i = 0; i < nin; i++)
          if (inventory[i] == 8) {
            attempted = 1;
            return touch(i >= 5 ? 292 : 24, 55 + i % 5 * 39);
          }
      } else if (attempted == 1) {
        if (!bagError || !held[FRAME] || !held[DRIVER] || held[PHOTO]) {
          stageFail = 1;
          note("bad-invalid-pair");
          return 0;
        }
        attempted = 2;
        note("pair-rejected");
      }
    }
#endif
    int want = j == -1 ? (combining < 0 ? 2 : 1) : j == -2 ? 0 : 7;
    for (int i = 0; i < nin; i++)
      if (inventory[i] == want) {
        int x = i >= 5 ? 292 : 24, y = 55 + i % 5 * 39;
        if (j == -1) {
          if (combining < 0) {
            if (cur != i || hand != items[want])
              return touch(x, y);
            dumpFrame("sdmc:/bag.raw");
            return touch(160, 15);
          }
          return touch(x, y);
        }
        if (hand != items[want] || cur != i)
          return touch(x, y);
        if (j < 0)
          indexStep++;
        note("inventory");
        return j == -2 ? touch(280, 15) : touch(21, 18);
      }
  } else if (mode == DIAL) {
#ifndef CAPTURE_RUN
    static int tried;
    if (!(tried & (1 << blue))) {
      tried |= 1 << blue;
      note("wrong-dial");
      if (!blue)
        dumpFrame("sdmc:/dial.raw");
      return touch(243, 223);
    }
#endif
    for (int i = 0; i < 4; i++)
      if (code[i] != answers[blue][i])
        return touch(72 + 37 * i, 108);
    note("dial");
    indexStep++;
    return touch(230, 125);
  } else if (mode == CARD) {
#ifndef CAPTURE_RUN
    if (!mask && !wrong) {
      note("wrong-cards");
      dumpFrame("sdmc:/cards.raw");
      return touch(245, 220);
    }
#endif
    if (mask == 25) {
      dumpFrame("sdmc:/inserted.raw");
      note("cards");
      indexStep++;
      return touch(278, 108);
    }
    for (int i = 0; i < 6; i++)
      if ((25 & ~mask) >> i & 1)
        return touch(23 + 46 * (i % 3), 60 + 66 * (i / 3));
  }
  note("invalid-route");
  stageFail = 1;
  return 0;
}
