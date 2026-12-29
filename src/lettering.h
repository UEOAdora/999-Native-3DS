// Only game text changes strike. Menu labels use the fixed UI atlas.
#include "story_font.h"
enum { GLYPH_H = 16, LEADING = 18 };
_Static_assert(LEN(storyFontSong) == LEN(glyphs) && LEN(storyFontDot) == LEN(glyphs), "Story font layout");
_Static_assert(LEN(roomFontSong) == LEN(dsCharacters) && LEN(roomFontDot) == LEN(dsCharacters), "Room font layout");
static const u16 (*storyFont)[GLYPH_H] = storyFontSong;
static const u16 (*roomFont)[GLYPH_H] = roomFontSong;
static int textCell = 16;
static void selectTextFont(int dot) {
  storyFont = dot ? storyFontDot : storyFontSong;
  roomFont = dot ? roomFontDot : roomFontSong;
  textCell = dot ? 15 : 16;
}
static void dsLetter(u16 *fb, const u16 *rows, int x, int y, int color) {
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
