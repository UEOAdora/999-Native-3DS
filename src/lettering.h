// The DS cell has 11 ink columns plus a spacer. Keep the 5:4 layout.
enum { CELL = 15, GLYPH_H = 14, LEADING = 18 };

// Grow each third by one pixel. Prefer gaps over duplicating strokes,
// breaking ties near the ideal sampling position.
static unsigned repeatMask(const int ink[11]) {
  unsigned mask = 0;
  for (int mid = 2; mid <= 8; mid += 3) {
    int best = mid;
    for (int i = mid-1; i <= mid+1; i++)
      if (ink[i] < ink[best]) best = i;
    mask |= 1u << best;
  }
  return mask;
}

static void fitLetter(const Glyph *g, u16 out[GLYPH_H]) {
  int cols[11] = {0}, rows[11] = {0};
  for (int j = 0; j < 11; j++)
    for (unsigned m = g->row[j] & 0x7ff; m; m &= m-1) {
      cols[__builtin_ctz(m)]++;
      rows[j]++;
    }
  unsigned dx = repeatMask(cols), dy = repeatMask(rows);
  int y = 0;
  for (int j = 0; j < 11; j++) {
    unsigned row = 0;
    for (int i = 10; i >= 0; i--) {
      unsigned bit = (g->row[j] >> i) & 1;
      row = (row << 1) | bit;
      if (dx & (1u << i)) row = (row << 1) | bit;
    }
    out[y++] = row;
    if (dy & (1u << j)) out[y++] = row;
  }
}

static void dsLetter(u16 *fb, const Glyph *g, int x, int y, int color) {
  // Both DS glyph tables are immutable. Cache shapes independently of tint.
  static struct { const Glyph *key; u16 rows[GLYPH_H]; } cache[512];
  unsigned slot = ((uintptr_t)g / sizeof *g) % 512;
  u16 *rows = cache[slot].rows;
  if (cache[slot].key != g) {
    fitLetter(g, rows);
    cache[slot].key = g;
  }
  // A one-pixel outline shares the blank column between adjacent cells.
  unsigned prev = 0, ink = 0;
  for (int j = -1; j <= GLYPH_H; j++) {
    unsigned next = j+1 < GLYPH_H ? rows[j+1] : 0;
    unsigned edge = ((prev | next) << 1 | ink | (ink << 2)) & ~(ink << 1);
    for (unsigned m = edge; m; m &= m-1)
      pixel(fb, x + (int)__builtin_ctz(m) - 1, y+j, 0);
    for (unsigned m = ink; m; m &= m-1)
      pixel(fb, x + (int)__builtin_ctz(m), y+j, color);
    prev = ink;
    ink = next;
  }
}

// Centre visible strokes within a 20-pixel label line, ignoring mask padding.
static void centeredMask(u16 *fb, const u8 *bits, int stride, int cx, int cy,
                         int color) {
  int x0 = stride*8, x1 = -1, y0 = 20, y1 = -1;
  for (int y = 0; y < 20; y++)
    for (int i = 0; i < stride; i++) {
      unsigned m = bits[y*stride+i];
      if (!m) continue;
      int l = i*8 + __builtin_ctz(m), r = i*8 + 31 - __builtin_clz(m);
      if (l < x0) x0 = l;
      if (r > x1) x1 = r;
      if (y < y0) y0 = y;
      y1 = y;
    }
  int left = cx - (x0+x1+1)/2, topY = cy - (y0+y1+1)/2;
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
      if ((bits[y*stride+x/8] >> (x%8)) & 1)
        pixel(fb, left+x, topY+y, color);
}
