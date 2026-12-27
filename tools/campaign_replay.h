// Exercise the same confirmation and cancellation path as the controller.
static int restored[LEN(nodes)];
static void replayKnown(void) {
  chartScan = 0;
  scanNodes();
  for (int i = 0; i < LEN(nodes); i++) {
    int before = currentNode(), oldPc = pc;
    chartInput(KEY_SELECT);
    chartCursor = i;
    chartInput(KEY_A);
    assert(chart && confirming == !!known[i]);
    if (known[i])
      chartInput(KEY_B);
    chartInput(KEY_B);
    assert(!chart && !confirming && currentNode() == before && pc == oldPc);
    if (!known[i])
      continue;
    chartInput(KEY_SELECT);
    chartCursor = i;
    chartInput(KEY_A);
    chartInput(KEY_A);
    assert(!chart && known[i] && currentNode() == i && safePoint());
    if (exportQA) {
      assert(scanPair(flowSlot(i)) >= 0 && sizeof(Save) == 16484);
      char path[120];
      snprintf(path, sizeof path,
               "local/qa/doors/user/sdmc/native999-test-replay-flow-%02d-0.bin",
               i);
      FILE *f = fopen(path, "wb");
      assert(f);
      assert(fwrite(&latest, sizeof latest, 1, f) == 1);
      assert(fclose(f) == 0);
    }
    restored[i] = 1;
  }
}
// Use the title screen's three entry scripts to sample the opening nodes.
// They are separate smoke tests, independent of solving the cabin.
static void openingNodes(void) {
  for (int i = 0; i < 3; i++) {
    if (i == 0)
      mode = PLAY;
    if (i == 1)
      startroom();
    if (i == 2)
      startStairs();
    for (int j = 0; j < 5000 && !known[i]; j++) {
      delay = waitTrack = 0;
      if (mode == TALK)
        mode = PLAY;
      run();
      rememberNode();
      if (mode == GUIDE) {
        mapOpen = 0;
        mode = PLAY;
      }
      if (mode != PLAY && mode != TALK)
        break;
    }
    if (!known[i])
      fprintf(stderr, "Opening node %d mode=%d stage=%d pc=%d\n", i, mode,
              stage, pc);
    assert(known[i]);
  }
}
static void campaignChecks(void) {
  memset(earned, 0, sizeof earned);
  memset(coverage, 0, sizeof coverage);
  int runs = 0;
  verifySave = 1;
  for (int first = 0; first < 2; first++)
    for (int second = 0; second < 3; second++)
      for (int last = 0; last < 3; last++) {
        if (second == 2 && last != 1)
          continue;
        int expected = last == 0                   ? EP_ABAD
                       : last == 1                 ? EP_CED1
                       : first == 1 && second == 1 ? EP_PREB
                                                   : EP_BBAD;
        assert(completeRoute(first, second, last, 0) == expected);
        runs++;
      }
  replayKnown();
  // New player with no previous ending saves.
  resetTestSlots();
  memset(known, 0, sizeof known);
  memset(earned, 0, sizeof earned);
  assert(completeRoute(0, 0, 0, 1) == EP_PREA);
  assert(known[62] && !known[44] && !known[61] && !known[53]);
  assert(completeRoute(1, 1, 2, 0) == EP_PREB);
  memset(earned, 0, sizeof earned);
  chartScan = 0;
  scanNodes();
  assert(earned[3] && !earned[1]);
  assert(completeRoute(0, 0, 0, 1) == EP_AED3);
  assert(known[53] && known[55] && known[58] && known[59] && known[61]);
  replayKnown();
  for (int i = 0; i < LEN(nodes); i++) {
    if (!restored[i])
      fprintf(stderr, "Missing chart replay %d\n", i);
    assert(restored[i]);
  }
  puts("Controller cancel, confirm and checkpoint restore: 63/63");
  assert(resumePair(flowSlot(58)) && mode == MACHINE &&
         device == MINI_A51_ANAGRAM);
  for (int i = 0; i < 81; i++)
    assert(grid[i] == (game_DRAW_STARTPNL[i] ? game_DRAW_BOXPNL[i] : 0));
  int cell = 0;
  while (cell < 81 && game_DRAW_STARTPNL[cell])
    cell++;
  assert(cell < 81);
  cur = cell;
  enterDigit(5);
  assert(writePair(slotPair(10)) && travelTo(flowSlot(16)) == 1);
  assert(travelTo(RETURN_PAIR) == 1 && mode == MACHINE && cur == cell &&
         grid[cell] == 5);
  assert(resumePair(flowSlot(58)) && !grid[cell]);
  assert(resumePair(slotPair(10)) && mode == MACHINE && grid[cell] == 5 &&
         cur == cell);
  assert(resumePair(flowSlot(61)) && mode == TALK && world.id == EP_AED3);
  assert(resumePair(flowSlot(16)) && mode == CHOOSE &&
         question == QUESTION_M20A);
  assert(resumePair(flowSlot(27)) && mode == CHOOSE &&
         question == QUESTION_M30A);
  assert(resumePair(flowSlot(35)) && mode == TALK && world.id == EP_M40A);
  moveTo(&direction.camera[0], 192, 30);
  directionTick(0);
  int savedPos = direction.camera[0].value;
  assert(writeSave());
  memset(&direction, 0, sizeof direction);
  assert(resumeGame() && direction.camera[0].value == savedPos &&
         direction.camera[0].left == 29);
  directionTick(1);
  assert(direction.camera[0].value == 192);
  assert(resumePair(flowSlot(6)) && mode == EXPLORE && !world.v[decks[1].map]);
  assert(resumePair(flowSlot(8)) && mode == EXPLORE && world.v[decks[1].map]);
  assert(writeSave() && writeSave());
  corruptSlot(saveName(scanPair(MANUAL_PAIR)));
  assert(resumeGame() && world.node == 8 && world.v[decks[1].map]);
  printf("Save: verified unlocks, cold scan, room, choices, replay, "
         "corrupted-slot fallback\n");
  for (int i = 0; i < MANUAL_COUNT; i++) {
    assert(resumePair(flowSlot(i % 2 ? 8 : 6)));
    assert(writePair(slotPair(i)));
  }
  for (int j = 0; j < 11; j++) {
    assert(resumePair(flowSlot(j % 2 ? 8 : 6)) && autoRecord());
    assert(recentSlot == MANUAL_COUNT + j % AUTO_COUNT);
  }
  lastOrder = 0;
  scanCatalog();
  assert(recentSlot == MANUAL_COUNT + 2 && nextAuto == MANUAL_COUNT + 3);
  for (int i = 0; i < MANUAL_COUNT; i++) {
    assert(resumePair(slotPair(i)) && currentNode() == (i % 2 ? 8 : 6));
  }
  assert(resumePair(flowSlot(8)));
  int here = pc;
  failNextWrite = 1;
  assert(travelTo(flowSlot(6)) == -1 && pc == here && currentNode() == 8);
  assert(travelTo(flowSlot(6)) == 1 && currentNode() == 6);
  assert(travelTo(RETURN_PAIR) == 1 && pc == here && currentNode() == 8);
  assert(travelTo(RETURN_PAIR) == 1 && currentNode() == 6);
  char invalid[100];
  strcpy(invalid, saveName(scanPair(slotPair(recentSlot))));
  corruptSlot(invalid);
  scanCatalog();
  assert(recentSlot == MANUAL_COUNT + 1);
  assert(resumePair(slotPair(recentSlot)) && currentNode() == 8);
  assert(resumePair(slotPair(MANUAL_COUNT + 2)) && currentNode() == 6);
  puts("12 manual, 4 rotating, corrupt recovery, denied jump, swap, partial "
       "grid OK");
  int covered = 0;
  for (int j = 6; j < LEN(nodes); j++)
    if (j != 10) {
      if (!coverage[j])
        printf("missing checkpoint %d\n", j);
      else
        covered++;
    }
  printf("%d door paths + three consecutive plays: 6 endings, %d/56 campaign "
         "nodes\n",
         runs, covered);
  assert(covered == 56);
}
