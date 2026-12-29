#pragma once
#include "room_hud.h"
#include "slot_ids.h"

// 1 left, 2 right, 3 back. Only actions in the current view are usable.
static int roomArrow(int dir) {
  if (dir == 3)
    return back;
  for (int j = 0; j < nopt; j++) {
    if (mode == LOOK) {
      int f = actions[options[j]].fn;
      if (back < 0 && (f == 21 + dir || f == 36 + dir || f == 47 + dir))
        return j;
    } else if (roomActions[options[j]].nav == dir)
      return j;
  }
  return -1;
}

static u32 roomDirection(u32 k) {
  if (k & KEY_DOWN)
    return back >= 0 ? KEY_B : KEY_ZL;
  int dx = !!(k & KEY_RIGHT) - !!(k & KEY_LEFT);
  if (!dx)
    return 0;
  int j = roomArrow(dx < 0 ? 1 : 2);
  if (j < 0)
    return 0;
  cur = j;
  return KEY_A;
}

// Retain the exact winning polygon, including overlapping pickup layers.
// The cabin uses function IDs and campaign rooms use action indices.
static int roomPick(int x, int y, const Hit **match) {
  int cabin = mode == LOOK;
  int index = cabin ? view : actualView(world.view);
  const Hit *list = cabin ? hits : roomHits;
  const Point *path = cabin ? points : roomPoints;
  int first = 0, end = cabin ? LEN(hits) : LEN(roomHits);
  if (!cabin) {
    int hi = end;
    while (first < hi) {
      int m = (first + hi) / 2;
      if (list[m].view < index)
        first = m + 1;
      else
        hi = m;
    }
  }
  int best = -1, rank = 0x7fffffff;
  *match = NULL;
  for (int i = first; i < end; i++) {
    const Hit *h = list + i;
    if (!cabin && h->view != index)
      break;
    if (h->view != index || h->count < 3 ||
        (h->layer >= 0 && !(cabin ? shown[h->layer] : world.layers[h->layer])))
      continue;
    int in = 0, area = 0;
    Point prev = path[h->start + h->count - 1];
    for (int j = 0; j < h->count; j++) {
      Point p = path[h->start + j];
      if ((p.y > y) != (prev.y > y) &&
          x < p.x + (prev.x - p.x) * (y - p.y) / (prev.y - p.y))
        in ^= 1;
      area += prev.x * p.y - prev.y * p.x;
      prev = p;
    }
    area = abs(area) + (h->layer < 0 ? 200000 : 0);
    if (!in || area >= rank)
      continue;
    // The DS shelf event owns this pickup, even on the PC overlay.
    int target = !cabin && h->fn == HUD_LAB_CABLE ? HUD_LAB_SHELF : h->fn;
    for (int j = 0; j < nopt; j++) {
      int key = cabin ? actions[options[j]].fn : options[j];
      if (key == target) {
        *match = h;
        best = j;
        rank = area;
        break;
      }
    }
  }
  // The original hit polygon covers the key, not the displayed card. Tapping
  // the payout tray runs the same DS pickup event. Keep the card outline
  // and let the existing arrow handling take precedence over the tray.
  if (!cabin && best >= 0 && options[best] == HUD_SLOT_TRAY) {
    for (int j = 0; j < nopt; j++) {
      if (options[j] != HUD_SLOT_CARD) continue;
      for (int i = first; i < end && list[i].view == index; i++) {
        const Hit *h = list + i;
        if (h->fn == HUD_SLOT_CARD && h->count >= 3 && h->layer >= 0 &&
            world.layers[h->layer]) {
          *match = h;
          return j;
        }
      }
    }
  }
  return best;
}

static const Hit *touchedShape;
static int extraTop(void) { return 116 - 17 * extraCount; }
static u32 roomTouch(int x, int y) {
  int dir = y >= 211 && x >= 123 && x < 197 ? 3
            : y >= 85 && y < 155 ? (x < 25 ? 1 : x >= 295 ? 2 : 0) : 0;
  touchedShape = NULL;
  if (mode == EXPLORE && extraCount) {
    if (x >= 122 && x < 198 && y < 29) {
      extraOpen ^= 1;
      dirty = 1;
      return 0;
    }
    if (extraOpen) {
      extraOpen = 0;
      dirty = 1;
      int offset = y - extraTop();
      if (x >= 68 && x < 252 && offset >= 0 &&
          offset < 34 * extraCount && offset % 34 < 31) {
        cur = extraSlots[offset / 34];
        return KEY_A;
      }
      if (!dir || roomArrow(dir) < 0)
        return 0;
    }
  }
  int j = dir ? roomArrow(dir) : -1;
  if (j < 0)
    j = roomPick(x, y, &touchedShape);
  if (j < 0)
    return 0;
  cur = j;
  return KEY_A;
}

// Flash on the original view before dispatching the script exactly once.
// No blocking sleep: the main loop continues pumping both audio and video.
static struct {
  const Hit *shape;
  int mode, slot, x, y, cross;
  u32 start;
} flash;

static void startFlash(int x, int y, u32 now) {
  flash.shape = touchedShape;
  flash.mode = mode;
  flash.slot = cur;
  flash.x = x;
  flash.y = y;
  flash.cross = 1;
  flash.start = now;
  dirty = 1;
}
static u32 tickFlash(u32 now) {
  if (!flash.shape)
    return 0;
  u32 elapsed = now - flash.start;
  int valid = mode == flash.mode && cur == flash.slot && cur < nopt;
  if (!valid || elapsed >= 200) {
    flash.shape = NULL;
    dirty = 1;
    return valid ? KEY_A : 0;
  }
  if (flash.cross && elapsed >= 85) {
    flash.cross = 0;
    dirty = 1;
  }
  return 0;
}

static void touchDot(int x, int y, int color, int border) {
  if (border) {
    if (x > 0) pixel(bot, x - 1, y, color);
    if (x < 319) pixel(bot, x + 1, y, color);
    pixel(bot, x, y - 1, color);
    pixel(bot, x, y + 1, color);
  }
  pixel(bot, x, y, color);
}
static void drawFlash(void) {
  if (!flash.shape || mode != flash.mode)
    return;
  const Hit *h = flash.shape;
  const Point *path = (mode == LOOK ? points : roomPoints) + h->start;
  int count = h->count;
  if (mode == EXPLORE && h->fn == HUD_SLOT_CARD) {
    // The DS event collects both items, but the PC overlay shows only the
    // foreshortened card at the left edge of the open tray.
    static const Point card[] = {{108,201}, {124,196}, {132,211}, {113,211}};
    path = card;
    count = LEN(card);
  }
  for (int edge = 1; edge >= 0; edge--) {
    Point a = path[count - 1];
    for (int i = 0; i < count; i++) {
      Point b = path[i];
      int dx = abs(b.x - a.x), dy = -abs(b.y - a.y);
      int sx = a.x < b.x ? 1 : -1, sy = a.y < b.y ? 1 : -1;
      int err = dx + dy;
      for (;;) {
        if ((unsigned)a.x < 320 && (unsigned)a.y < 240)
          touchDot(a.x, a.y, edge ? 0 : 0xffe0, edge);
        if (a.x == b.x && a.y == b.y)
          break;
        int twice = err * 2;
        if (twice >= dy) { err += dy; a.x += sx; }
        if (twice <= dx) { err += dx; a.y += sy; }
      }
    }
    if (flash.cross)
      for (int y = -8; y <= 8; y++)
        for (int x = -8; x <= 8; x++) {
          int r = x*x + y*y;
          if ((!x || !y || (r >= 27 && r <= 37)) &&
              (unsigned)(flash.x+x) < 320 && (unsigned)(flash.y+y) < 240)
            touchDot(flash.x+x, flash.y+y, edge ? 0 : 0xffff, edge);
        }
  }
}
