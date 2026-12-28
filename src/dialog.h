// NDS dialogue and narrative windows advance independently.
static int revealed;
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
      revealed >= styled[line].length)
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
  revealed += n;
  nextGlyph += n * textStep();
  dirty = 1;
}
static void glyph(u16 *fb, u16 symbol, int x, int y, int color) {
  if (symbol & 0x4000) {
    Sprite s = buttonArt[symbol & 15];
    const u16 *pix = (const u16 *)(artAt(s.offset));
    for (int j = 0; j < s.h; j++)
      for (int i = 0; i < s.w; i++)
        if (pix[j * s.w + i])
          pixel(fb, x + i, y + j - 2, pix[j * s.w + i]);
    return;
  }
  const Glyph *g = &glyphs[symbol & 0x0fff];
  for (int j = 0; j < 11; j++)
    for (int i = 0; i < 12; i++)
      if ((g->row[j] >> i) & 1) {
        pixel(fb, x + i + 1, y + j + 1, 0);
        pixel(fb, x + i, y + j + 1, 0);
        pixel(fb, x + i, y + j, color);
      }
}
typedef struct {
  int rows, x, y, next;
} Layout;
static Layout typeset(int id, u16 *fb, int x, int y, int width, int maxRows,
                      int start, int limit, int color) {
  TextInfo text = styled[id];
  const u16 *str = (const u16 *)(artAt(text.text));
  Layout l = {1, x, y, 0};
  for (int j = start; j < text.length; j++) {
    u16 v = str[j];
    int advance = v & 0x4000 ? buttonArt[v & 15].w + 1 : 12;
    // Keep closing punctuation with its preceding character on wrapped lines.
    int keep = 0;
    if (l.x + advance + 24 > x + width) {
      while (keep < 2 && j + 1 + keep < text.length &&
             (str[j + 1 + keep] & 0x1000))
        keep++;
    }
    if (v == 0x2000 || l.x + advance + 12 * keep > x + width) {
      if (l.rows == maxRows) {
        l.next = j + (v == 0x2000);
        if (l.next >= text.length)
          l.next = 0;
        break;
      }
      ++l.rows;
      l.y += 17;
      l.x = x;
      if (v == 0x2000)
        continue;
    }
    if (fb && j < limit)
      glyph(fb, v, l.x, l.y, v & 0x8000 ? GOLD : color);
    l.x += advance;
  }
  return l;
}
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
    int n = typeset(id, NULL, 0, 0, 284, 9, 0, 160, 0).rows;
    y -= 17 * n + 5;
    if (y < 32)
      break;
    if (i == historyCount - historyPage) {
      box(bot, 9, y - 3, 300, n * 17 + 3, 0x122b);
      box(bot, 9, y - 3, 2, n * 17 + 3, AQUA);
    }
    typeset(id, bot, 16, y, 284, 9, 0, 160,
            lines[id].novel == 1 ? WHITE : GOLD);
  }
  panelText(521, 53, 220, historyPage < historyCount ? AQUA : SEA);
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
            17;
    if (end + h > 12 + rows * 17 && n != novelCount - 1)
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
    y += l.rows * 17;
  }
  if (spoken >= 0) {
    u16 *tmp = bot;
    if (!styled[spoken].nameless) {
      bot = top;
      if (spoken >= STAIRS_LINE) {
        Speaker s = speakers[spoken - STAIRS_LINE];
        int x = s.actor == PLAYER_ACTOR ? 334 : 1;
        for (int j = 0; j < LEN(cast); j++)
          if (cast[j].pose && poses[cast[j].pose - 1].who == s.actor &&
              (cast[j].x > 0 || cast[j].corner > 0))
            x = 334;
        if (stage == WORLD && s.actor) {
          if (direction.nameSides[0] == s.actor)
            x = 1;
          if (direction.nameSides[1] == s.actor)
            x = 334;
        }
        panel(x, 148, 65, 32);
        const u16 *name = (const u16 *)(artAt(s.text));
        int advance = s.n > 4 ? 8 : 12;
        for (int j = 0; j < s.n; j++)
          glyph(top, name[j], x + 32 - s.n * advance / 2 + j * advance, 158,
                WHITE);
      } else {
        panel(334, 148, 65, 32);
        label(lines[spoken].novel == 2 ? 37 : 2, 350, 152, WHITE);
      }
    }
    bot = top;
    panel(0, 179, 400, 61);
    bot = tmp;
    Layout l =
        typeset(spoken, top, 10, 186, 378, 3, spoken == line ? offset : 0,
                spoken == line && mode != CHOOSE ? revealed : 160, WHITE);
    if (spoken == line)
      cursor = l;
  }
  nextOffset = cursor.next;
  if (mode != TALK || revealed < styled[line].length || automatic())
    return;
  int lower = lines[line].novel == 1;
  int x = cursor.x + 3, y0 = cursor.y + 4;
  if (x > (lower ? 303 : 385)) {
    x = lower ? 300 : 383;
    y0 = cursor.y + 12;
  }
  arrow(lower ? bot : top, x, y0);
}
