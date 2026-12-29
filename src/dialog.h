// NDS dialogue and narrative windows advance independently.
static int revealed;
static int pageLimit(void) {
  return nextOffset > offset ? nextOffset : styled[line].length;
}
static int automatic(void) {
  if (stage == WORLD && mode == TALK) {
    // The importer emits ascending line numbers. This runs every frame.
    int lo = 0, hi = LEN(worldAuto);
    while (lo < hi) {
      int mid = lo + (hi - lo) / 2;
      if (worldAuto[mid] < line)
        lo = mid + 1;
      else
        hi = mid;
    }
    return lo < LEN(worldAuto) && worldAuto[lo] == line;
  }
  if (stage == HALL && mode == TALK)
    for (int i = 0; i < LEN(hallAuto); i++)
      if (line == hallAuto[i])
        return 1;
  if (stage == STAIRS && mode == TALK)
    for (int i = 0; i < LEN(automaticLines); i++)
      if (line == automaticLines[i])
        return 1;
  return 0;
}
static u64 nextGlyph;
static int textStep(void) {
  static const int step[] = {55, 32, 16, 1};
  return step[levels[OPT_TEXT]];
}
static void beginLine(void) {
  revealed = offset;
  nextGlyph = osGetTime() + textStep();
}
static void revealTick(void) {
  if (mode != TALK || historyPage || saveMenu ||
      revealed >= pageLimit())
    return;
  u64 now = osGetTime();
  if (now < nextGlyph)
    return;
  int n = levels[OPT_TEXT] == 3 ? styled[line].length - revealed
                                : 1 + (now - nextGlyph) / textStep();
  if (line == BELL_LINE) {
    for (int stop = 3; stop <= 6; stop += 3)
      if (revealed < stop && revealed + n >= stop) {
        n = stop - revealed;
        nextGlyph += 100000 / 60;
        break;
      }
  }
  revealed += low(n, pageLimit() - revealed);
  nextGlyph += n * textStep();
  dirty = 1;
}
#include "typeset.h"
static void arrow(u16 *fb, int x, int y) {
  for (int i = 0; i < 5; i++)
    box(fb, x + i, y + i, 10 - 2 * i, 1, i ? AQUA : WHITE);
}
static void menuLabel(int offset, int cx, int cy, int color);
static int reviewVoice(void) {
  if (historyPage <= 0 || historyPage > historyCount)
    return 0;
  int id = history[historyCount - historyPage];
  return (unsigned)id < LEN(lines) ? lines[id].voice : 0;
}
static int historyStart;
static int historyNext(int id, int start) {
  return typeset(id, NULL, 0, 0, 284, 9, start, 0, 0).next;
}
static void moveHistory(int older) {
  int id = history[historyCount-historyPage];
  if (!older) {
    historyStart = historyNext(id, historyStart);
    if (!historyStart) historyPage--;
    return;
  }
  if (!historyStart) {
    if (historyPage == historyCount) return;
    id = history[historyCount - ++historyPage];
  }
  int start = 0;
  for (;;) {
    int next = historyNext(id, start);
    if (!next || next == historyStart) break;
    start = next;
  }
  historyStart = start;
}
static void historyDraw(void) {
  panel(1, 2, 318, 236);
  label(500, 14, 6, AQUA);
  if (reviewVoice())
    menuLabel(reviewAudio ? UI_PAUSEVOICE : UI_REPLAY, 254, 15, AQUA);
  else
    label(518, 141, 6, WHITE);
  int y = 207;
  for (int i = historyCount - historyPage; i >= 0; i--) {
    int id = history[i];
    int start = i == historyCount-historyPage ? historyStart : 0;
    int n = typeset(id, NULL, 0, 0, 284, 9, start, 160, 0).rows;
    y -= LEADING * n + 5;
    if (y < 32)
      break;
    if (i == historyCount - historyPage) {
      box(bot, 9, y - 3, 300, n * LEADING + 3, 0x122b);
      box(bot, 9, y - 3, 2, n * LEADING + 3, AQUA);
    }
    typeset(id, bot, 16, y, 284, 9, start, 160,
            lines[id].novel == 1 ? WHITE : GOLD);
  }
  panelText(521, 53, 220, historyStart || historyPage < historyCount ? AQUA : SEA);
  panelText(522, 161, 220, AQUA);
  panelText(501, 268, 220, AQUA);
}
static void textPage(void) {
  nextOffset = 0;
  int end = 12, first = novelCount;
  int rows = 11;
  for (int n = novelCount - 1; mode != CHOOSE && n >= 0; n--) {
    int id = novels[n];
    int h = typeset(id, NULL, 0, 0, 300, rows, id == line ? offset : 0, 160, 0)
                .rows *
            LEADING;
    if (end + h > 12 + rows * LEADING && n != novelCount - 1)
      break;
    first = n;
    end += h;
  }
  Layout cursor = {0, 0, 0, 0};
  int y = 12;
  for (int n = first; n < novelCount; n++) {
    int id = novels[n];
    Layout l = typeset(id, bot, 10, y, 300, rows, id == line ? offset : 0,
                       id == line ? revealed : 160, WHITE);
    if (id == line)
      cursor = l;
    y += l.rows * LEADING;
  }
  if (spoken >= 0) {
    int start = spoken == line ? offset : 0;
    // Reserve the complete utterance before revealing its first character.
    int count = typeset(spoken, NULL, 0, 0, 374, 9, start, 0, 0).rows;
    int frameY = 240 - 10 - (count > 3 ? count : 3) * LEADING;
    u16 *tmp = bot;
    if (!styled[spoken].nameless) {
      bot = top;
      if (spoken >= STAIRS_LINE) {
        Speaker s = speakers[spoken - STAIRS_LINE];
        int w = s.n > 3 ? s.n * textCell + 14 : 65;
        int right = 399 - w;
        int x = s.actor == PLAYER_ACTOR ? right : 1;
        for (int j = 0; j < LEN(cast); j++)
          if (cast[j].pose && poses[cast[j].pose - 1].who == s.actor &&
              (cast[j].x > 0 || cast[j].corner > 0))
            x = right;
        if (stage == WORLD && s.actor) {
          if (direction.nameSides[0] == s.actor)
            x = 1;
          if (direction.nameSides[1] == s.actor)
            x = right;
        }
        panel(x, frameY-31, w, 32);
        const u16 *name = (const u16 *)(artAt(s.text));
        for (int j = 0; j < s.n; j++)
          glyph(top, name[j], x + (w - s.n * textCell)/2 + j * textCell, frameY-22,
                WHITE);
      } else {
        panel(334, frameY-31, 65, 32);
        panelText(lines[spoken].novel == 2 ? 37 : 2, 366, frameY-15, WHITE);
      }
    }
    bot = top;
    panel(0, frameY, 400, 240-frameY);
    bot = tmp;
    Layout l =
        typeset(spoken, top, 10, frameY+6, 374, 9, start,
                spoken == line && mode != CHOOSE ? revealed : 160, WHITE);
    if (spoken == line)
      cursor = l;
  }
  nextOffset = cursor.next;
  if (mode != TALK || revealed < pageLimit() || (automatic() && !nextOffset))
    return;
  int lower = lines[line].novel == 1;
  int x = cursor.x + 3, y0 = cursor.y + 5;
  if (x > (lower ? 303 : 385)) {
    x = lower ? 300 : 383;
    y0 = cursor.y + 14;
  }
  arrow(lower ? bot : top, x, y0);
}
