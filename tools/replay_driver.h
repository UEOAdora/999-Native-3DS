static int storyChoices, door, coverage[LEN(nodes)], verifySave;
static int pages, stopAtWard = 1, branch, third = -1, visits[LEN(questions)];
static void advance(void) {
  for (int i = 0; i < 20000; i++) {
#ifdef MATRIX_RUN
    film = -1;
    startFilm = 0;
    stageTick(1);
    for (int j = 0; j < 2; j++)
      if (fade[j]) {
        fade[j] = 0;
        shade[j] = fadeGoal[j];
      }
#elif defined(CAMPAIGN_RUN)
    campaignVisit();
#endif
    if (verifySave && mode != PLAY)
      rememberNode();
    if (stage == WORLD && mode != PLAY && world.node >= 0 &&
        world.node < LEN(nodes))
      coverage[world.node] = 1;
    if (stopAtWard && mode == TALK && world.id == EP_M20A)
      return;
    if (mode == INTERLUDE)
      assert(confirmInterlude(1));
    if (mode == CREDITS)
      mode = PLAY;
    if (mode == TALK) {
      mode = PLAY;
      pages++;
    }
    if (mode == CHOOSE) {
      int seen = visits[question]++;
      int n = questions[question].count;
      if (seen > 20) {
        printf("cyclic q=%d\n", question);
        mode = ERROR;
        return;
      }
      int pick = question == QUESTION_M20A       ? 0
                 : question == QUESTION_M20A + 1 ? branch
                 : question == QUESTION_M30A     ? (third < 0 ? branch : third)
                                                 : seen % n;
      if (storyChoices && (question == 22 || question == 24 || question == 25))
        pick = 1;
      if (stage == HALL && question == 3)
        pick = door;
      answerQuestion(pick);
    }
    if (mode == INVENTORY)
      explore();
    if (mode != PLAY)
      return;
    stageTick(1);
    delay = waitTrack = 0;
    run();
#ifndef MATRIX_RUN
    // Offline playback skips elapsed frames, including the final fade tick.
    for (int j = 0; j < 2; ++j)
      if (fade[j]) {
        shade[j] = fadeGoal[j];
        fade[j] = 0;
        if (!j) fromPicture = -1;
      }
#endif
  }
  mode = ERROR;
}
static void printstate(void) {
  printf("id=%d node=%d view=%d mode=%d pc=%d pages=%d deck=%d hand=%d items",
         world.id, world.node, world.view, mode, pc, pages,
         world.v[decks[1].map], world.hand);
  for (int j = 0; j < LEN(roomItems); j++)
    if (world.bag[j] == 1)
      printf(" %d", roomItems[j].key);
  printf(" acts");
  if (mode == EXPLORE)
    for (int j = 0; j < nopt; j++)
      printf(" %d", options[j]);
  if (mode == MACHINE)
    printf(" device=%d", device);
  puts("");
}
static int apply(int cmd) {
  if (mode == MACHINE) {
    if (cmd == -9999 && device == MINI_B11_PIANO) {
      for (int j = 0; j < 16 && mode == MACHINE; j++)
        for (int i = 0; i < 8; i++)
          if (wSND_ALLOC_KEYBOARD[i] == wANSWER[j]) {
            cur = i;
            machineStep(0);
            break;
          }
      return mode == PLAY;
    }
    if (cmd < 0 || cmd >= 20 || cmd % 10 >= deviceSize())
      return 0;
    cur = cmd % 10;
    machineStep(cmd / 10);
    return 1;
  }
  if (mode != EXPLORE)
    return 0;
#if defined(CAMPAIGN_RUN) && !defined(MATRIX_RUN)
  if (cmd < 0 || cmd >= 50000)
    return campaignItem(cmd);
#endif
  if (cmd < 0) {
    if (worldItem(-cmd) != 1)
      return 0;
    world.hand = -cmd;
    return 1;
  }
  if (cmd >= 50000 && cmd < 100000) {
    int key = cmd - 50000;
    if (worldItem(key) != 1)
      return 0;
    world.inspect = 1;
    worldAction(roomItems[itemSlot(key)].start);
    return 1;
  }
  if (cmd >= 100000) {
    int a = (cmd - 100000) / 10000, b = (cmd - 100000) % 10000;
    if (worldItem(a) != 1 || worldItem(b) != 1)
      return 0;
    worldCombine(a, b);
    return !bagError;
  }
  for (int j = 0; j < nopt; j++)
    if (options[j] == cmd) {
      worldAction(roomActions[cmd].start);
      return 1;
    }
  return 0;
}
#include "world_checks.h"
// Route playback starts at the script for the first door decision.
// No stage passes, items, room flags or story flags are granted by this test.
#include "room_routes.h"
static int go(const int *list, int count) {
  int before = world.room;
  for (int j = 0; j < count; j++) {
    // Optional conversations move the player automatically in these two scenes.
    if (world.room == EP_A31 && storyChoices && j == 18)
      j = 20;
    int cmd = world.room == EP_A32 && j == 9 && storyChoices ? 577 : list[j];
    memset(visits, 0, sizeof visits);
    if (!apply(cmd)) {
      printf("step=%d cmd=%d ", j, cmd);
      printstate();
      return 0;
    }
    advance();
    for (int t = 0; t < 6 && mode == MACHINE && world.room == before; t++) {
      assert(solve(device));
      advance();
    }
    if (world.room != before)
      break;
    if (mode == ERROR) {
      printstate();
      return 0;
    }
  }
  return world.room != before;
}
static int routeFromDoor(int first, int second, int last, int story) {
  lastNode = replayNode = -1;
  pages = 0;
  door = first;
  stopAtWard = 0;
  branch = second;
  third = last;
  storyChoices = story;
  memset(visits, 0, sizeof visits);
  pendingDoorSave = 0;
  advance();
  assert(mode == EXPLORE && world.room == (first ? EP_B11 : EP_A11));
  if (first) {
    roomRoute(viaFive, LEN(viaFive));
    roomRoute(casinoRoute, LEN(casinoRoute));
  } else {
    roomRoute(viaFour, LEN(viaFour));
    roomRoute(kitchen, LEN(kitchen));
  }
  for (int n = 0; n < 8 && mode == EXPLORE; n++)
    assert(traverse());
  if (mode == MACHINE && device == MINI_A51_ANAGRAM)
    sudoku();
  if (mode != ENDING)
    printstate();
  assert(mode == ENDING);
  int end = endingIndex();
  assert(end >= 0 && world.v[endingVars[end]]);
  assert(coverage[endNodes[end]]);
  if (verifySave)
    assert(known[endNodes[end]] && earned[end]);
  return world.id;
}
static int completeRoute(int first, int second, int last, int story) {
  startHall();
  return routeFromDoor(first, second, last, story);
}
