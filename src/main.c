#include "vm.h"
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef IMAGE_BUILD
#include "resident.h"
#define ART_FILE "local/resident.bin"
#else
#define ART_FILE "local/assets.bin"
#endif
__asm__(".section .rodata.assets,\"a\"\n.balign 16\n.global art\nart:\n.incbin "
        "\"" ART_FILE "\"\n.text");
extern const u8 art[];
static inline const u8 *artAt(u32 pos) {
#ifdef IMAGE_BUILD
  return art + artPages[pos / ART_PAGE] * ART_PAGE + pos % ART_PAGE;
#else
  return art + pos;
#endif
}
#include "menu_assets.h"
__asm__(".section .rodata.assets,\"a\"\n.balign 16\n.global titlePixels\n"
        "titlePixels:\n.incbin \"local/title.bin\"\n.global titleButton\n"
        "titleButton:\n.incbin \"local/title-button.bin\"\n.global menuFont\n"
        "menuFont:\n.incbin \"local/menu-font.bin\"\n.text");
extern const u16 titlePixels[], titleButton[];
extern const u8 menuFont[];
static int settingsOpen, homePrompt;
static void resetTitle(void);
static u16 *top, *bot;
static int reviewAudio;
static int audio, offset, nextOffset, dirty = 1, frameNo;
static ndspWaveBuf wave;
static s16 *buffer;
enum {
  INK = 0x0863,
  PANEL = 0x10e6,
  SEA = 0x1a2b,
  AQUA = 0x47bc,
  GOLD = 0xfe08,
  WHITE = 0xffff
};
#include "image.h"
#include "stream.h"

#include "cinema.h"
static void box(u16 *, int, int, int, int, int);
#include "gpu.h"
#include "media.h"
static void note(const char *s) {
  char t[180];
  int n = snprintf(t, sizeof(t),
                   "Native999 %s frame=%d mode=%d pc=%d scene=%d line=%d "
                   "audio=%d voice=%d status=%d pass=%d\n",
                   s, frameNo, mode, pc, scene, line, audio, voice, wave.status,
                   var[PASS]);
  svcOutputDebugString(t, n);
}
static void beginLine(void);
#ifdef FULL_RUN
static u64 epoch;
static void timing(char type, int a, int b, int c, int d) {
  char msg[104];
  int n = snprintf(msg, sizeof msg, "A01 %c %u %d %d %d %d\n", type,
                   (u32)(osGetTime() - epoch), a, b, c, d);
  svcOutputDebugString(msg, n);
}
#else
#define timing(...) ((void)0)
#endif
static void saveDoor(void);
static void rememberNode(void);
// A queue clear alone lets Azahar resume the previous PCM on the next
// submission. Reset only speech, then restore its format and gain in play().
static void stopVoice(void) {
  reviewAudio = 0;
  if (audio &&
      (wave.status == NDSP_WBUF_QUEUED || wave.status == NDSP_WBUF_PLAYING))
    ndspChnReset(0);
}
static int speak(int id);
static void checkpoint(void);
static void play(void) {
  stopVoice();
  checkpoint();
  if (mode == CHOOSE && pendingDoorSave)
    saveDoor();
  if (mode == TALK) {
    beginLine();
    timing('L', line, voice, styled[line].length, stage);
    if (stage == A11B || stage == B11B)
      timing('D', line - (stage == A11B ? A11B_LINE : B11B_LINE), cast[0].pose,
             cast[1].pose, picture);
    if (stage == HALL)
      timing('J', line - HALL_LINE, cast[0].pose, cast[1].pose, picture);
    if (stage == STAIRS)
      timing('S', line - STAIRS_LINE, cast[0].pose, cast[1].pose, picture);
  }
  if (mode == TALK && speak(voice))
    timing('V', line, voice, clips[voice].n, 0);
}
// A history preview uses the speech channel without changing line, voice,
// the message cursor, script position, or the current chapter's music.
static int speak(int id) {
  if (!audio || id <= 0 || id >= LEN(clips))
    return 0;
  Clip c = clips[id];
  if (!c.n || c.n > MAX_SPEECH || !readSamples(buffer, c.pos, 0, c.n * 2))
    return 0;
  DSP_FlushDataCache(buffer, c.n * 2);
  memset(&wave, 0, sizeof wave);
  wave.data_pcm16 = buffer;
  wave.nsamples = c.n;
  ndspChnSetRate(0, 32728);
  ndspChnSetFormat(0, NDSP_FORMAT_MONO_PCM16);
  mixVoice();
  ndspChnWaveBufAdd(0, &wave);
  return 1;
}
static void box(u16 *fb, int x, int y, int w, int h, int color) {
  int right = x + w, bottom = y + h;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (right > 400) right = 400;
  if (bottom > 240) bottom = 240;
  if (x >= right || y >= bottom)
    return;
  // Adjacent complete 8x8 PICA tiles are contiguous even in Morton order.
  // Only the four partial edges need individual pixel addresses.
  const u16 c = packedUI(color);
  int leftTile = (x + 7) & ~7, rightTile = right & ~7;
  while (y < bottom) {
    if (!(y & 7) && y + 8 <= bottom && leftTile < rightTile) {
      u16 *row = fb + morton(leftTile, y, 512);
      for (int i = 0; i < (rightTile - leftTile) * 8; i++)
        row[i] = c;
      for (int j = y; j < y + 8; j++) {
        for (int i = x; i < leftTile; i++)
          fb[morton(i, j, 512)] = c;
        for (int i = rightTile; i < right; i++)
          fb[morton(i, j, 512)] = c;
      }
      y += 8;
    } else {
      for (int i = x; i < right; i++)
        fb[morton(i, y, 512)] = c;
      y++;
    }
  }
}
static const u8 *labelMask(int id) {
  return artAt(id >= 720   ? A11B_LABELS + (id - 720) * 800
                       : id >= 710 ? HALL_LABELS + (id - 710) * 800
                       : id >= 700 ? STAIRS_LABELS + (id - 700) * 800
                       : id >= 500 ? EXTRA_LABELS + (id - 500) * 800
                                   : UI_BASE + id * 800);
}
static void label(int id, int x, int y, int color) {
  const u8 *p = labelMask(id);
  for (int j = 0; j < 20; j++)
    for (int i = 0; i < 320 && i + x < (bot == top ? 400 : 320); i++)
      if (p[j * 40 + i / 8] & (1u << (i % 8)))
        pixel(bot, i + x, y + j, color);
}
// The pre-rendered 320x20 masks have variable bearings. Centre their visible
// strokes, including short names, rather than assuming four-character text.
static void panelText(int id, int cx, int cy, int color) {
  const u8 *p = labelMask(id);
  int left = 320, right = -1, first = 20, last = -1;
  for (int j = 0; j < 20; j++)
    for (int b = 0; b < 40; b++) {
      unsigned bits = p[j * 40 + b];
      if (!bits)
        continue;
      int x = b * 8 + __builtin_ctz(bits), end = b * 8 + 31 - __builtin_clz(bits);
      if (x < left)
        left = x;
      if (end > right)
        right = end;
      if (j < first)
        first = j;
      last = j;
    }
  if (right >= 0)
    label(id, cx - (left + right + 1) / 2, cy - (first + last + 1) / 2, color);
}
#include "save.h"
static void checkpoint(void) {
  if (restoring)
    return;
  int before = lastNode;
  rememberNode();
  if (!chart && storyPoint() && safePoint() &&
      (before != lastNode || mode == CHOOSE))
    autoRecord();
}
#include "options.h"
#include "screen.h"
#include "room_items.h"
static void resetTitle(void) {
  for (int i = 1; i < LEN(ch); i++)
    stopChannel(i);
  stopVoice();
  memset(&candidate, 0, sizeof candidate);
  transfer(&candidate, 1);
  picture = sceneImage = secondary = fromPicture = spoken = panStart = -1;
  combining = -1;
  delay = waitTrack = historyPage = menuOpen = noticeFrames = mapOpen =
      saveMenu = 0;
  nextOffset = bagOpen = pickup = dragging = turn = 0;
  fade[0] = fade[1] = 0;
  pendingDoorSave = 0;
  lastNode = replayNode = -1;
  chart = confirming = 0;
  mode = TITLE;
  setupTitle();
  dirty = 1;
}
static void button(u32 k) {
  if (!k)
    return;
  extraOpen = 0;
  dirty = 1;
  if (settingsOpen) {
    optionsInput(k);
    return;
  }
  if (saveMenu) {
    slotsInput(k);
    return;
  }
  if (menuTool) {
    toolInput(k);
    return;
  }
  if (menuOpen) {
    systemInput(k);
    return;
  }
  if (chart || ((k & KEY_SELECT) && (mode == TITLE || safePoint()))) {
    chartInput(k);
    return;
  }
  if (mode == CREDITS) {
    if (staffTime / 2 > rolls[staffAt].height) {
      mode = PLAY;
      run();
      play();
    }
    return;
  }
  if (mode == ENDING) {
    if (k & (KEY_A | KEY_B))
      resetTitle();
    return;
  }
  if (historyPage) {
    if (k & KEY_Y) {
      int id = reviewVoice();
      if (id) {
        int wasPlaying = reviewAudio && (wave.status == NDSP_WBUF_QUEUED ||
                                         wave.status == NDSP_WBUF_PLAYING);
        stopVoice();
        if (!wasPlaying)
          reviewAudio = speak(id);
      }
      return;
    }
    if (reviewAudio)
      stopVoice();
    if (k & KEY_UP && historyPage < historyCount)
      historyPage++;
    if (k & KEY_DOWN && --historyPage < 1)
      historyPage = 0;
    if (k & (KEY_A | KEY_B))
      historyPage = 0;
    nextGlyph = osGetTime() + textStep();
    return;
  }
  int inRoom = !bagOpen && !mapOpen && (mode == LOOK || mode == EXPLORE);
  if (inRoom && (k & KEY_UP)) {
    if (cycleRoomItem())
      cue(S_SE_SYS_CLICK, 80, 0);
    return;
  }
  if (inRoom && (k & (KEY_LEFT | KEY_RIGHT | KEY_DOWN))) {
    k = roomDirection(k);
    if (!k)
      return;
  }
  if (!bagOpen && !mapOpen &&
      (mode == TALK || mode == CHOOSE || mode == LOOK || mode == EXPLORE) &&
      ((k & KEY_ZL) ||
       (mode == TALK && (k & KEY_DOWN)) ||
       (mode == CHOOSE && (k & KEY_X)))) {
    menuOpen = 1;
    systemRow = M_SAVE;
    noticeFrames = 0;
    return;
  }
  if (mode == TALK && !bagOpen && (k & KEY_UP) && historyCount) {
    historyPage = 1;
    return;
  }
  if ((k & KEY_START) && storyPoint() && safePoint()) {
    menuOpen = 0;
    openRecords(1);
    return;
  }
  if (mode == EXPLORE || mode == INVENTORY || mode == MACHINE ||
      mode == RECORDS) {
    worldInput(k);
    if (mode == PLAY) {
      offset = nextOffset = 0;
      run();
      play();
    }
    return;
  }
  if (mode == GUIDE) {
    if (!(k & (KEY_A | KEY_B | KEY_X)))
      return;
    mapOpen = 0;
    mode = PLAY;
    run();
    play();
    return;
  }
  if (mode == LOOK && (k & KEY_X)) {
    mapOpen = !mapOpen;
    cue(S_SE_SYS_CLICK, 80, 0);
    return;
  }
  if (mapOpen) {
    mapOpen = 0;
    return;
  }
  int dx = !!(k & KEY_RIGHT) - !!(k & KEY_LEFT),
      dy = !!(k & KEY_DOWN) - !!(k & KEY_UP);
  if (mode == CLEAR && stage >= A11B && (k & KEY_X)) {
    resumeDoor();
    return;
  }
  if (mode == CLEAR || mode == MISSING || mode == ERROR) {
    if (k & (KEY_A | KEY_B | KEY_TOUCH))
      resetTitle();
    return;
  }
  if (mode == TITLE) {
    if (!titleInput(k))
      return;
  } else if (mode == CHOOSE) {
    int n = questions[question].count;
    if (dy) {
      cur = (cur + n + dy) % n;
      cue(S_SE_SYS_CLICK, 65, 0);
    }
    if (!(k & KEY_A))
      return;
    answerQuestion(cur);
    cue(S_SE_SYS_CLICK, 95, 0);
  } else if (mode == TALK) {
    if (!(k & (KEY_A | KEY_B | KEY_TOUCH)))
      return;
    if (revealed < styled[line].length) {
      revealed = styled[line].length;
      return;
    }
    if (nextOffset) {
      offset = nextOffset;
      nextOffset = 0;
      beginLine();
      revealed = offset;
      return;
    }
    stopVoice(); // Cut before running the next script or loading its assets.
    mode = PLAY;
  } else if (mode == CALC) {
    calcButton(k, dx, dy);
    return;
  } else if (mode == INTERLUDE) {
    if (!(k & (KEY_A | KEY_B | KEY_TOUCH)))
      return;
    confirmInterlude(!(k & KEY_B));
  } else if (mode == FILE_MESSAGE_WAIT) {
    if (k & (KEY_A | KEY_B))
      mode = PLAY;
  } else if (mode == DOCUMENT) {
    if (var[BOOK_FLAG] && (dx || dy)) {
      if (dx) {
        int pages = (CABIN_DOCS + FILE_ROWS - 1) / FILE_ROWS;
        filePage = (filePage / FILE_ROWS + pages + dx) % pages * FILE_ROWS;
      } else
        filePage = (filePage + dy + CABIN_DOCS) % CABIN_DOCS;
      cue(S_SE_A32D_FILE_PAGE, 90, 0);
    } else if (var[BOOK_FLAG] && (k & (KEY_A | KEY_R)))
      cabinReading = !cabinReading;
    else if (cabinReading && (k & KEY_B))
      cabinReading = 0;
    else if (k & (KEY_B | KEY_L | KEY_Y | KEY_A | KEY_R))
      look();
  } else if (mode == LOOK) {
    if (k & KEY_Y && var[BOOK_FLAG]) {
      mode = CALC;
      cue(S_SE_SYS_CLICK, 80, 0);
    } else if (k & (KEY_R | KEY_Y)) {
      cue(S_SE_A32D_FILE_PAGE, 90, 0);
      cabinReading = 0;
      mode = DOCUMENT;
    } else if (k & KEY_L) {
      cue(S_SE_SYS_CLICK, 90, 0);
      showItems(0);
    } else if (k & KEY_A)
      startfn(actions[options[cur]].fn);
    else if (k & KEY_B && back >= 0)
      startfn(actions[options[back]].fn);
  } else if (mode == BAG) {
    if (k & (KEY_A | KEY_B | KEY_L | KEY_R | KEY_SELECT | KEY_X | KEY_Y))
      cue(S_SE_SYS_CLICK, 80, 0);
    if (k & (KEY_B | KEY_L)) {
      if (combining >= 0) {
        combining = -1;
        pairReady = 0;
        bagError = 0;
      } else
        hideItems();
    } else if (nin) {
      if (dx || dy) {
        pairReady = 0;
        cur = (cur + dx + dy + nin) % nin;
        if (combining < 0)
          hand = items[inventory[cur]];
        bagError = 0;
        yaw = -12;
        pitch = 8;
      }
      int i = inventory[cur], id = items[i];
      if (pairReady && (k & (KEY_X | KEY_A | KEY_R))) {
        pairReady = 0;
        combining = -1;
        startfn(0);
      } else if (k & KEY_X) {
        combining = combining < 0 ? i : -1;
        bagError = 0;
      } else if ((k & (KEY_R | KEY_A | KEY_SELECT)) && combining >= 0) {
        int other = items[combining];
        if ((id == FRAME && other == DRIVER) ||
            (id == DRIVER && other == FRAME)) {
          pairReady = 1;
          bagError = 0;
        } else {
          pairReady = 0;
          bagError = 1;
        }
      } else if (k & KEY_Y) {
        hand = 0;
        pairReady = 0;
        combining = -1;
        bagError = 0;
      } else if (k & (KEY_A | KEY_R | KEY_SELECT)) {
        hand = id;
        bagError = 0;
        if (k & KEY_SELECT) {
          yaw = -12;
          pitch = 8;
        } else
          startfn(i + 1);
      }
    }
  } else if (mode == DIAL || mode == CARD) {
    if (k & KEY_L) {
      cue(S_SE_SYS_CLICK, 90, 0);
      mask = cur = wrong = 0;
      resetPuzzle();
      code[0] = code[2] = 0;
      code[1] = code[3] = 1;
      return;
    }
    int n = mode == DIAL ? 4 : 6;
    cur = (cur + n + dx + (mode == CARD ? 3 * dy : 0)) % n;
    if (mode == DIAL && dy) {
      cue(S_SE_A41D_LOCK_DIAL, 95, 0);
      code[cur] = (cur & 1) ? 1 + (code[cur] - 1 + 6 - dy) % 6
                            : (code[cur] + 10 - dy) % 10;
    } else if (mode == CARD && (k & KEY_A)) {
      if (numInserted >= NUM_C_PLACE || (mask >> cur & 1))
        return;
      cue(S_SE_C21D_DEV_CARD, 100, 0);
      inserted[numInserted++] = cur;
      mask |= 1 << cur;
    }
    if (k & KEY_B)
      result(0);
    else if (k & (mode == CARD ? KEY_X : KEY_A)) {
      cue(mode == CARD ? S_SE_GEN_RED_HANDLE : S_SE_A01D_TRUNK_KEY_ROLL, 105,
          0);
      turn = 16;
    }
    wrong = 0;
  }
  offset = nextOffset = 0;
  if (mode == PLAY)
    run();
  play();
}
#ifdef TEST_RUN
#include "test.h"
#ifdef CAPTURE_RUN
#include "test_capture.h"
#endif
#ifdef CAMPAIGN_RUN
#include "test_campaign.h"
#ifdef MATRIX_RUN
#include "test_matrix.h"
#endif
#endif
#endif
int main(void) {
  gfxInitDefault();
  note("boot");
  if (!setup()) {
    note("gpu-error");
    return 2;
  }
#ifdef CIA_BUILD
  // Prefer libctru's normal component loader on a console.
  Result dsp = ndspInit();
  audio = R_SUCCEEDED(dsp);
  if (!audio && R_DESCRIPTION(dsp) == RD_NOT_FOUND)
#endif
  {
    // Azahar HLE ignores the component contents.
    static const u32 hle[4] = {0};
    ndspUseComponent(hle, sizeof hle, 0xff, 0xff);
    audio = R_SUCCEEDED(ndspInit());
  }
  if (audio) {
    buffer = linearAlloc(MAX_SPEECH * 2);
    if (!buffer)
      return 1;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(0);
  }
  fsInit();
#ifdef IMAGE_BUILD
  if (!openVolume())
    return 3;
#endif
  openCinema();
  openStory();
#if defined(TEST_RUN) && !defined(WORLD_RUN) && !defined(JOURNEY_RUN)
  // Existing timing tests end at the original room boundary.
  worldReady = 0;
#endif
  scanNodes();
  setupTitle();
  loadOptions();
  note("ready");
#ifdef TEST_RUN
  capture.data_pcm16 = samples;
  capture.nsamples = 32000;
  if (audio)
    ndspSetCapture(&capture);
#endif
#ifdef FULL_RUN
  epoch = osGetTime();
  timing('I', movieFile != 0, audio, 0, 0);
#endif
#ifdef MATRIX_RUN
  matrixQA();
#elif defined(CAMPAIGN_RUN)
  campaignQA();
#endif
  u64 tickClock = osGetTime() * 60;
  while (aptMainLoop()) {
    pumpMusic();
#ifdef FULL_RUN
    monitorMix();
    static u64 report;
    if (osGetTime() >= report) {
      report = osGetTime() + 1000;
      timing('H', ndspGetDroppedFrames(), musicUnderruns,
             ch[1].id ? musicOffset : -1, ndspGetFrameCount());
    }
#endif
    hidScanInput();
    u32 k = hidKeysDown();
    if (noticeFrames && !--noticeFrames)
      dirty = 1;
#ifdef TEST_RUN
#ifdef CAPTURE_RUN
    k = captureInput();
#else
    k = turn || panStart >= 0 ? 0 : testInput();
#endif
#endif
    // Sample every edge, but never forward it through a non-interactive
    // sequence. A held button must not advance the first line after a film.
    if (film >= 0 || mode == PLAY || mode == CREDITS || panStart >= 0 || turn)
      k = 0;
    if (flash.shape) {
      k = tickFlash((u32)osGetTime());
    } else if (k & KEY_TOUCH) {
      touchPosition xy;
      hidTouchRead(&xy);
      touchedShape = NULL;
      k = touch(xy.px, xy.py);
      if (k == KEY_A && touchedShape) {
        startFlash(xy.px, xy.py, (u32)osGetTime());
        k = 0;
      }
    }
#ifndef TEST_RUN
    else if ((mode == LOOK || mode == EXPLORE) && !mapOpen && !bagOpen &&
             !menuOpen && !menuTool && !saveMenu && !settingsOpen && !chart &&
             !historyPage && !homePrompt) {
      // A has no target until the player touches an object.
      k &= ~KEY_A;
    }
#endif
    if (dragging) {
      if ((mode != BAG && !(mode == INVENTORY && previewItem)) ||
          !(hidKeysHeld() & KEY_TOUCH))
        dragging = 0;
      else {
        touchPosition xy;
        hidTouchRead(&xy);
        rotateItem(xy.px, xy.py);
      }
    }
    u64 now60 = osGetTime() * 60;
    int ticks = (now60 - tickClock) / 1000;
    if (ticks < 1)
      ticks = 1;
    if (ticks > 60)
      ticks = 60;
    tickClock = now60;
    for (int step = 0; step < ticks; step++)
      mediaTick();
    if (mode == CREDITS) {
      int before = staffTime / 2;
      staffTime += ticks;
      if (staffTime / 2 != before)
        dirty = 1;
      if (staffTime / 2 > rolls[staffAt].height)
        k = KEY_A;
    }
    if (!chart && !menuOpen && !settingsOpen && !homePrompt && !saveMenu)
      revealTick();
#ifndef TEST_RUN
    // The original DS moves the camera or starts the following sound
    // without waiting for a tap here. Let PC speech finish first.
    if (!chart && !k && !saveMenu && !historyPage && !menuOpen &&
        !settingsOpen && !homePrompt && automatic() &&
        revealed >= styled[line].length && !nextOffset &&
        (!audio || !voice || wave.status == NDSP_WBUF_DONE) &&
        (line != BELL_LINE || osGetTime() >= nextGlyph + 100000 / 60))
      k = KEY_A;
#endif
    if (panStart >= 0) {
#ifdef TEST_RUN
      static int captured;
      if (panStep == 1 && !captured++) {
        dumpFrame("sdmc:/turn.raw");
        note("pan");
      }
#endif
      // Hold each native intermediate view for four display refreshes.
      static int hold;
      if (++hold >= 4) {
        hold = 0;
        if (++panStep >= 3)
          panStart = -1;
        dirty = 1;
      }
    } else if (turn) {
#if defined(TEST_RUN) && !defined(FULL_RUN)
      turn = 1;
#endif
      turn = turn > ticks ? turn - ticks : 0;
      if (!turn) {
        dirty = 1;
        int ok = judge();
        if (mode == CARD)
          cue(ok ? S_SE_GEN_RED_OK : S_SE_GEN_RED_ERROR, 100, 0);
        if (ok) {
          result(1);
          play();
        } else {
          wrong = 1;
          if (mode == CARD) {
            mask = 0;
            numInserted = 0;
          }
        }
      }
    } else if (mode == PLAY) {
      // Only accelerated route tests shorten scripted waits. The playable
      // image and timing builds always finish both the last frame and audio.
#if defined(TEST_RUN) && !defined(FULL_RUN)
      int skip =
          film < 0 ||
          (stage < HALL && (film == 0 ? clockFrame() >= 255 : filmFrame >= 2));
#ifdef WORLD_RUN
      if (film >= 0 && filmFrame >= 3)
        skip = 1;
#endif
#else
      const int skip = 0;
#endif
      if (film >= 0 && !startFilm) {
        dirty = 0; // Only a new movie frame may consume the prefetched texture.
        int samplesPlayed = channel(-1) ? ndspChnGetSamplePos(2) : 0;
        int elapsed = samplesPlayed > 0 ? samplesPlayed / 24
                                        : (int)(osGetTime() - filmStart);
        // Keep 30 fps on alternate VBlanks. Use separate thresholds to
        // avoid 16/50 ms oscillation from the DSP's quantized sample clock.
        int lead = nativeVideo && filmRate == 30
                       ? (frameNo - lastFilmDraw >= 2 ? 12 : -2)
                   : streaming ? 7
                               : 0;
        int next = (elapsed + lead) * filmRate / 1000;
        if (!film && streaming && filmFrame + 1 < filmCount)
          next = filmFrame +
                 ((elapsed + lead) * 60 >= openingTime(filmFrame + 1) * 1000);
        if (skip ||
            (filmFrame == filmCount - 1 &&
             elapsed * filmRate >=
                 (!film && nativeVideo && !hdShip ? 1700 : filmCount) * 1000 &&
             (!audio || !channel(-1)))) {
          timing('E', film, filmFrame, skip, elapsed);
#ifdef TEST_RUN
          if (nativeVideo && reader.thread) {
            char stats[80];
            snprintf(stats, sizeof stats, "video-io frames=%d reads=%d",
                     videoFrames, videoReads);
            note(stats);
          }
          if (stage >= HALL) {
            char message[120];
            snprintf(message, sizeof message,
                     "%s-film id=%d frames=%d/%d skip=%d ms=%d",
                     stage == HALL ? "hall" : "door", film, filmFrame + 1,
                     filmCount, skip, elapsed);
            note(message);
          }
#endif
          stopChannel(2);
          film = -1;
          dirty = 1;
        } else if (next > filmFrame && filmFrame < filmCount - 1) {
          filmFrame = streaming          ? filmFrame + 1
                      : next < filmCount ? next
                                         : filmCount - 1;
          dirty = 1;
        }
      }
      if (skip) {
        if (stage >= STAIRS)
          stageTick(1);
        delay = waitTrack = 0;
        for (int i = 0; i < 2; i++)
          if (fade[i]) {
            fade[i] = 0;
            shade[i] = fadeGoal[i];
          }
      }
      if (delay)
        delay = delay > ticks ? delay - ticks : 0;
      if (waitTrack && !channel(waitTrack))
        waitTrack = 0;
      if (film < 0 && !delay && !waitTrack) {
#ifdef CINEMA_RUN
        mode = TITLE;
#else
        run();
        play();
#endif
        dirty = 1;
      }
    } else if (k) {
      button(k);
#if defined(INPUT_TRACE) && !defined(TEST_RUN)
      note("input");
#endif
    }
    if (reviewAudio && wave.status == NDSP_WBUF_DONE) {
      reviewAudio = 0;
      dirty = 1;
    }
    if (!chart)
      animateFaces();
    if (dirty) {
      u64 before = osGetTime();
      render();
      if (film >= 0) {
        if (startFilm) {
          Film f = activeFilm();
          queueTrack(2, (Track){-1, f.pos, f.n, 0}, 100, 0);
          filmStart = osGetTime();
          startFilm = 0;
          timing('M', film, filmCount, filmRate, streaming);
        }
        lastFilmDraw = frameNo;
        timing('F', film, filmFrame, channel(-1) ? ndspChnGetSamplePos(2) : -1,
               (int)(osGetTime() - before));
        // Preload the next frame while the GPU uses the other texture.
        if (streaming && !nativeVideo && filmFrame + 1 < filmCount)
          readVideo(backgrounds + ((filmFrame + 1) & 1), filmFrame + 1);
      } else {
        timing('R', mode, panStart >= 0 ? panStep : -1, line,
               (int)(osGetTime() - before));
      }
      dirty = 0;
    }
    if (film < 0)
      warmStory();
    gspWaitForVBlank();
    frameNo++;
  }
  if (audio) {
    for (int i = 1; i < LEN(ch); i++)
      stopChannel(i);
    ndspExit();
    linearFree(buffer);
  }
  for (int i = 0; i < LEN(banks); i++)
    if (banks[i])
      assetClose(banks[i]);
  closeCinema();
#ifdef IMAGE_BUILD
  FSFILE_Close(imageFile);
  for (int j = 0; j < IMAGE_BANKS; j++)
    free(positions[j]);
#endif
  if (decoder)
    tjDestroy(decoder);

  C2D_Fini();
  C3D_Fini();
  gfxExit();
  return 0;
}
