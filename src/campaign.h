// Shared state of the DS novel and room interpreter. Never save GPU resources.
typedef struct {
  int id, room, node, caller, returnPc, novelPc, specialPc, specialId;
  int home, view, nextMap, hand, inspect;
  int v[W_VARIABLES], alt[LEN(roomViews)], layers[LEN(roomLayers)],
      bag[LEN(roomItems)];
} World;
static World world;
// Only verified completions persist across routes. Inventory, choices and rooms
// always come from the selected checkpoint.
static const int endNodes[] = {62, 61, 34, 44, 46, 52};
static int earned[LEN(endingVars)];
static int endingIndex(void) {
  switch (world.id) {
  case EP_PREA:
    return 0;
  case EP_AED3:
    return 1;
  case EP_ABAD:
    return 2;
  case EP_PREB:
    return 3;
  case EP_BBAD:
    return 4;
  case EP_CED1:
    return 5;
  default:
    return -1;
  }
}
static void pageNode(int at) {
  if (world.id == EP_M40A && at >= REPLAY_M40A && world.node == 32) {
    world.node = 35;
    return;
  }
  int end = endingIndex();
  if (end < 0)
    return;
  int offset[] = {0, REPLAY_AED3, REPLAY_ABAD, 0, REPLAY_BBAD, REPLAY_CED1};
  if (at >= offset[end])
    world.node = endNodes[end];
}
static void restoreEndings(void) {
  for (int i = 0; i < LEN(endingVars); i++)
    if (earned[i])
      world.v[endingVars[i]] = 1;
}
static int previewItem;
static int worldReady, selectedPair = -1, device, deviceParam, recordPage;
static int tile[3], angle[3], playKeys[16], typed[8], used, feedback;
static void worldAnswer(int sel) { world.v[WV____r] = sel; }
static void restoreDecks(void) {
  for (int i = 0; i < LEN(decks); i++) {
    Deck d = decks[i];
    if (world.v[d.map])
      for (int j = 0; j < d.count; j++)
        world.v[d.flags[j]] = 1;
  }
}
static int worldPicture(int key) {
  for (int j = 0; j < LEN(wipeScenes); j++)
    if (wipeScenes[j].scene == key)
      return wipeScenes[j].fn;
  for (int j = 0; j < LEN(worldScenes); j++)
    if (worldScenes[j].scene == key)
      return worldScenes[j].fn;
  return -1;
}
static int viewIndex(int key) {
  for (int j = 0; j < LEN(roomViews); j++)
    if (roomViews[j].id == world.room && roomViews[j].key == key)
      return j;
  return -1;
}
static int actualView(int i) { return world.alt[i] ? world.alt[i] - 1 : i; }
static void setWorldView(int i) {
  world.view = i;
  secondary = roomViews[actualView(i)].tex;
  picture = roomViews[actualView(world.home)].tex;
  fromPicture = -1;
}
static int itemSlot(int key) {
  for (int i = 0; i < LEN(roomItems); i++)
    if (roomItems[i].id == world.room && roomItems[i].key == key)
      return i;
  return -1;
}
static int worldItem(int key) {
  int i = itemSlot(key);
  return i < 0 ? 0 : world.bag[i];
}
static void changeItem(int key, int get) {
  int i = itemSlot(key);
  if (i < 0)
    return;
  // Keep "has ever found" distinct from an item currently held.
  world.bag[i] = get ? 1 : 2;
  if (get)
    world.hand = key;
  else if (world.hand == key)
    world.hand = 0;
}
static void worldBag(void) {
  previewItem = 0;
  mode = INVENTORY;
  nopt = cur = 0;
  selectedPair = -1;
  bagError = 0;
  for (int j = 0; j < LEN(roomItems); j++)
    if (world.bag[j] == 1 && roomItems[j].id == world.room &&
        nopt < LEN(options)) {
      if (world.hand == roomItems[j].key)
        cur = nopt;
      options[nopt++] = j;
    }
}
static void worldAction(int addr) {
  if (addr < 0) {
    int key = -addr;
    for (int i = 0; i < LEN(roomLayers); i++)
      if (roomLayers[i].obj == key)
        world.layers[i] = 0;
    if (itemSlot(key) >= 0) {
      changeItem(key, 1);
      cue(S_SE_GEN_ITEM_GET, 90, 0);
    }
    worldBag();
    return;
  }
  novelCount = group = sp = base = cur = 0;
  spoken = -1;
  pc = addr;
  mode = PLAY;
}
static void worldCombine(int a, int b) {
  for (int i = 0; i < LEN(recipes); i++) {
    Recipe r = recipes[i];
    if (r.id == world.room &&
        ((r.a == a && r.b == b) || (r.a == b && r.b == a))) {
      world.inspect = 1;
      worldAction(r.start);
      return;
    }
  }
  selectedPair = -1;
  bagError = 1;
}
// Build immutable view indices once. Zero denotes an empty list.
// Reverse insertion keeps DS action priority for overlapping touch targets.
static int nextLayer[LEN(roomLayers)], nextAction[LEN(roomActions)];
static int layerHead[LEN(roomViews)], actionHead[512], indexedViews;
static void indexViews(void) {
  if (indexedViews)
    return;
  for (int i = LEN(roomLayers) - 1; i >= 0; i--) {
    int view = roomLayers[i].pic;
    nextLayer[i] = layerHead[view] - 1;
    layerHead[view] = i + 1;
  }
  for (int i = LEN(roomActions) - 1; i >= 0; i--) {
    unsigned key = (unsigned)roomActions[i].room % LEN(actionHead);
    nextAction[i] = actionHead[key] - 1;
    actionHead[key] = i + 1;
  }
  indexedViews = 1;
}
static int layerStart(int view) {
  indexViews();
  return view >= 0 && view < LEN(layerHead) ? layerHead[view] - 1 : -1;
}
static int actionStart(int key) {
  indexViews();
  return actionHead[(unsigned)key % LEN(actionHead)] - 1;
}
static int firstHit[LEN(roomActions)];
static int extraSlots[LEN(options)], extraCount, extraOpen;
static int visibleAction(int i) {
  if (roomActions[i].nav)
    return 1;
  if (requiredView[i] >= 0 &&
      roomViews[actualView(world.view)].key != requiredView[i])
    return 0;
  if (roomActions[i].start < 0) {
    int found = 0;
    for (int j = layerStart(actualView(world.view)); j >= 0; j = nextLayer[j])
      if (roomLayers[j].obj == -roomActions[i].start && world.layers[j])
        found = 1;
    if (!found)
      return 0;
  }
  // Room actions share a view, but may have several disjoint polygons.
  static int nextHit[LEN(roomHits)], indexed;
  if (!indexed) {
    for (int j = 0; j < LEN(roomHits); j++) {
      int fn = roomHits[j].fn;
      nextHit[j] = firstHit[fn];
      firstHit[fn] = 1 + j;
    }
    indexed = 1;
  }
  for (int j = firstHit[i] - 1; j >= 0; j = nextHit[j] - 1) {
    Hit h = roomHits[j];
    if (h.view == actualView(world.view) &&
        (h.layer < 0 || world.layers[h.layer]))
      return 1;
  }
  return !firstHit[i];
}
static void explore(void) {
  spoken = -1;
  novelCount = 0;
  menuOpen = 0;
  world.inspect = 0;
  mode = EXPLORE;
  extraCount = extraOpen = 0;
  back = -1;
  nopt = 0;
  shade[0] = shade[1] = fade[0] = fade[1] = 0;
  memset(cast, 0, sizeof cast);
  setWorldView(world.view);
  // Placed pickups follow the changed image, scripts keep the original view.
  // Merge both lists in script order, including the case of a hash collision.
  int base = roomViews[world.view].base,
      shown = roomViews[actualView(world.view)].base;
  int a = actionStart(base), b = actionStart(shown);
  while (a >= 0 || b >= 0) {
    int j = (b < 0 || (a >= 0 && a < b)) ? a : b;
    if (j == a)
      a = nextAction[j];
    if (j == b)
      b = nextAction[j];
    RoomAction act = roomActions[j];
    if (act.id != world.room || act.room != (act.start < 0 ? shown : base) ||
        act.nav < 0 || !visibleAction(j))
      continue;
    if (nopt >= LEN(options)) {
      mode = ERROR;
      return;
    }
    if (act.nav == 3)
      back = nopt;
    // Only expose actions admitted by the current view and layer checks.
    if (!act.nav && !firstHit[j])
      extraSlots[extraCount++] = nopt;
    options[nopt++] = j;
  }
  if (cur < 0 || cur >= nopt)
    cur = 0;
  if (!nopt)
    mode = ERROR;
}
static void worldEnter(int id, int label) {
  int addr = -1;
  if (label) {
    for (int i = 0; i < LEN(events); i++)
      if (events[i].id == id && events[i].label == label)
        addr = events[i].start;
  } else {
    for (int j = 0; j < LEN(episodes); j++)
      if (episodes[j].id == id) {
        Episode e = episodes[j];
        addr = e.start;
        if (e.node >= 0)
          world.node = e.node;
        if (e.pass >= 0) {
          world.room = id;
          world.hand = world.inspect = world.nextMap = 0;
          memset(world.bag, 0, sizeof world.bag);
          memset(world.alt, 0, sizeof world.alt);
          memset(world.layers, 0, sizeof world.layers);
          for (int i = 0; i < LEN(localVars); i++)
            world.v[localVars[i]] = 0;
        }
        break;
      }
  }
  if (addr < 0) {
    mode = ERROR;
    return;
  }
  world.id = id;
  memset(&direction, 0, sizeof direction);
  stage = WORLD;
  worldAction(addr);
  memset(cast, 0, sizeof cast);
  memset(fixedEyes, 0, sizeof fixedEyes);
  picture = fromPicture = secondary = -1;
  slideFrames = slideLeft = 0;
  for (int j = 0; j < 2; j++)
    shade[j] = fade[j] = shake[j] = 0;
}
static void worldBegin(int id) {
  memset(&world, 0, sizeof world);
  world.v[WV_NOVEL_ROOT_A1] = hallVar[ROUTE_A];
  world.v[WV_NOVEL_ROOT_B1] = hallVar[ROUTE_B];
  world.v[WV_NOVEL_M10A_SUUJIKON] = hallVar[DIGITAL_ROOT];
  world.v[WV_FILE_ESC_A01_0] = var[BOOK_FLAG];
  world.v[WV_FILE_ENABLE] = !!var[BOOK_FLAG];
  world.v[WV_PASS_STAGE_A01] = var[PASS];
  restoreEndings();
  world.caller = stage;
  world.returnPc = pc;
  worldEnter(id, 0);
}
static void worldReturn(void) {
  if (world.specialPc) {
    world.id = world.specialId;
    worldAction(world.specialPc);
    world.specialPc = 0;
    return;
  }
  if (world.novelPc) {
    world.id = world.room;
    worldAction(world.novelPc);
    world.novelPc = 0;
    setWorldView(world.view);
    memset(cast, 0, sizeof cast);
    return;
  }
  if (world.id != world.room) {
    mode = ERROR;
    return;
  }
  if (world.inspect) {
    world.inspect = 0;
    worldBag();
    return;
  }
  if (world.nextMap) {
    world.nextMap = 0;
    for (int j = actionStart(roomViews[world.view].base); j >= 0;
         j = nextAction[j]) {
      RoomAction a = roomActions[j];
      if (a.id == world.room && a.room == roomViews[world.view].base &&
          a.nav < 0) {
        worldAction(a.start);
        return;
      }
    }
  }
  explore();
}
#include "devices.h"
static int grid[81];
static int casino(void) {
  return device == MINI_B12_EXITLOCKINGDEVICE1 ||
         device == MINI_B12_EXITLOCKINGDEVICE2 || device == MINI_B12_BACCARAT;
}
static void resetDevice(void) {
  if (device == MINI_A51_ANAGRAM)
    for (int i = 0; i < 81; i++)
      grid[i] = game_DRAW_STARTPNL[i] ? game_DRAW_BOXPNL[i] : 0;

  used = cur = wrong = feedback = 0;
  boardInit();
  for (int i = 0; i < 3; i++) {
    tile[wBEGIN_LINE[i]] = i;
    angle[i] = (4 - wBEGIN_ANGLE[i] / 90) % 4;
  }
}
static void finishDevice(int ok) {
  if (device == MINI_A51_ANAGRAM && ok)
    world.node = 59;
  world.v[WV_FLASH_RESULT] = ok;
  mode = PLAY;
  cur = wrong = 0;
  spoken = -1;
  novelCount = 0;
}
static int devicePin(void) {
  switch (device) {
  case MINI_A12_INPUTDEVICE:
    return W_PIN_A12;
  case MINI_A21_INPUTDEVICE:
    return W_PIN_A21;
  case MINI_A32_INPUTDEVICE:
    return W_PIN_A32;
  case MINI_C21_INPUTDEVICE:
    return W_PIN_C21;
  default:
    return -1;
  }
}
static int deviceSize(void) {
  if (extendedSize())
    return extendedSize();
  if (device == MINI_A51_ANAGRAM)
    return 81;
  if (device == MINI_A11_TRICKINGPICTURE || device == MINI_B12_SLOT)
    return 3;
  if (device == MINI_B11_PIANO)
    return 8;
  if (casino())
    return device == MINI_B12_EXITLOCKINGDEVICE1 ? 7 : 6;
  return 10;
}
static void enterDigit(int digit) {
  if ((unsigned)cur >= 81 || (unsigned)digit > 9 || game_DRAW_STARTPNL[cur])
    return;
  grid[cur] = digit;
  for (int j = 0; j < 81; j++)
    if (grid[j] != game_DRAW_BOXPNL[j])
      return;
  finishDevice(1);
}
static void machineStep(int action) {
  if (cur < 0 || cur >= deviceSize())
    return;
  if (extendedSize()) {
    extendedStep(action);
    return;
  }
  if (device == MINI_A51_ANAGRAM) {
    enterDigit(action ? 0 : (grid[cur] + 1) % 10);
  } else if (device == MINI_B12_SLOT) {
    if (used >= 3)
      used = wrong = 0;
    for (int j = 0; j < used; j++)
      if (typed[j] == cur)
        return;
    typed[used++] = cur;
    if (used == 3) {
      for (int j = 0; j < 3; j++)
        if (typed[j] != game_ANSWER[j])
          wrong = 1;
      if (!wrong)
        finishDevice(1);
    }
  } else if (casino()) {
    int single = device == MINI_B12_EXITLOCKINGDEVICE1;
    int n = single ? 1 : 3;
    if (!action) {
      if (cur < 0 || cur >= (single ? 7 : 6) ||
          worldItem(casinoCardIds[cur]) != 1)
        return;
      for (int i = 0; i < used; i++)
        if (typed[i] == cur) {
          for (int j = i + 1; j < used; j++)
            typed[j - 1] = typed[j];
          used--;
          return;
        }
      if (used < n)
        typed[used++] = cur;
      wrong = 0;
      return;
    }
    if (used != n)
      return;
    int sum = 0;
    for (int j = 0; j < n; j++)
      sum += typed[j] + 2;
    if ((single && sum == 8) || (!single && (sum == 9 || sum == 18))) {
      world.v[WV_FLASH_ANSWER_PATTERN] = (sum == 18);
      finishDevice(1);
    } else {
      wrong = 1;
      used = 0;
    }
  } else if (device == MINI_A11_TRICKINGPICTURE) {
    if (action == 0)
      angle[tile[cur]] = (angle[tile[cur]] + 1) % 4;
    else {
      int other = cur == 0 ? 1 : cur == 1 ? 2 : 0;
      int t = tile[cur];
      tile[cur] = tile[other];
      tile[other] = t;
    }
    for (int i = 0; i < 3; i++)
      if (tile[i] != i || angle[i])
        return;
    finishDevice(1);
  } else if (device == MINI_B11_PIANO) {
    if (used == 16)
      resetDevice();
    int key = wSND_ALLOC_KEYBOARD[cur];
    cue(pianoClips[key], 105, 0);
    playKeys[used] = key;
    wrong |= key != wANSWER[used];
    used++;
    if (used == 16 && !wrong)
      finishDevice(1);
  } else if (devicePin() >= 0) {
    if (action) {
      int input = 0;
      for (int i = 0; i < used; i++)
        input = 10 * input + typed[i];
      if (used && input == devicePin())
        finishDevice(1);
      else {
        wrong = 1;
        used = 0;
      }
    } else if (used < (device == MINI_A32_INPUTDEVICE   ? 8
                       : device == MINI_C21_INPUTDEVICE ? 4
                                                        : 3)) {
      typed[used++] = cur;
      wrong = 0;
    }
  }
}
// 0 uses shared audiovisual services, 1 returns a scalar, 2 suspends,
// 3 switches interpreter context without retaining a stale operand stack.
static int worldCall(int fun, int a, int b, int c, int d, int *out) {
  switch (fun) {
  case F_System_StaffRoll:
    for (int i = 0; i < LEN(rolls); i++)
      if (rolls[i].id == a) {
        staffAt = i;
        staffTime = 0;
        mode = CREDITS;
        stack[sp++] = 0;
        return 2;
      }
    mode = ERROR;
    return 2;
  case F_System_MoveIcon:
    moveX = (5 * a + 2) / 4;
    moveY = (5 * b + 2) / 4;
    moveSide = c;
    noticeKind = fun;
    stack[sp++] = 0;
    mode = INTERLUDE;
    return 2;
  case F_System_CallNovel:
    world.novelPc = pc;
    worldEnter(a, b);
    return 3;
  case F_System_CallScript:
    if (b) {
      world.specialId = world.id;
      world.specialPc = pc;
    } else {
      world.returnPc = pc;
      world.caller = world.id;
    }
    worldEnter(a, b);
    return 3;
  case F_System_JumpScript:
  case F_System_SaveScreen:
    if (fun == F_System_SaveScreen || a == W_RESTART) {
      mode = ENDING;
      return 2;
    }
    worldEnter(a, 0);
    return 3;
  case F_System_Exit: {
    int pass = -1;
    for (int i = 0; i < LEN(episodes); i++)
      if (episodes[i].id == world.room)
        pass = episodes[i].pass;
    if (pass < 0 || !world.v[pass] || !world.returnPc) {
      mode = ERROR;
      return 2;
    }
    if (world.caller == A11B || world.caller == B11B) {
      worldEnter(world.caller == A11B ? EP_A12B : EP_B12B, 0);
    } else {
      world.id = world.caller;
      worldAction(world.returnPc);
      memset(cast, 0, sizeof cast);
    }
    world.room = world.hand = world.returnPc = 0;
    return 3;
  }
  case F_Call_MapFlagAdeck:
  case F_Call_MapFlagBdeck:
  case F_Call_MapFlagCdeck:
  case F_Call_MapFlagEdeck: {
    int i = fun == F_Call_MapFlagAdeck   ? 0
            : fun == F_Call_MapFlagBdeck ? 1
            : fun == F_Call_MapFlagCdeck ? 2
                                         : 3;
    world.v[decks[i].map] = 1;
    restoreDecks();
    break;
  }
  case F_Call_LostFiles:
    for (int j = 0; j < LEN(lostVars); j++)
      world.v[lostVars[j]] = 0;
    break;
  case F_Call_FileGetTutorial:
    world.v[WV_FILE_ENABLE] = 1;
    break;
  case F_Call_MapGetMessage:
  case F_Call_FileGetMessage:
  case F_System_KeyWait:
    if (fun != F_System_KeyWait)
      cue(S_SE_GEN_ITEM_GET, 127, 0);
    noticeKind = fun;
    stack[sp++] = 0;
    mode = INTERLUDE;
    return 2;
  case F_BG_Slide:
    for (int i = 0; i < 2; i++)
      if (a == 3 || a == i)
        moveTo(direction.camera + i, b, c);
    break;
  case F_Chara_Scroll:
    moveTo(&direction.actors, a, b);
    break;
  case F_Chara_Name:
    assignSide(a, b);
    break;
  case F_Call_RedIn:
  case F_Call_RedOut:
    for (int i = 0; i < 2; i++)
      if (a == 3 || a == i)
        moveTo(direction.red + i, fun == F_Call_RedIn ? 80 : 0, b);
    break;
  case F_View_MonoIn:
  case F_View_MonoOut:
    for (int i = 0; i < 2; i++)
      if (a == 3 || a == i)
        direction.mono[i] = fun == F_View_MonoIn;
    if (b > delay)
      delay = b;
    break;
  case F_Sound_Clear:
    adjust(0, -1, 0);
    waitTrack = 0;
    break;
  case F_System_Search:
    world.nextMap = 1;
    worldReturn();
    return 3;
  case F_View_Goto:
  case F_View_Set:
  case F_View_Warp:
  case F_View_Zoom: {
    int i = viewIndex(a);
    if (i < 0) {
      mode = ERROR;
      return 2;
    }
    if (fun != F_View_Zoom)
      world.home = i;
    setWorldView(i);
    world.nextMap = 1;
    cur = 0;
    break;
  }
  case F_View_ChangePicture: {
    int i = viewIndex(a), next = viewIndex(b);
    if (i >= 0 && next >= 0)
      world.alt[i] = next + 1;
    if (c && d) {
      i = viewIndex(c);
      next = viewIndex(d);
      if (i >= 0 && next >= 0)
        world.alt[i] = next + 1;
    }
    setWorldView(world.view);
    break;
  }
  case F_Item_SetPlace:
  case F_BG_Add:
  case F_BG_Del: {
    int i = viewIndex(a);
    for (int j = layerStart(i); j >= 0; j = nextLayer[j])
      if (roomLayers[j].obj == b)
        world.layers[j] = fun != F_BG_Del;
    break;
  }
  case F_Item_IsFind:
    *out = !!worldItem(a);
    break;
  case F_Item_IsHand:
    *out = worldItem(a) == 1 && world.hand == a;
    break;
  case F_Item_Add:
  case F_Item_Get:
    for (int i = 0; i < LEN(roomLayers); i++)
      if (roomLayers[i].obj == a)
        world.layers[i] = 0;
    changeItem(a, 1);
    cue(S_SE_GEN_ITEM_GET, 85, 0);
    break;
  case F_Item_Lose:
    changeItem(a, 0);
    break;
  case F_Item_Operate:
    changeItem(a, 0);
    changeItem(b, 0);
    changeItem(c, 1);
    if (c != d)
      changeItem(d, 1);
    break;
  case F_System_MiniGame:
    device = a;
    deviceParam = b;
    if (a == MINI_A51_ANAGRAM)
      world.node = 58;
    resetDevice();
    stack[sp++] = 0;
    mode = MACHINE;
    return 2;
  case F_System_ClearBackLog:
    historyCount = 0;
    break;
  default:
    return 0;
  }
  return 1;
}
