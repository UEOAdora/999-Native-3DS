// One launch per ending, then one final launch for all ending/node pairs.
// The opening and every later launch share the isolated A01 test profile.
static const int matrixRoutes[][5] = {
    {0, 0, 0, 1, 0}, {1, 1, 2, 0, 3}, {0, 0, 0, 1, 1},
    {0, 1, 0, 0, 2}, {0, 0, 2, 0, 4}, {1, 2, 1, 0, 5}};

static int matrixKnown(void) {
  int n = 0;
  for (int i = 0; i < LEN(nodes); i++)
    n += !!known[i];
  return n;
}

static void matrixJump(int n) {
  button(KEY_SELECT);
  assert(chart && !confirming && known[n]);
  chartCursor = n;
  button(KEY_A);
  assert(chart && confirming);
  button(KEY_A);
  assert(!chart && !confirming && currentNode() == n && safePoint());
  if (mode == EXPLORE)
    assert(nopt > 0);
  if (mode == MACHINE) {
    assert(n == 58 && device == MINI_A51_ANAGRAM);
    for (int j = 0; j < 81; j++)
      assert(grid[j] == (game_DRAW_STARTPNL[j] ? game_DRAW_BOXPNL[j] : 0));
  }
  displayQA(NULL);
}

static void matrixRoute(const int *r) {
  matrixJump(4);
  assert(mode == CHOOSE && question == 3 && stage == HALL && var[PASS]);
  verifySave = 1;
  routeFromDoor(r[0], r[1], r[2], r[3]);
  qaLog("route", r[4], endingIndex(), matrixKnown());
  assert(mode == ENDING && endingIndex() == r[4] && earned[r[4]]);
  displayQA(NULL);
}

static void matrixLocks(int end) {
  int before = pc, blocked = 0;
  for (int i = 0; i < LEN(nodes); i++) {
    button(KEY_SELECT);
    assert(chart);
    chartCursor = i;
    button(KEY_A);
    assert(chart && confirming == !!known[i]);
    if (confirming)
      button(KEY_B);
    else
      blocked++;
    button(KEY_B);
    assert(!chart && !confirming && mode == ENDING && pc == before &&
           endingIndex() == end);
  }
  qaLog("locks", end, blocked, matrixKnown());
}

static void matrixAll(void) {
  assert(matrixKnown() == LEN(nodes));
  // Compare every landing against loading that same checkpoint directly
  // from the title. This includes the inventory, room flags and VM stack.
  static Save reference, actual;
  verifySave = 0;
  for (int n = 0; n < LEN(nodes); n++) {
    resetTitle();
    assert(resumePair(flowSlot(n)) && currentNode() == n);
    captureState(&reference);
    for (int e = 0; e < LEN(endNodes); e++) {
      assert(resumePair(flowSlot(endNodes[e])));
      advance();
      assert(mode == ENDING && endingIndex() == e);
      matrixJump(n);
      captureState(&actual);
      if (memcmp(reference.state, actual.state, sizeof actual.state)) {
        for (int j = 0; j < LEN(actual.state); j++)
          if (reference.state[j] != actual.state[j]) {
            qaLog("mismatch", e, n, j);
            break;
          }
        assert(0);
      }
      qaLog("landing", e, n, mode);
    }
  }
  // Continue from each ending to the first door and play a different route.
  static const int next[] = {1, 3, 4, 5, 2, 3};
  for (int e = 0; e < LEN(endNodes); e++) {
    verifySave = 0;
    assert(resumePair(flowSlot(endNodes[e])));
    advance();
    assert(mode == ENDING && endingIndex() == e);
    matrixRoute(matrixRoutes[next[e]]);
    assert(endingIndex() != e);
    qaLog("continue", e, endingIndex(), matrixKnown());
  }
  qaLog("matrix-passed", LEN(endNodes), LEN(nodes), matrixKnown());
}

static void matrixQA(void) {
  audio = 0;
  assert(worldReady && mode == TITLE && known[0] && known[1] && known[4]);
  int count = 0;
  for (int i = 0; i < LEN(earned); i++)
    count += !!earned[i];
  qaLog("cold", count, matrixKnown(), recentSlot);
  for (int i = 0; i < LEN(matrixRoutes); i++) {
    int e = matrixRoutes[i][4];
    assert(!!earned[e] == (i < count) && !!known[endNodes[e]] == (i < count));
  }
  if (count < LEN(matrixRoutes)) {
    matrixRoute(matrixRoutes[count]);
    matrixLocks(endingIndex());
    qaLog("restart", count + 1, endingIndex(), matrixKnown());
  } else {
    matrixAll();
  }
  while (aptMainLoop())
    gspWaitForVBlank();
}
