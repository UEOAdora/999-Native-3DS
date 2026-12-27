#include "../src/test_routes.h"
static void start(int first, int path) {
  pages = 0;
  stopAtWard = 1;
  memset(visits, 0, sizeof visits);
  memset(hallVar, 0, sizeof hallVar);
  hallVar[path ? ROUTE_B : ROUTE_A] = 1;
  stage = path ? B11B : A11B;
  pc = 1;
  var[BOOK_FLAG] = var[PASS] = 1;
  worldBegin(first);
  advance();
}
static void roomRoute(const int *steps, int count) {
  for (int j = 0; j < count; j++) {
    if (!apply(steps[j])) {
      printstate();
      printf("step %d cmd %d\n", j, steps[j]);
      abort();
    }
    advance();
    assert(mode != ERROR);
  }
}
static void press(int i, int action) {
  assert(mode == MACHINE && i >= 0 && i < deviceSize());
  cur = i;
  machineStep(action);
}
static void setupMachine(int d, int arg) {
  device = d;
  deviceParam = arg;
  mode = MACHINE;
  world.v[WV_FLASH_RESULT] = 0;
  resetDevice();
}
static void passed(void) { assert(mode == PLAY && world.v[WV_FLASH_RESULT]); }
#include "device_replay.h"
static void deviceChecks(void) {
  const int tests[] = {
      MINI_A31_TELEGRAPH,      MINI_A31_HELM,           MINI_A32_MORSE,
      MINI_A41_PASSWORD,       MINI_A42_MORSE,          MINI_A42_HELM,
      MINI_A12_INPUTDEVICE,    MINI_A21_INPUTDEVICE,    MINI_A32_INPUTDEVICE,
      MINI_C21_INPUTDEVICE,    MINI_A21_LUCYJOHN,       MINI_B21_LIGHTSOUT,
      MINI_A42_CROSS,          MINI_A42_NONARYGAME,     MINI_A41_CYLINDERLOCK,
      MINI_A41_BOOKSHELF,      MINI_C31_PANEL,          MINI_B31_GEAR,
      MINI_B32_LOCKINGDEVICE1, MINI_B32_LOCKINGDEVICE2, MINI_C32_BRAINWAVES1,
      MINI_C32_BRAINWAVES2,    MINI_B32_OSHIGURUMA};
  for (int j = 0; j < LEN(tests); j++)
    for (int rnd = 0; rnd < (tests[j] == MINI_A42_NONARYGAME ? 4 : 1); rnd++) {
      setupMachine(tests[j], tests[j] == MINI_B32_OSHIGURUMA ? 50 : rnd);
      const int *answer;
      if (signalLength(&answer) || devicePin() >= 0) {
        press(0, 1);
        assert(wrong && mode == MACHINE);
        resetDevice();
      }
      int sum = weight(0) + weight(1);
      assert(solve(device));
      passed();
      if (device == MINI_A21_LUCYJOHN)
        assert(sum == weight(0) + weight(1));
      if (device == MINI_C32_BRAINWAVES1 || device == MINI_C32_BRAINWAVES2)
        for (int i = 0; i < 4; i++)
          assert(areaPower(i, 0) == areaPower(i, 1));
    }
  puts("DS devices: validation, reset, number, switch, grouping, cart and "
       "sequence checks passed");
}
static void sudoku(void) {
  for (int i = 0; i < 81; i++) {
#ifdef CAMPAIGN_RUN
    worldInput(worldTouch(72 + 22 * (i % 9), 17 + 22 * (i / 9)));
    assert(cur == i);
    worldInput(worldTouch(290, 104));
    assert(grid[i] == (game_DRAW_STARTPNL[i] ? game_DRAW_BOXPNL[i] : 0));
    worldInput(worldTouch(29, 17 + 22 * (game_DRAW_BOXPNL[i] - 1)));
#else
    if (game_DRAW_STARTPNL[i])
      press(i, 1);
    else
      for (int j = 0; j < game_DRAW_BOXPNL[i]; j++)
        press(i, 0);
#endif
    assert(grid[i] == game_DRAW_BOXPNL[i]);
    if (mode == PLAY)
      break;
  }
  passed();
  assert(world.node == 59);
  advance();
  assert(mode == ENDING && world.id == EP_AED3);
}
static void checks(void) {
  setbuf(stdout, NULL);
  assert(LEN(nodes) == 63 && LEN(flowHeads) == 9 && LEN(records) == 15);
  int seenNode[LEN(nodes)] = {1};
  for (int k = 0; k < LEN(nodes); k++)
    for (int j = 0; j < LEN(nodes); j++)
      if (seenNode[j]) {
        for (int d = -1; d <= 1; d += 2)
          seenNode[chartMove(j, d, 0)] = seenNode[chartMove(j, 0, d)] = 1;
      }
  for (int i = 0; i < LEN(nodes); i++)
    assert(seenNode[i]);
  for (int mask = 0; mask < 16; mask++) {
    memset(&world, 0, sizeof world);
    int count = 0;
    for (int j = 0; j < 4; j++)
      world.v[decks[j].map] = !!(mask & (1 << j));
    restoreDecks();
    restoreDecks();
    for (int j = 0; j < 4; j++)
      for (int i = 0; i < decks[j].count; i++) {
        assert(world.v[decks[j].flags[i]] == !!(mask & (1 << j)));
        count++;
      }
    assert(count == 15);
    int value = 0;
    assert(worldCall(F_Call_LostFiles, 0, 0, 0, 0, &value));
    for (int j = 0; j < 4; j++)
      assert(!world.v[decks[j].map]);
  }
  puts(
      "Chart: 63 reachable nodes, 16 deck combinations, 15 markers, LostFiles");
  int n = 0;
  for (int i = 0; i < LEN(episodes); i++)
    if (episodes[i].pass >= 0) {
      start(episodes[i].id, 0);
      if (mode != EXPLORE)
        printstate();
      assert(mode == EXPLORE && nopt > 0 && world.node == episodes[i].node);
      n++;
    }
  assert(n == 15);
  puts("15 rooms initialized");
  start(EP_A11, 0);
  roomRoute(viaFour, LEN(viaFour));
  assert(world.id == EP_A12);
  roomRoute(kitchen, LEN(kitchen));
  assert(world.id == EP_M20A && world.node == 15 && world.v[decks[1].map]);
  puts("4 to ward OK");
  start(EP_B11, 1);
  roomRoute(viaFive, LEN(viaFive));
  assert(world.id == EP_B12);
  roomRoute(casinoRoute, LEN(casinoRoute));
  assert(world.id == EP_M20A && world.node == 15 && world.v[decks[1].map]);
  puts("5 to ward OK");
  int dest[] = {EP_A21, EP_B21, EP_C21, EP_A31, EP_C31, EP_B31};
  for (int j = 0; j < 6; j++) {
    branch = j % 3;
    start(j < 3 ? EP_M20A : EP_M30A, 0);
    stopAtWard = 0;
    advance();
    if (mode != EXPLORE || world.id != dest[j])
      printstate();
    assert(mode == EXPLORE && world.id == dest[j]);
  }
  puts("M20a and M30a route choices reached all six rooms");
  deviceChecks();
  const int ends[] = {EP_PREA, EP_AED3, EP_ABAD, EP_PREB, EP_BBAD, EP_CED1};
  for (int i = 0; i < 6; i++) {
    start(ends[i], 0);
    assert(mode == ENDING && world.v[endingVars[i]]);
  }
  earned[3] = 1;
  start(EP_A11, 0);
  assert(world.v[WV_NOVEL_ED_B1] && !world.v[decks[1].map]);
  earned[3] = 0;
  start(EP_AED1, 0);
  assert(mode == MACHINE && device == MINI_A51_ANAGRAM && world.node == 58);
  sudoku();
  puts("6 ending segments + DS final puzzle -> epilogue passed");
}
