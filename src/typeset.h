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
  dsLetter(fb, storyFont[symbol & 0xfff], x, y, color);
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
    int advance = v & 0x4000 ? buttonArt[v & 15].w + 1 : textCell;
    // Keep closing punctuation with its preceding character on wrapped lines.
    int keep = 0;
    if (l.x + advance + 2 * textCell > x + width) {
      while (keep < 2 && j + 1 + keep < text.length &&
             (str[j + 1 + keep] & 0x1000))
        keep++;
    }
    if (v == 0x2000 || l.x + advance + textCell * keep > x + width) {
      if (l.rows == maxRows) {
        l.next = j + (v == 0x2000);
        if (l.next >= text.length)
          l.next = 0;
        break;
      }
      ++l.rows;
      l.y += LEADING;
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
// Choices share the same measured wrap points and touch rows as the panel.
static int choiceLabel(int id, int y) {
  Layout all = typeset(id, NULL, 0, 0, 264, 2, 0, 0, 0);
  int start = 0, left = 160;
  y += all.rows == 1 ? 11 : 2;
  for (int row = 0; row < all.rows; row++) {
    Layout part = typeset(id, NULL, 0, 0, 264, 1, start, 0, 0);
    int x = 160 - part.x/2;
    if (x < left) left = x;
    typeset(id, bot, x, y, 264, 1, start, 160, WHITE);
    start = part.next;
    y += 17;
  }
  return left;
}
