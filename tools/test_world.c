// Test drive the actual interpreter. Actions must be visible and items owned.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "../src/vm.h"
static void cue(int id, int vol, int duration) {}
static void movie(int id) {}
static void adjustMusic(int v, int t) {}
static void adjust(int id, int v, int t) {}
#include "test_save.h"
#include "replay_driver.h"
static int exportQA;
#include "campaign_replay.h"
// Compare indexed traversal with the original full scan, including views
// changed by scripts and temporarily hidden pick-ups. Keep this host-only.
static void checkIndexes(void) {
  int checks = 0, totalLayers = 0, maxLayers = 0, maxActions = 0;
  for (int i = 0; i < LEN(roomViews); i++) {
    int n = 0, j = layerStart(i);
    for (int k = 0; k < LEN(roomLayers); k++)
      if (roomLayers[k].pic == i) {
        assert(j == k);
        n++;
        j = nextLayer[j];
      }
    assert(j == -1);
    totalLayers += n;
    if (n > maxLayers)
      maxLayers = n;
    world.room = roomViews[i].id;
    world.home = world.view = i;
    for (int pass = 0; pass < 3; pass++) {
      for (int k = 0; k < LEN(roomLayers); k++)
        world.layers[k] = pass == 1 || (pass == 2 && k % 2);
      for (int alt = 0; alt < LEN(roomViews); alt++) {
        if (roomViews[alt].id != world.room)
          continue;
        world.alt[i] = alt == i ? 0 : alt + 1;
        explore();
        int count = 0, expectedBack = -1;
        for (int k = 0; k < LEN(roomActions); k++) {
          RoomAction a = roomActions[k];
          if (a.id != world.room || a.nav < 0 ||
              a.room != roomViews[a.start < 0 ? alt : i].base ||
              !visibleAction(k))
            continue;
          assert(count < nopt && options[count] == k);
          if (a.nav == 3)
            expectedBack = count;
          count++;
        }
        assert(nopt == count && back == expectedBack);
        if (count > maxActions)
          maxActions = count;
        checks++;
      }
    }
    world.alt[i] = 0;
  }
  assert(totalLayers == LEN(roomLayers));
  printf("Index vs full scan: %d views, %d combinations, max %d layers / %d "
         "actions\n",
         LEN(roomViews), checks, maxLayers, maxActions);
}
static void checkSaveVersions(void) {
#ifdef VOICE_EN
  const u32 original[] = {515211079u, 515211079u, 515211079u, 3523466808u,
                          88258070u, 2553597859u, 4285890481u, 3332645263u};
  assert(strstr(saveName(0), "native999-eng-"));
#else
  const u32 original[] = {1808753840u, 1808753840u, 1808753840u, 2017229523u,
                          1832548813u, 2564648710u, 4275137407u, 3979104823u};
#endif
  int fd;
  u32 put;
  assert(!openSlot(&fd, saveName(0), FS_OPEN_CREATE));
  for (int chapter = 0; chapter <= WORLD; chapter++) {
    Save s = {0};
    s.state[2] = chapter;
    assert(stageTag(chapter) == original[chapter]);
    s.version = original[chapter];
    s.checksum = checkSave(&s);
    assert(!storeSlot(fd, &put, &s, sizeof s) && readSlot(0));
    s.version = 3181410559u;
    s.checksum = checkSave(&s);
    assert(!storeSlot(fd, &put, &s, sizeof s));
    assert(readSlot(0) == (chapter < STAIRS && original[0] == 1808753840u));
    s.checksum ^= 1;
    assert(!storeSlot(fd, &put, &s, sizeof s) && !readSlot(0));
    s.version = 42;
    s.checksum = checkSave(&s);
    assert(!storeSlot(fd, &put, &s, sizeof s) && !readSlot(0));
  }
  assert(!compatibleSaveVersion(-1, 3181410559u));
  assert(!compatibleSaveVersion(WORLD + 1, 0));
  resetTestSlots();
  puts("Save versions: expected layout accepted, incompatible records rejected");
}
int main(int argc, char **argv) {
  worldReady = stairsReady = doorsReady = hallReady = 1;
  exportQA = argc == 2 && !strcmp(argv[1], "--export-qa");
  if (argc == 1 || exportQA) {
    checkSaveVersions();
    openingNodes();
    checks();
    campaignChecks();
    checkIndexes();
    return 0;
  }
  int first = atoi(argv[1]);
  if (argc == 3 && argv[2][0] == '@') {
    stopAtWard = 0;
    branch = atoi(argv[2] + 1);
    argc = 2;
  }
  hallVar[first == EP_A11 ? ROUTE_A : ROUTE_B] = 1;
  stage = first == EP_A11 ? A11B : B11B;
  pc = 1;
  var[PASS] = var[BOOK_FLAG] = 1;
  worldBegin(first);
  advance();
  printstate();
  for (int i = 2; i < argc; i++) {
    int act = atoi(argv[i]);
    if (!apply(act)) {
      printf("invalid step %d cmd=%d\n", i - 1, act);
      return 1;
    }
    advance();
    printstate();
  }
  return mode == ERROR;
}
