// 256x192 -> 320x240. Reconstruct the 12x11 bitmap at 5:4 using exact
// source coverage in quarter-pixels, keeping the original glyph indices.
enum { CELL = 15, GLYPH_H = 14, LEADING = 18 };
static void dsLetter(u16 *fb, const Glyph *g, int x, int y, int color) {
  static const int spill[5] = {0, 3, 2, 1, 0};
  for (int j = 0; j < GLYPH_H; j++) {
    int r = j * 4 / 5, dy = spill[j%5];
    unsigned a = g->row[r], b = r < 10 ? g->row[r+1] : 0;
    if (!(a | b)) continue;
    for (int i = 0; i < CELL; i++) {
      int col = i * 4 / 5, dx = spill[i%5];
      unsigned v = a >> col, w = b >> col;
      int coverage = ((v & 1)*(4-dx) + ((v>>1)&1)*dx)*(4-dy)
                   + ((w & 1)*(4-dx) + ((w>>1)&1)*dx)*dy;
      if (coverage < 3) continue;
      int c = color;
      if (coverage < 12) {
        int k = coverage + 3;
        c = ((((color & 0xf81f)*k) >> 4) & 0xf81f)
            | ((((color & 0x7e0)*k) >> 4) & 0x7e0);
      }
      pixel(fb, x+i+1, y+j+1, 0);
      pixel(fb, x+i, y+j+1, 0);
      pixel(fb, x+i, y+j, c);
    }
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
