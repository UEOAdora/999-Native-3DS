// Persist VM values only. Graphics/audio buffers are rebuilt after loading.
#ifdef CAPTURE_RUN
#define SAVE_BASE "/native999-test-capture-"
#elif defined(MATRIX_RUN)
// Continue the isolated -TestRun opening in the same emulator profile.
#define SAVE_BASE "/native999-test-a01-"
#elif defined(CAMPAIGN_RUN)
#define SAVE_BASE "/native999-test-campaign-"
#elif defined(REPLAY_RUN)
#define SAVE_BASE "/native999-test-replay-"
#elif defined(WORLD_RUN)
#define SAVE_BASE "/native999-test-world-"
#elif defined(HALL_RUN)
#define SAVE_BASE "/native999-test-hall-"
#elif defined(STAIRS_RUN)
#define SAVE_BASE "/native999-test-stairs-"
#elif defined(TEST_RUN)
#define SAVE_BASE "/native999-test-a01-"
#elif defined(VOICE_EN)
#define SAVE_BASE "/native999-eng-"
#else
#define SAVE_BASE "/native999-a01-"
#endif
static const char *saveNames[] = {SAVE_BASE "0.bin", SAVE_BASE "1.bin",
                                  SAVE_BASE "door-0.bin",
                                  SAVE_BASE "door-1.bin"};
typedef struct {
  u32 version, serial, checksum;
  int state[4096], loop[LEN(ch)], volume[LEN(ch)];
} Save;
static Save candidate, latest, endingReplay;
static int replayNode = -1;
enum { MANUAL_PAIR = 0, DOOR_PAIR = 2, NODE_PAIR = 4 };
// Keep the original pair numbers, file names and fixed-size payloads intact.
enum {
  MANUAL_COUNT = 12,
  AUTO_COUNT = 4,
  EXTRA_PAIR = NODE_PAIR + 2 * LEN(nodes),
  AUTO_PAIR = EXTRA_PAIR + 2 * (MANUAL_COUNT - 1),
  RETURN_PAIR = AUTO_PAIR + 2 * AUTO_COUNT,
  PAIR_LIMIT = RETURN_PAIR + 2
};
enum {
  SLOT_COUNT = MANUAL_COUNT + AUTO_COUNT + 2,
  RETURN_SLOT = SLOT_COUNT - 2,
  DOOR_SLOT = SLOT_COUNT - 1
};
enum { META = 4096 - 8, GRID_OFFSET = META - 21, META_TAG = 0x394d5441 };
typedef struct {
  int valid, node, kind, day, minute;
  u32 order;
} SlotInfo;
static SlotInfo catalog[SLOT_COUNT];
static int recentSlot = -1, nextAuto, catalogReady, restoring;
static u32 lastOrder;
static int slotPair(int n) {
  if (n == 0)
    return MANUAL_PAIR;
  if (n == DOOR_SLOT)
    return DOOR_PAIR;
  return EXTRA_PAIR + 2 * (n - 1);
}
static int pairSlot(int pair) {
  if (pair == MANUAL_PAIR)
    return 0;
  if (pair == DOOR_PAIR)
    return DOOR_SLOT;
  return pair >= EXTRA_PAIR && pair < PAIR_LIMIT ? 1 + (pair - EXTRA_PAIR) / 2
                                                 : -1;
}
static int storyPoint(void) {
  return mode == TALK || mode == CHOOSE || mode == EXPLORE || mode == LOOK ||
         (mode == MACHINE && device == MINI_A51_ANAGRAM && stage == WORLD &&
          world.node == 58);
}
static int chart, chartCursor, confirming, known[LEN(nodes)], lastNode = -1,
                                                              chartScan;
static int currentNode(void) {
  if (mode == TITLE)
    return -1;
  if (stage == WORLD)
    return world.node;
  if (stage == A11B)
    return 5;
  if (stage == B11B)
    return 10;
  if (stage == HALL)
    return mode == CHOOSE && question == 3 ? 4 : 3;
  if (stage == STAIRS)
    return 2;
  return stage == 0 ? 0 : 1;
}
static const char *saveName(int slot) {
  if (slot < NODE_PAIR)
    return saveNames[slot];
  static char path[80];
  if (slot >= EXTRA_PAIR) {
    int n = pairSlot(slot & ~1);
    if (n == RETURN_SLOT)
      snprintf(path, sizeof path, SAVE_BASE "return-%d.bin", slot & 1);
    else if (n >= MANUAL_COUNT)
      snprintf(path, sizeof path, SAVE_BASE "auto-%02d-%d.bin",
               n - MANUAL_COUNT + 1, slot & 1);
    else
      snprintf(path, sizeof path, SAVE_BASE "manual-%02d-%d.bin", n + 1,
               slot & 1);
    return path;
  }
  snprintf(path, sizeof path, SAVE_BASE "flow-%02d-%d.bin",
           (slot - NODE_PAIR) / 2, slot % 2);
  return path;
}
static int flowSlot(int node) { return NODE_PAIR + node * 2; }
static int safePoint(void) {
  return !bagOpen && !mapOpen && !historyPage && !saveMenu && !turn &&
         panStart < 0 && film < 0 &&
         (mode == TALK || mode == CHOOSE || mode == LOOK || mode == EXPLORE ||
          mode == ENDING || (mode == MACHINE && device == MINI_A51_ANAGRAM));
}

static u32 stageTag(int chapter) {
  switch (chapter) {
  case 0:
  case 1:
  case 2:
    return SAVE_VERSION;
  case STAIRS:
    return STAIRS_SAVE_VERSION;
  case HALL:
    return HALL_SAVE_VERSION;
  case A11B:
    return A11B_SAVE_VERSION;
  case B11B:
    return B11B_SAVE_VERSION;
  case WORLD:
    return W_VERSION;
  default:
    return 0;
  }
}
static int compatibleSaveVersion(int chapter, u32 version) {
  u32 current = stageTag(chapter);
  if (!current)
    return 0;
  // Both A01 builds have identical VM references. Their old CRCs included
  // three different UI bitmaps. Never apply this alias to a new layout.
  return version == current ||
         ((unsigned)chapter <= 2 && current == 1808753840u &&
          version == 3181410559u);
}
static void transfer(Save *s, int loading) {
  int *cursor = s->state;
#define FIELD(x)                                                               \
  do {                                                                         \
    if (loading)                                                               \
      memcpy(&(x), cursor, sizeof(x));                                         \
    else                                                                       \
      memcpy(cursor, &(x), sizeof(x));                                         \
    cursor += sizeof(x) / (sizeof(int));                                       \
  } while (0)
  FIELD(mode);
  FIELD(pc);
  FIELD(stage);
  FIELD(scene);
  FIELD(sceneImage);
  FIELD(view);
  FIELD(secondary);
  FIELD(picture);
  FIELD(cur);
  FIELD(fn);
  FIELD(line);
  FIELD(voice);
  FIELD(returnTo);
  FIELD(offset);
  FIELD(spoken);
  FIELD(novels);
  FIELD(novelCount);
  FIELD(hand);
  FIELD(var);
  FIELD(held);
  FIELD(seen);
  FIELD(alternate);
  FIELD(shown);
  FIELD(mapDir);
  FIELD(stack);
  FIELD(sp);
  FIELD(base);
  FIELD(shade);
  // The save schema stores the shade, but no timer. A checkpoint during
  // fade-in (including offline VM snapshots) must settle at the target shade.
  if (!loading)
    for (int i = 0; i < 2; i++)
      if (fade[i])
        cursor[i - 2] = fadeGoal[i];
  FIELD(group);
  // Append only. Earlier A01 files have zeroes in this unused space.
  FIELD(historyCount);
  FIELD(history);
  FIELD(pendingMap);
  FIELD(cast);
  FIELD(slideLeft);
  FIELD(slideFrames);
  FIELD(shake);
  FIELD(shakeTime);
  FIELD(hallVar);
  FIELD(fixedEyes);
  FIELD(question);
  // Append only. Keep a separate size guard for every schema extension.
  if (cursor - s->state + (sizeof world + sizeof direction) / sizeof(int) >
      GRID_OFFSET)
    __builtin_trap();
  FIELD(world);
  FIELD(direction);

#undef FIELD
}
static u32 checkSave(Save *s) {
  u32 prev = s->checksum;
  s->checksum = 0;
  u32 sum = 1;
  for (unsigned i = 0; i < sizeof(*s); i++)
    sum = sum * 31 + ((u8 *)s)[i];
  s->checksum = prev;
  return sum;
}
static int readSlot(int i) {
  Handle file;
  u32 got = 0;
  if (R_FAILED(FSUSER_OpenFileDirectly(
          &file, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""),
          fsMakePath(PATH_ASCII, saveName(i)), FS_OPEN_READ, 0)))
    return 0;
  int ok =
      R_SUCCEEDED(FSFILE_Read(file, &got, 0, &candidate, sizeof candidate)) &&
      got == sizeof candidate;
  FSFILE_Close(file);
  if (!ok || !candidate.version || candidate.checksum != checkSave(&candidate))
    return 0;
  int chapter = candidate.state[2], next = candidate.state[1];
  if (!compatibleSaveVersion(chapter, candidate.version) ||
      (chapter >= STAIRS && !stairsReady) || (chapter >= HALL && !hallReady) ||
      (chapter >= A11B && !doorsReady))
    return 0;
  // Never accept a post-choice state as a door checkpoint.
  if (chapter == WORLD && !worldReady)
    return 0;
  if (next < 0 || next > LEN(ops))
    return 0;
  // A flow node always opens the untouched board. A player record may
  // separately carry a partial position, including incorrect entries.
  if (candidate.state[0] == MACHINE) {
    if (chapter != WORLD)
      return 0;
    if (i / 2 != flowSlot(58) / 2) {
      const int *p = candidate.state + META;
      const u8 *cells = (const u8 *)(candidate.state + GRID_OFFSET);
      if (p[0] != META_TAG || p[1] != 58 || p[5] != pairSlot(i & ~1) ||
          p[5] < 0 || p[5] == DOOR_SLOT || (unsigned)candidate.state[8] >= 81)
        return 0;
      for (int j = 0; j < 81; j++)
        if (cells[j] > 9 ||
            (game_DRAW_STARTPNL[j] && cells[j] != game_DRAW_BOXPNL[j]))
          return 0;
      return 1;
    }
  }
  if (i >= EXTRA_PAIR) {
    if (i >= PAIR_LIMIT || candidate.state[META] != META_TAG ||
        candidate.state[META + 5] != pairSlot(i & ~1))
      return 0;
    int m = candidate.state[0];
    return m == TALK || m == CHOOSE || m == LOOK || m == EXPLORE;
  }
  if (i >= NODE_PAIR) {
    return candidate.state[LEN(candidate.state) - 1] == (i - NODE_PAIR) / 2 + 1;
  }
  if (i >= DOOR_PAIR)
    return chapter == HALL && candidate.state[0] == CHOOSE && next > HALL_OP &&
           next <= A11B_OP && ops[next - 1].code == 48 &&
           ops[next - 1].value == 3;
  return 1;
}
static int scanPair(int first) {
  int slot = -1;
  for (int i = first; i < first + 2; i++)
    if (readSlot(i) && (slot < 0 || candidate.serial > latest.serial)) {
      latest = candidate;
      slot = i;
    }
  return slot;
}
static void describeSlot(int index, const Save *s) {
  const int *p = s->state + META;
  SlotInfo item = {1, -1, s->state[0], 0, 0, 0};
  if (p[0] == META_TAG) {
    if ((unsigned)p[1] < LEN(nodes))
      item.node = p[1];
    item.order = p[2];
    item.day = p[3];
    item.minute = p[4];
    if (item.order > lastOrder)
      lastOrder = item.order;
  }
  catalog[index] = item;
}
static void rankSlots(void) {
  recentSlot = -1;
  nextAuto = MANUAL_COUNT;
  for (int i = 0; i < RETURN_SLOT; i++) {
    if (catalog[i].valid &&
        (recentSlot < 0 || catalog[i].order > catalog[recentSlot].order))
      recentSlot = i;
    if (i >= MANUAL_COUNT && catalog[nextAuto].valid &&
        (!catalog[i].valid || catalog[i].order < catalog[nextAuto].order))
      nextAuto = i;
  }
}
static void scanCatalog(void) {
  memset(catalog, 0, sizeof catalog);
  for (int i = 0; i < SLOT_COUNT; i++)
    if (scanPair(slotPair(i)) >= 0)
      describeSlot(i, &latest);
  rankSlots();
  catalogReady = 1;
}
static void captureState(Save *dest) {
  memset(dest, 0, sizeof *dest);
  dest->version = stageTag(stage);
  transfer(dest, 0);
  for (int i = 1; i < LEN(ch); i++)
    if (ch[i].id && ch[i].wave.looping && !ch[i].stop) {
      dest->loop[i] = ch[i].id;
      dest->volume[i] = ch[i].target;
    }
}
static int writePair(int first) {
  int index = pairSlot(first);
  if ((first & 1) || first < 0 || first >= PAIR_LIMIT)
    return 0;
  if (index >= 0 && !storyPoint())
    return 0;
  if (!safePoint())
    return 0;
  int previous = scanPair(first);
  if (mode == ENDING && replayNode >= 0 && first == flowSlot(replayNode))
    candidate = endingReplay;
  else
    captureState(&candidate);
  candidate.serial = previous < 0 ? 1 : latest.serial + 1;
  if (index >= 0) {
    int *p = candidate.state + META;
    p[0] = META_TAG;
    p[1] = currentNode();
    p[2] = ++lastOrder;
#ifdef __3DS__
    u64 minutes = osGetTime() / 60000;
    p[3] = minutes / 1440;
    p[4] = minutes % 1440;
#endif
    p[5] = index;
    if (mode == MACHINE) {
      u8 *cells = (u8 *)(candidate.state + GRID_OFFSET);
      for (int j = 0; j < 81; j++)
        cells[j] = grid[j];
    }
  } else if (first >= NODE_PAIR) {
    candidate.state[LEN(candidate.state) - 1] = 1 + (first - NODE_PAIR) / 2;
    candidate.state[LEN(candidate.state) - 2] = mode == ENDING;
  }
  candidate.checksum = checkSave(&candidate);
  u32 expected = candidate.checksum;
  int slot = previous == first ? first + 1 : first;
  Handle file;
  u32 put = 0;
  Result err =
      FSUSER_OpenFileDirectly(&file, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""),
                              fsMakePath(PATH_ASCII, saveName(slot)),
                              FS_OPEN_WRITE | FS_OPEN_CREATE, 0);
  if (R_FAILED(err)) {
    char msg[80];
    int len = snprintf(msg, sizeof msg, "sd-write-failed %08x", (unsigned)err);
    svcOutputDebugString(msg, len);
    return 0;
  }
  int ok = R_SUCCEEDED(FSFILE_Write(file, &put, 0, &candidate, sizeof candidate,
                                    FS_WRITE_FLUSH)) &&
           put == sizeof candidate;
  FSFILE_Close(file);
  if (!ok || !readSlot(slot) || candidate.checksum != expected)
    return 0;
  if (index >= 0) {
    describeSlot(index, &candidate);
    rankSlots();
  }
  return 1;
}
static int autoRecord(void) {
  if (!storyPoint() || !safePoint())
    return 0;
  if (!catalogReady)
    scanCatalog();
  if (writePair(slotPair(nextAuto)))
    return 1;
  saveNotice = 62;
  noticeFrames = 100;
  return 0;
}
static int writeSave(void) { return writePair(MANUAL_PAIR); }
static int doorRecorded;
static void saveDoor(void) {
  pendingDoorSave = 0;
  if (stage != HALL || mode != CHOOSE || question != 3)
    return;
  doorRecorded = writePair(DOOR_PAIR);
  if (!doorRecorded) {
    saveNotice = 726;
    noticeFrames = 110;
  }
}
static int restoreLoaded(int first) {
  pendingDoorSave = 0;
  delay = waitTrack = fade[0] = fade[1] = 0;
  fromPicture = -1;
  for (int i = 1; i < LEN(ch); i++)
    stopChannel(i);
  replayNode = -1;
  transfer(&latest, 1);
  // Legacy imports of A01e pages 60-61 skipped the 60-frame dual-screen
  // fade-in. These five lines share one lit shot. Leave intentional black
  // screens before the door opens and on the following cut untouched.
  if (stage == STAIRS && mode == TALK && line >= STAIRS_LINE + 11 &&
      line < STAIRS_LINE + 16 && picture >= SCENE_BANK && picture == secondary &&
      shade[0] == -255 && shade[1] == -255)
    shade[0] = shade[1] = 0;
  if (stage == WORLD) {
    restoreDecks();
    restoreEndings();
    if (mode == MACHINE) {
      device = MINI_A51_ANAGRAM;
      int cursor = cur;
      resetDevice();
      if (pairSlot(first) >= 0) {
        const u8 *cells = (const u8 *)(latest.state + GRID_OFFSET);
        for (int j = 0; j < 81; j++)
          grid[j] = cells[j];
        cur = cursor;
      }
    }
  }
  lastNode = currentNode();
  doorRecorded = first == DOOR_PAIR;
  historyPage = menuOpen = bagOpen = pickup = dragging = 0;
  panStart = -1;
  if (!historyCount && mode == TALK)
    history[historyCount++] = line;
  mapOpen = saveMenu = noticeFrames = nextOffset = 0;
  if (mode == EXPLORE)
    explore();
  if (mode == LOOK)
    look();
  for (int i = 1; i < LEN(ch); i++)
    if (latest.loop[i])
      cue(latest.loop[i], latest.volume[i], 0);
  // Old manual saves at this prompt predate the separate checkpoint.
  if (first == MANUAL_PAIR && mode == CHOOSE && stage == HALL && question == 3)
    pendingDoorSave = 1;
  restoring = 1;
  play();
  restoring = 0;
  dirty = 1;
  return 1;
}
static int resumePair(int first) {
  return scanPair(first) >= 0 && restoreLoaded(first);
}
// Validate the destination before writing a return point. Holding the target
// separately also permits a second trip back to the point just left.
static int travelTo(int first) {
  if (scanPair(first) < 0)
    return 0;
  if (storyPoint()) {
    static Save target;
    target = latest;
    if (!writePair(RETURN_PAIR))
      return -1;
    latest = target;
  }
  return restoreLoaded(first);
}
static int resumeGame(void) { return resumePair(MANUAL_PAIR); }
static void resumeDoor(void) {
  if (!resumePair(DOOR_PAIR)) {
    saveNotice = 725;
    noticeFrames = 90;
  }
}
