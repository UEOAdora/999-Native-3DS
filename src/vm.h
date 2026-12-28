#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef struct {
  int code, value;
} Op;
typedef struct {
  int text, voice, novel;
} Line;
typedef struct {
  int pos, n;
} Clip;
typedef struct {
  unsigned short row[11];
} Glyph;
typedef struct {
  int scene, fn;
} Choice;
typedef struct {
  int scene, obj, x, y, w, h, offset;
} Layer;
typedef struct {
  int x, y;
} Point;
typedef struct {
  int view, layer, fn, start, count;
} Hit;
typedef struct {
  int w, h, offset;
} Sprite;
typedef struct {
  int id, pos, n, loop;
} Track;
typedef struct {
  int id;
  uint32_t start;
  int count, pos, n;
} Film;
typedef struct {
  int tex, mesh, faces;
} Model;
typedef struct {
  int text, length, nameless;
} TextInfo;
typedef struct {
  int n, rows[11];
} FilePage;
typedef struct {
  int who, expression, width, pos, bytes, first;
} Pose;
typedef struct {
  int u, v, w, h, x, y;
} Part;
typedef struct {
  int text, n, actor;
} Speaker;
typedef struct {
  int at;
  uint32_t pos;
  int bytes;
} ReadAhead;
typedef struct {
  int first, count;
} Question;
typedef struct {
  int x, y, kind, title, shortName;
} Node;
typedef struct {
  int id, start, node, pass;
} Episode;
typedef struct {
  int id, label, start;
} Event;
typedef struct {
  int id, room, start, name, nav;
} RoomAction;
typedef struct {
  int id, key, start, name;
} RoomItem;
typedef struct {
  int id, a, b, start;
} Recipe;
typedef struct {
  int id, key, base, tex;
} RoomView;
typedef struct {
  int pic, obj, pos, size;
} RoomLayer;
typedef struct {
  int count, map, flags[6];
} Deck;
#include "game.h"
typedef struct {
  int pos, size, faces, name, chars;
  short qx, qy, qz, qw;
} RoomModel;
typedef struct {
  int y, role, text, count;
} StaffLine;
typedef struct {
  int id, first, count, height;
} Roll;
typedef struct {
  int id, color, gray, width, height, nx, ny;
} CameraImage;
typedef struct {
  int room, view, texture, x, y, angle, name, chars;
} MapView;
typedef struct {
  int scene, object, x, y, w, h, offset;
} ClueDecal;
typedef struct {
  int original, offset, size;
} ClueLayer;
#include "supplement.h"
static int lowerMovie, staffAt, staffTime;
static int group, delay, waitTrack, film = -1, filmFrame, shake[2],
                                    shakeTime[2], shade[2], fade[2],
                                    fadeGoal[2];
static int pairReady, dissolve, fromPicture = -1;
static int combining = -1, bagError, inserted[6], numInserted, turn;
static void cue(int id, int volume, int duration);
static void adjust(int id, int volume, int duration);
static void movie(int id);
static void resetPuzzle(void) {
  numInserted = 0;
  turn = 0;
}
static void tint(int target, int goal, int frames) {
  for (int i = 0; i < 2; i++)
    if (target == 3 || target == i) {
      if (!i && (goal || !frames))
        fromPicture = -1;
      fade[i] = frames;
      fadeGoal[i] = goal;
      if (!frames)
        shade[i] = goal;
    }
  if (frames > delay)
    delay = frames;
}

static int mapDir, mapOpen, saveMenu, saveNotice, noticeFrames;
static int novels[36], novelCount, spoken = -1, usingPad;

static inline int low(int a, int b) { return a < b ? a : b; }
#define LEN(x) ((int)(sizeof(x) / sizeof *(x)))
enum {
  TITLE,
  PLAY,
  TALK,
  LOOK,
  BAG,
  DIAL,
  CARD,
  CLEAR,
  ERROR,
  DOCUMENT,
  CALC,
  FILE_MESSAGE_WAIT,
  GUIDE,
  MISSING,
  CHOOSE,
  EXPLORE,
  INVENTORY,
  MACHINE,
  RECORDS,
  ENDING,
  CREDITS,
  INTERLUDE
};
static int secondary = -1;
static int mode, pc, scene, back, cur, fn, picture = -1, sceneImage = -1,
                                           returnTo, voice, line, stage;
static int hand, view, shown[LEN(layers)], alternate[COUNT];
static int var[COUNT], held[COUNT], seen[COUNT], stack[48], sp, base;
static int options[32], nopt, inventory[12], nin, code[4], mask, blue, wrong;
static int filePage, menuOpen, history[128], historyCount, historyPage;
static int yaw, pitch, dragging, dragX, dragY;
static int bagOpen, pickup, bagPc, bagFn, bagSp, bagBase, bagStack[48];
static int pendingMap, panStart = -1, panStep, panDir;
static const int cards[] = {EACH_CARD_VALUE_0, EACH_CARD_VALUE_1,
                            EACH_CARD_VALUE_2, EACH_CARD_VALUE_3,
                            EACH_CARD_VALUE_4, EACH_CARD_VALUE_5};
static const int answers[][4] = {
    {ANSWER_RED_0, ANSWER_RED_1, ANSWER_RED_2, ANSWER_RED_3},
    {ANSWER_BLUE_0, ANSWER_BLUE_1, ANSWER_BLUE_2, ANSWER_BLUE_3}};
static int available(int j) {
  switch (j) {
  case 52:
    return !seen[FRAME];
  case 55:
    return !seen[items[8]];
  case 73:
    return var[V_doorClose] == 1 && !seen[items[6]];
  case 81:
    return var[V_doorClose] == 2 && !seen[REDKEY];
  case 86:
    return var[V_doorClose] == 3;
  case 94:
    return var[V_redTrunkOpen] && !seen[RSET];
  case 104:
    return var[V_blueTrunkOpen] && !var[V_file];
  case 115:
    return var[V_openHeater] && !seen[DRIVER];
  case 128:
    return var[V_potOpen] && !seen[BLUEKEY];
  default:
    return 1;
  }
}
static void look(void) {
  spoken = -1;
  novelCount = 0;
  mode = LOOK;
  secondary = -1;
  nopt = 0;
  back = -1;
  picture = sceneImage;
  for (int i = 0; i < LEN(actions); i++)
    if (actions[i].scene == scene && available(actions[i].fn)) {
      if (is_back[i])
        back = nopt;
      options[nopt++] = i;
    }
  if (cur >= nopt)
    cur = 0;
  if (!nopt)
    mode = ERROR;
}
static void startfn(int j) {
  fn = j;
  pc = functions[j];
  sp = 0;
  base = 0;
  mode = PLAY;
}
static int homeView(void) {
  int key = mapDir == 0 ? CABIN : mapDir == 1 ? CABIN2 : CABIN3;
  return alternate[key] ? alternate[key] : key;
}
static void showItems(int fromScript) {
  pairReady = 0;
  bagOpen = 1;
  pickup = fromScript;
  if (pickup) {
    bagPc = pc;
    bagFn = fn;
    bagSp = sp;
    bagBase = base;
    memcpy(bagStack, stack, sizeof stack);
  }
  nin = cur = 0;
  combining = -1;
  bagError = dragging = 0;
  yaw = -12;
  pitch = 8;
  for (int i = 0; i < LEN(items); i++)
    if (held[items[i]]) {
      if (items[i] == hand)
        cur = nin;
      inventory[nin++] = i;
    }
  mode = BAG;
  spoken = -1;
  novelCount = 0;
}
static void hideItems(void) {
  bagOpen = dragging = 0;
  cur = 0;
  spoken = -1;
  if (!pickup) {
    look();
    return;
  }
  pickup = 0;
  pc = bagPc;
  fn = bagFn;
  sp = bagSp;
  base = bagBase;
  memcpy(stack, bagStack, sizeof stack);
  mode = PLAY;
}
static void startroom(void) {
  stage = 1;
  menuOpen = historyPage = 0;
  cur = 0;
  startfn(133);
}
#include "direction.h"
#include "stage.h"

// The campaign reuses the hall actors, flags and stage identifiers.
#include "campaign.h"
static int value(int x) {
  if (stage == WORLD && x <= -20000 && x > -20000 - W_VARIABLES)
    return world.v[-x - 20000];
  // Keep signed screen coordinates separate from novel variable references.
  if (stage == HALL && x <= -10000 && x > -10000 - HALL_VARS)
    return hallVar[-x - 10000];
  return x < 0 && stage < STAIRS ? var[-x] : x;
}
static void run(void) {
  for (int count = 0; count < 16000 && mode == PLAY; count++) {
    if (pc < 0 || pc >= LEN(ops) || sp < 0 || sp > 40) {
      mode = ERROR;
      return;
    }
    Op op = ops[pc++];
    int v = op.value;
    switch (op.code) {
    case 43:
      group = 1;
      break;
    case 44:
      group = 0;
      if (delay || waitTrack)
        return;
      break;
    case 100:
    case 102:
      stack[sp++] = v;
      break;
    case 101:
      stack[sp++] = -v;
      break;
    case 35:
      base = sp;
      break;
    case 36: {
      if (base < 1 || base > sp) {
        mode = ERROR;
        return;
      }
      int fun = stack[base - 1], a = base < sp ? value(stack[base]) : 0,
          b = base + 1 < sp ? value(stack[base + 1]) : 0, r = 0;
      int c = base + 2 < sp ? value(stack[base + 2]) : 0;
      int repeat = base + 3 < sp ? value(stack[base + 3]) : 0;
      int d = base + 4 < sp ? value(stack[base + 4]) : 0;
      int last = sp > base ? value(stack[sp - 1]) : 0;
      sp = base - 1;
      if (stage == WORLD) {
        int action = worldCall(fun, a, b, c, repeat, &r);
        if (action == 2)
          return;
        if (action == 3)
          continue;
        if (action == 1)
          goto doneCall;
      }
      switch (fun) {
      case F_Chara_Wink:
        for (int j = 0; j < LEN(cast); j++)
          if (cast[j].pose && poses[cast[j].pose - 1].who == a)
            fixedEyes[j] = !b;
        break;
      case F_Chara_SlideXY:
        placeActor(a, b, d, last, d < 0 ? -1 : (repeat > 35 ? 1 : 2));
        break;
      case F_Call_CutIn_SOLO:
        placeActor(a, b, 0, c, 3);
        break;
      case F_Call_CutIn_UR:
      case F_Call_CutIn_DL:
        placeActor(a, b, 0, c, fun == F_Call_CutIn_UR ? 2 : -2);
        break;
      case F_Chara_In:
      case F_Call_CutIn_UL:
      case F_Call_CutIn_DR:
        placeActor(a, b, fun == F_Chara_In ? c : 0,
                   fun == F_Chara_In ? repeat : c,
                   fun == F_Chara_In        ? 0
                   : fun == F_Call_CutIn_UL ? -1
                                            : 1);
        break;
      case F_Chara_Out:
      case F_Chara_Out_All:
        removeActors(fun == F_Chara_Out ? a : 0, fun == F_Chara_Out ? b : a);
        break;
      case F_BG_Slide:
        if (picture == TALL_BG && a == 0 && b == 192)
          slideFrames = slideLeft = c;
        break;
      case F_Sound_PlayStream:
      case F_Sound_PlayBGM:
      case F_Sound_PlaySE:
        cue(a, b, c);
        break;
      case F_Sound_SetVolumeStream:
      case F_Sound_SetVolumeBGM:
        adjustMusic(a, b);
        break;
      case F_Sound_StopStream:
      case F_Sound_StopBGM:
        adjustMusic(-1, a);
        break;
      case F_Sound_StopSE:
        adjust(a, -1, b);
        break;
      case F_Sound_SetVolSE:
        adjust(a, b, c);
        break;
      case F_Sound_WaitSE:
        waitTrack = a;
        break;
      case F_System_AutoSave:
        if (stage == HALL)
          pendingDoorSave = 1;
        break;
      case F_System_Wait:
        delay = a;
        break;
      case F_BG_Earthquake:
        if (a == 0 || a == 1) {
          shake[a] = b;
          shakeTime[a] = repeat < 0 ? -1 : repeat > 1 ? repeat * (c + 2) : 180;
        }
        break;
      case F_BG_EarthquakeStop:
        if (a == 0 || a == 1)
          shake[a] = 0;
        break;
      case F_BG_Fill:
        tint(a, b ? 255 : -255, d);
        break;
      case F_BG_FadeOut:
        tint(3, -255, a);
        break;
      case F_BG_FadeIn:
        tint(3, 0, a);
        break;
      case F_View_BrightIn:
        tint(a, 255, b);
        break;
      case F_View_BrightOut:
        tint(a, 0, b);
        break;
      case F_System_PlayMovieBoth:
      case F_System_PlayMovie:
      case F_System_PlayMovieSub:
        lowerMovie = fun == F_System_PlayMovieSub;
        movie(a == SEEK_ALIAS ? -1 : a);
        break;
      case F_Call_SeekAWayOut:
        lowerMovie = 0;
        movie(-1);
        break;
      case F_Call_FileGetMessage:
        cue(S_SE_GEN_ITEM_GET, 127, 0);
        stack[sp++] = 0;
        filePage = 0;
        mode = FILE_MESSAGE_WAIT;
        return;
      case F_System_EraseWin:
        if (a == 0 || a == 3)
          spoken = -1;
        if (a == 1 || a == 3)
          novelCount = 0;
        break;
      case F_BG_Wipe:
      case F_BG_Picture: {
        int bg = stage == WORLD    ? worldPicture(b)
                 : stage == A11B   ? a11bScenes[b]
                 : stage == B11B   ? b11bScenes[b]
                 : stage == HALL   ? hallScenes[b]
                 : stage == STAIRS ? stairsScenes[b]
                                   : pictures[b];
        if (stage == WORLD && bg < 0)
          break;
        if (stage == WORLD) {
          if (fun == F_BG_Wipe) {
            repeat = 0;
            c = 8;
          }
          beginCamera(a, bg, repeat);
        }
        if (stage >= STAIRS && bg < 0) {
          mode = ERROR;
          return;
        }
        if (a != 1)
          slideLeft = slideFrames = 0;
        if (a == 0 || a == 3) {
          fromPicture = -1;
          if (c > 0 && picture >= 0 && bg >= 0 && picture != bg && !shade[0]) {
            fromPicture = picture;
            dissolve = c;
          }
        }
        if (bg >= 0 && c > 0)
          tint(a, 0, c);
        else if (bg >= 0) {
          for (int i = 0; i < 2; i++)
            if ((a == 3 || a == i) && shade[i] < 0)
              tint(i, 0, 0);
        }
        if (a == 1 || a == 3)
          secondary = bg;
        if ((a == 0 || a == 3) && bg >= 0)
          picture = bg;
        break;
      }
      case F_System_JumpScript:
        if (a == STAIRS_SCRIPT) {
          startStairs();
          if (mode != PLAY)
            return;
          continue;
        }
        if (stage == STAIRS && a == NEXT_SCRIPT) {
#if defined(FULL_RUN) && !defined(HALL_RUN) && !defined(JOURNEY_RUN)
          // Preserve the scope of the timed cabin/A01e reference trace.
          mode = CLEAR;
          adjustMusic(-1, 0);
          shade[0] = shade[1] = 0;
          return;
#else
          startHall();
          if (mode != PLAY)
            return;
          continue;
#endif
        }
        if (stage == HALL && ((a == DOOR_FOUR && hallVar[ROUTE_A]) ||
                              (a == DOOR_FIVE && hallVar[ROUTE_B]))) {
          startDoor(a == DOOR_FOUR ? A11B : B11B);
          if (mode != PLAY)
            return;
          continue;
        }
        mode = ERROR;
        return;
      case F_System_CallScript:
        if ((stage == A11B && a == A11B_ROOM) ||
            (stage == B11B && a == B11B_ROOM)) {
          if (worldReady) {
            worldBegin(a);
            continue;
          }
          adjustMusic(-1, 0);
          shade[0] = shade[1] = 0;
          mode = CLEAR;
          return;
        }
        if (a == ROOM) {
          startroom();
          continue;
        }
        break;
      case F_System_CallNovel:
        novelCount = 0;
        spoken = -1;
        if (a == NOVEL) {
          returnTo = pc;
          pc = MIRROR;
          stage = 2;
          sp = 0;
          continue;
        }
        break;
      case F_System_Search:
        if (!var[V_intro]) {
          startfn(21);
          mode = GUIDE;
          mapOpen = 1;
          return;
        }
        look();
        return;
      case F_View_Set:
      case F_View_Zoom:
      case F_View_Goto:
        shade[0] = shade[1] = 0;
        if (a == CABIN || a == CABIN2 || a == CABIN3) {
          int next = a == CABIN ? 0 : a == CABIN2 ? 1 : 2;
          if (fun == F_View_Goto && next != mapDir) {
            panDir = (next + 3 - mapDir) % 3 == 1 ? 1 : -1;
            panStart =
                (panDir == 1 ? mapDir : next) * 3 + (panDir == 1 ? 0 : 2);
            panStep = 0;
          }
          mapDir = next;
        }
        // MapStart resets the per-view investigation counters.
        if (fun != F_View_Set)
          pendingMap = 1;
        scene = a;
        view = alternate[a] ? alternate[a] : a;
        sceneImage = picture = pictures[view];
        cur = 0;
        break;
      case F_View_ChangePicture:
        if (pictures[b] >= 0) {
          alternate[a] = b;
          if (a == scene) {
            view = b;
            sceneImage = picture = pictures[b];
          }
        }
        break;
      case F_BG_Add:
      case F_BG_Del:
        for (int i = 0; i < LEN(layers); i++)
          if (layers[i].scene == a && layers[i].obj == b)
            shown[i] = fun == F_BG_Add;
        break;
      case F_Item_IsFind:
        r = seen[a];
        break;
      case F_Item_IsHand:
        r = held[a] && hand == a;
        break;
      case F_Item_Get:
        cue(S_SE_GEN_ITEM_GET, 80, 0);
        hand = a;
        held[a] = seen[a] = 1;
        stack[sp++] = 0;
        showItems(1);
        return;
      case F_Item_Lose:
        held[a] = 0;
        break;
      case F_Item_Operate:
        held[a] = held[b] = 0;
        held[PHOTO] = seen[PHOTO] = 1;
        hand = PHOTO;
        break;
      case F_System_MiniGame:
        mode = a == CARDS ? CARD : DIAL;
        blue = b == 1;
        cur = mask = wrong = 0;
        resetPuzzle();
        code[0] = code[2] = 0;
        code[1] = code[3] = 1;
        break;
      case F_System_Exit:
        adjust(S_M04_BGM_D_04, -1, 0);
        if (!var[PASS]) {
          mode = ERROR;
          return;
        }
        pc = AFTER_ROOM;
        sp = base = group = 0;
        continue;
      }
    doneCall:
      stack[sp++] = r;
      if ((!group && (delay || waitTrack)) || film >= 0)
        return;
      break;
    }
    case 1:
      if (!sp) {
        mode = ERROR;
        return;
      }
      stack[sp - 1] = -value(stack[sp - 1]);
      break;
    case 7:
      if (!sp) {
        mode = ERROR;
        return;
      }
      stack[sp - 1] = !value(stack[sp - 1]);
      break;
    case 15:
    case 18:
    case 21:
    case 22:
    case 28:
    case 29:
    case 30:
    case 31:
    case 26:
    case 27:
    case 32: {
      if (sp < 2) {
        mode = ERROR;
        return;
      }
      int y = value(stack[--sp]), x = value(stack[sp - 1]);
      if (op.code == 32) {
        int id = -stack[sp - 1];
        if (stage == WORLD && id >= 20000 && id < 20000 + W_VARIABLES) {
          world.v[id - 20000] = y;
          stack[sp - 1] = y;
          break;
        }
        if (stage == HALL && id >= 10000 && id < 10000 + HALL_VARS) {
          hallVar[id - 10000] = y;
          stack[sp - 1] = y;
          break;
        }
        if (id <= 0 || id >= COUNT) {
          mode = ERROR;
          return;
        }
        var[id] = y;
        stack[sp - 1] = y;
      } else
        stack[sp - 1] = op.code == 15   ? (x && y)
                        : op.code == 18 ? (x || y)
                        : op.code == 21 ? x + y
                        : op.code == 22 ? x - y
                        : op.code == 28 ? x <= y
                        : op.code == 29 ? x >= y
                        : op.code == 30 ? x < y
                        : op.code == 31 ? x > y
                        : op.code == 26 ? x == y
                                        : x != y;
      break;
    }
    case 39:
      sp = 0;
      break;
    case 53:
      pc = v;
      break;
    case 55:
      if (!sp) {
        mode = ERROR;
        return;
      }
      if (!value(stack[--sp]))
        pc = v;
      break;
    case 48:
      question = v;
      if (stage == WORLD && world.id == EP_M20A && v == QUESTION_M20A)
        world.node = 16;
      if (stage == WORLD && world.id == EP_M30A && v == QUESTION_M30A)
        world.node = 27;
      cur = 0;
      menuOpen = historyPage = 0;
      mode = CHOOSE;
      return;
    case 47:
      if (stage == WORLD)
        pageNode(pc - 1);
      line = v;
      menuOpen = historyPage = 0;
      if (historyCount == LEN(history)) {
        memmove(history, history + 1, sizeof(history) - sizeof(int));
        historyCount--;
      }
      history[historyCount++] = line;
      if (lines[v].novel == 1) {
        if (novelCount == 36) {
          memmove(novels, novels + 1, 35 * sizeof(int));
          novelCount--;
        }
        novels[novelCount++] = v;
      } else
        spoken = v;
      voice = lines[v].voice;
      mode = TALK;
      return;
    case 38:
      if (stage == WORLD) {
        worldReturn();
        break;
      }
      if (stage == 2) {
        secondary = -1;
        pc = returnTo;
        sp = 0;
        stage = 1;
        picture = sceneImage;
        shade[0] = shade[1] = 0;
      } else if (stage == 1 && bagOpen) {
        int suspended = pickup;
        showItems(0);
        pickup = suspended;
      } else if (stage == 1) {
        if (pendingMap) {
          pendingMap = 0;
          int target = -1;
          for (int i = 0; i < LEN(entries); i++)
            if (entries[i].scene == scene) {
              target = entries[i].fn;
              break;
            }
          if (target >= 0) {
            startfn(target);
            continue;
          }
        }
        look();
      } else
        mode = ERROR;
      break;
    }
  }
  if (mode == PLAY)
    mode = ERROR;
}
static void result(int yes) {
  var[RESULT] = yes;
  mode = PLAY;
  cur = 0;
  run();
}
static int judge(void) {
  if (mode == DIAL)
    return !memcmp(code, answers[blue], sizeof code);
  int total = 0, n = 0;
  for (int i = 0; i < 6; i++)
    if (mask >> i & 1) {
      n++;
      total += cards[i];
    }
  while (total >= 10)
    total = total / 10 + total % 10;
  return total == ANSWER && n == NUM_C_PLACE;
}
