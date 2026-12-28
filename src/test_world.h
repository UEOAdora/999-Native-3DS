#include "test_routes.h"
static int routeFailure(const char *what, int pos) {
  char msg[148];
  int n = snprintf(msg, sizeof msg,
                   "world-fail %s step=%d mode=%d room=%d pc=%d opts=%d\n",
                   what, pos, mode, world.room, pc, nopt);
  svcOutputDebugString(msg, n);
  stageFail = 1;
  return 0;
}
static int checkDeck(int has) {
  if (!!world.v[decks[1].map] != has)
    return 0;
  for (int j = 0; j < 4; j++)
    for (int i = 0; i < decks[j].count; i++)
      if (!!world.v[decks[j].flags[i]] != (has && j == 1))
        return 0;
  return 1;
}
static u32 testWorldInput(void) {
#ifdef ALT_ROUTE
  const int *steps = viaFive, *second = casinoRoute;
  const int more = LEN(casinoRoute), count = LEN(viaFive), from = 11, to = 13;
#else
  const int *steps = viaFour, *second = kitchen;
  const int more = LEN(kitchen), count = LEN(viaFour), from = 6, to = 8;
#endif
  static int at, checked, shownMachine, stale, prior = -1;
  if (prior != at) {
    prior = at;
    stale = 0;
    if (at >= count) {
      char msg[120];
      int n = snprintf(msg, sizeof msg,
                       "world-step %d mode=%d view=%d cur=%d used=%d pc=%d\n",
                       at, mode, world.view, cur, used, pc);
      svcOutputDebugString(msg, n);
    }
  }
  if (mode != PLAY && mode != TALK && ++stale > 220)
    return routeFailure("stuck", at);
  if (mode == PLAY)
    return 0;
  if (mode == INTERLUDE) {
    if (noticeKind == F_System_MoveIcon) {
      note("world-move");
      return touch(moveX, moveY);
    }
    return KEY_A;
  }
  if (mode == TALK && world.id == EP_M20A && checked == 2) {
    if (at != count + more || world.node != 15 || !known[15] ||
        !known[to + 1] || !checkDeck(1))
      return routeFailure("ward", at);
    note("world-route-ok");
    checked = 3;
  }
  if (checked >= 3) {
    static int visits[LEN(questions)], ward;
#ifdef ALT_ROUTE
    const int branch = 1, next = 21;
#else
    const int branch = 0, next = 18;
#endif
    if (mode == TALK && world.id == EP_M20A && picture >= 0 && revealed > 0 &&
        !ward++) {
      dumpFrame("sdmc:/ward.raw");
    }
    if (mode == CHOOSE) {
      if (question == QUESTION_M20A && checked == 3) {
        if (world.node != 16 || !known[16] || !resumePair(flowSlot(16)) ||
            mode != CHOOSE || question != QUESTION_M20A)
          return routeFailure("second door", at);
        dumpFrame("sdmc:/choice2.raw");
        checked = 4;
      }
      int i = visits[question]++;
      if (i >= 24)
        return routeFailure("cyclic", question);
      int pick = question == QUESTION_M20A ? 0
                 : question == QUESTION_M20A + 1
                     ? branch
                     : i % questions[question].count;
      for (int j = 0; j < 6 && cur != pick; j++)
        button(KEY_DOWN);
      return KEY_A;
    }
    if (mode == EXPLORE) {
      if (checked != 4 || world.node != next || !known[next] ||
          !known[next - 1])
        return routeFailure("room2", at);
      dumpFrame("sdmc:/after-ward.raw");
      button(KEY_R);
      if (mode != RECORDS)
        return routeFailure("records", at);
      button(KEY_RIGHT);
      button(KEY_Y);
      button(KEY_B);
      if (mode != EXPLORE)
        return routeFailure("calc", at);
      if (!resumePair(flowSlot(16)) || question != QUESTION_M20A ||
          !checkDeck(1))
        return routeFailure("choose again", at);
      note("world-ward-ok");
      note("complete");
      stageFail = 1;
      return 0;
    }
  }
  if (mode == TALK)
    return KEY_A;
  if (mode == CHOOSE)
    return KEY_A;
  if (mode == INVENTORY)
    return KEY_B;
  if (mode == EXPLORE && !at && !checked) {
    if (!known[from] || !checkDeck(0))
      return routeFailure("initial", at);
    dumpFrame("sdmc:/investigate.raw");
    checked = 1;
  }
  if (checked == 1 && at == count && mode == EXPLORE) {
    if (world.node != to || !checkDeck(1) || !known[to] || !known[to - 1])
      return routeFailure("transfer", at);
    dumpFrame("sdmc:/next-room.raw");
    if (!writeSave())
      return routeFailure("save", at);
    int saved = pc;
    button(KEY_SELECT);
    dumpFrame("sdmc:/flow.raw");
    if (!chart || chartCursor != to)
      return routeFailure("chart-open", at);
    button(KEY_UP);
    button(KEY_UP);
    button(KEY_A);
    button(KEY_B);
    if (!chart || confirming || pc != saved || chartCursor != from)
      return routeFailure("cancel", at);
    button(KEY_A);
    button(KEY_A);
    if (chart || mode != EXPLORE || world.node != from || !checkDeck(0))
      return routeFailure("prior", at);
    for (int i = 0; i < 3; i++) {
      if (!resumePair(flowSlot(to)) || !checkDeck(1) || !writeSave() ||
          !resumeGame() || !checkDeck(1))
        return routeFailure("map", at);
      if (!resumePair(flowSlot(from)) || !checkDeck(0))
        return routeFailure("earlier", at);
    }
    if (!resumeGame() || pc != saved || world.node != to || !checkDeck(1))
      return routeFailure("manual", at);
    note("world-chart-ok");
    checked = 2;
    shownMachine = 0;
    return 0;
  }
  if (at >= count + more)
    return routeFailure("end", at);
  int cmd = at < count ? steps[at] : second[at - count];
  if (mode == MACHINE) {
    if (!shownMachine++) {
      dumpFrame(checked == 2 ? "sdmc:/second.raw" : "sdmc:/machine.raw");
      button(KEY_L);
    }
    if (cmd == -9999) {
      if (device != MINI_B11_PIANO || used >= 16)
        return routeFailure("piano", at);
      for (int i = 0; i < 8; i++)
        if (wSND_ALLOC_KEYBOARD[i] == wANSWER[used]) {
          if (cur != i)
            return KEY_RIGHT;
          if (used == 15)
            at++;
          return KEY_A;
        }
    }
    if (cmd < 0 || cmd > 12 || cmd % 10 >= deviceSize())
      return routeFailure("machine", at);
    if (cur != cmd % 10)
      return KEY_RIGHT;
    at++;
    return cmd >= 10 ? KEY_X : KEY_A;
  }
  if (mode != EXPLORE)
    return routeFailure("state", at);
  if (cmd < 0 || cmd >= 100000) {
    int a = cmd < 0 ? -cmd : (cmd - 100000) / 10000,
        b = cmd < 0 ? 0 : (cmd - 100000) % 10000;
    button(KEY_L);
    int j = 0;
    while (j++ < nopt && roomItems[options[cur]].key != a)
      button(KEY_RIGHT);
    if (j > nopt || !nopt)
      return routeFailure("missing item", at);
    if (b) {
      button(KEY_X);
      j = 0;
      while (j++ < nopt && roomItems[options[cur]].key != b)
        button(KEY_RIGHT);
      if (j > nopt)
        return routeFailure("combine", at);
    }
    at++;
    return KEY_A;
  }
  for (int j = 0; j < nopt; j++)
    if (options[j] == cmd) {
      // Probe without changing the live flash or selection.
      const Hit *probe;
      for (int y = 25; y < 211; y += 5)
        for (int x = 4; x < 320; x += 5)
          if (roomPick(x, y, &probe) == j) {
            u32 k = touch(x, y);
            if (k == KEY_A && cur == j) {
              at++;
              return k;
            }
          }
      // Arrows have no polygon. Exercise their real controls.
      int nav = roomActions[cmd].nav;
      if (nav >= 1 && nav <= 3) {
        at++;
        return nav == 1 ? KEY_LEFT : nav == 2 ? KEY_RIGHT : KEY_DOWN;
      }
      for (int i = 0; i < extraCount; i++)
        if (extraSlots[i] == j) {
          touch(160, 15);
          u32 k = touch(160, extraTop() + 34 * i + 15);
          if (k == KEY_A && cur == j) {
            at++;
            return k;
          }
        }
      for (int y = 0; y < 240; y++)
        for (int x = 0; x < 320; x++)
          if (roomPick(x, y, &probe) == j && touch(x, y) == KEY_A && cur == j) {
            at++;
            return KEY_A;
          }
      return routeFailure("no touch target", at);
    }
  return routeFailure("unavailable", at);
}
