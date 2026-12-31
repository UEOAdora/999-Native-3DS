// The original ACG names and staff list use a private, two-byte glyph index.
static void dsString(u16 *fb, int index, int n, int x, int y, int color) {
  for (int k = 0; k < n; k++) {
    const Glyph *g = dsCharacters + dsText[index + k];
    for (int r = 0; r < 11; r++)
      for (int col = 0; col < 12; col++)
        if ((g->row[r] >> col) & 1) {
          pixel(fb, x + col + 1, y + r + 1, INK);
          pixel(fb, x + col, y + r, color);
        }
    x += 12;
  }
}
// Glyphs are shared by all views. No per-frame measurement or SD reads.
static void objectTitle(int index, int topY) {
  _Static_assert(LEN(objectCaptions) == LEN(roomActions) + 1,
                 "mismatched room captions");
  int x = 160 - objectCaptions[index].width / 2;
  for (int i = objectCaptions[index].start; i < objectCaptions[index + 1].start;
       i++) {
    int c = objectLetters[i];
    for (int y = 0; y < 20; y++) {
      int row = objectBits[c][y];
      for (int col = 0; row; col++, row >>= 1)
        if (row & 1)
          pixel(bot, x + col, topY + y, WHITE);
    }
    x += objectWidths[c];
  }
}
static void itemName(u16 *fb, int index, int cx, int y, int color, int full) {
  RoomModel m = roomModels[index];
  int n = full ? m.chars : low(12, m.chars);
  if (n*textCell > (full ? 312 : 144)) {
    dsString(fb, m.name, n, cx-n*6, y, color);
    return;
  }
  int left = cx - n*textCell/2;
  for (int i = 0; i < n; i++)
    dsLetter(fb, roomFont[dsText[m.name+i]], left + i*textCell, y-1, color);
}
static void caption(u16 *fb, const u8 *src, int x, int y, int c) {
  centeredMask(fb, src + 2, 40, x, y + 10, c);
}
static void staffDraw(void) {
  Roll roll = rolls[staffAt];
  box(top, 0, 0, 400, 240, 0x0002);
  box(bot, 0, 0, 320, 240, 0x0002);
  for (int i = 0; i < roll.count; i++) {
    StaffLine s = staffLines[roll.first + i];
    int y = s.y - staffTime / 2;
    if (y > 239)
      break;
    if (y >= -11)
      dsString(top, s.text, s.count, 200 - s.count * 6, y,
               s.role ? GOLD : WHITE);
  }
  caption(bot, staffHelp, 160, 93, AQUA);
  int amount = low(240, staffTime * 120 / roll.height);
  box(bot, 40, 132, 240, 2, SEA);
  box(bot, 40, 132, amount, 2, GOLD);
  caption(bot, creditHelp, 160, 202, WHITE);
}
static void inspection(void) {
  int index = options[cur];
  box(bot, 0, 0, 320, 240, INK);
  itemName(bot, index, 160, 10, GOLD, 1);
  int width = inspectionWidth();
  outline(bot, 158 - width / 2, 30, width + 4, ITEM_H + 4, SEA);
  campaignModel(index);
  caption(top, dragging ? rotateHelp : previewHelp, 200, 214, WHITE);
  caption(bot, zoomHelp, 53, 211, AQUA);
  caption(bot, detailHelp, 160, 211, AQUA);
  caption(bot, backHelp, 267, 211, WHITE);
}
// Leave sprite pixels in the SD bank at their PC resolution. The software
// viewport composites these pieces only when a mechanism changes state.
static int spriteSource, spriteCount;
static u16 spriteData[3 * 240 * 240];
static int loadPieces(const Sprite *src, int count) {
  if (spriteSource == src->offset && spriteCount == count)
    return 1;
  int pixels = 0;
  spriteSource = spriteCount = 0;
  for (int i = 0; i < count; i++) {
    int bytes = src[i].w * src[i].h * 2;
    if (pixels + bytes / 2 > LEN(spriteData) ||
        !bankRead(7, src[i].offset, spriteData + pixels, bytes))
      return 0;
    pixels += bytes / 2;
  }
  spriteSource = src->offset;
  spriteCount = count;
  return 1;
}
static void puzzlePiece(u16 *fb, const Sprite *src, int n, int i, int x, int y,
                        int w, int h, int tilt) {
  if ((unsigned)i >= n || !loadPieces(src, n))
    return;
  const u16 *data = spriteData;
  for (int j = 0; j < i; j++)
    data += src[j].w * src[j].h;
  Sprite s = src[i];
  int ca = (int)(cosf(tilt * 0.785398163f) * 1024),
      sa = (int)(sinf(tilt * 0.785398163f) * 1024);
  for (int v = 0; v < h; v++)
    for (int u = 0; u < w; u++) {
      int a = ca * (u - w / 2) + sa * (v - h / 2) + 512 * w,
          b = ca * (v - h / 2) - sa * (u - w / 2) + 512 * h;
      if (a < 0 || b < 0 || a >= 1024 * w || b >= 1024 * h)
        continue;
      int c = data[b * s.h / (1024 * h) * s.w + a * s.w / (1024 * w)];
      if (c)
        pixel(fb, x + u, y + v, c);
    }
}
typedef struct { int offset, bytes, w, h; } ControlImage;
#include "device_art.h"
__asm__(".section .rodata.assets,\"a\"\n.balign 4\n.global deviceArt\n"
        "deviceArt:\n.incbin \"local/device-art.bin\"\n.text");
extern const char deviceArt[];
extern int LZ4_decompress_safe(const char *, char *, int, int);
// Decode only on board changes. Reuse the tile scratch space, invalidating
// its old sprite-bank key before drawing the next uncompressed piece.
static void controlAt(int index, int x, int y, int highlight) {
  if ((unsigned)index >= LEN(controls))
    return;
  ControlImage a = controls[index];
  int bytes = 2*a.w*a.h;
  spriteCount = 0;
  if (bytes > sizeof spriteData ||
      LZ4_decompress_safe(deviceArt+a.offset, (char *)spriteData, a.bytes, bytes) != bytes)
    return;
  for (int v=0; v<a.h; ++v)
    for (int u=0; u<a.w; ++u) {
      int c=spriteData[v*a.w+u];
      if (c)
        pixel(bot,x+u,y+v,highlight && c>0xb000 ? GOLD : c);
    }
}
static void controlCenter(int index, int x, int y) {
  if ((unsigned)index < LEN(controls))
    controlAt(index, x-controls[index].w/2, y-controls[index].h/2, 0);
}
// PC action.fld uses a 960x544 canvas. Scale the centers and plate
// diameter together. The top view zooms in without stretching the circles.
static const int gearX[] = {448, 548, 380}, gearY[] = {181, 303, 329};
typedef struct { int x, y, w, h; } GearArrow;
static const GearArrow gearArrows[] = {
    {60, 24, 42, 52}, {203, 24, 42, 52},
    {135, 171, 60, 35}};
static void gearStack(void) {
  for (int slot = 0; slot < 3; ++slot) {
    int i = gearAt(slot);
    if (i < 0)
      continue;
    puzzlePiece(top, gears, LEN(gears), i,
                gearScreenX(gearX[slot], GEAR_LARGE) - GEAR_LARGE/2,
                gearScreenY(gearY[slot], GEAR_LARGE) - GEAR_LARGE/2,
                GEAR_LARGE, GEAR_LARGE, board[3+i]);
    int x = gearScreenX(gearX[slot], GEAR_SMALL);
    int y = gearScreenY(gearY[slot], GEAR_SMALL);
    puzzlePiece(bot, gears, LEN(gears), i, x-GEAR_SMALL/2, y-GEAR_SMALL/2,
                GEAR_SMALL, GEAR_SMALL, board[3+i]);
    if (cur == slot && !gearHold) {
      int dx = slot == 0 ? 0 : slot == 1 ? 1 : -1;
      for (int k = 0; k < 9; ++k) {
        if (dx)
          box(bot, x + dx*(48+k), y-k, 1, 1+2*k, GOLD);
        else
          box(bot, x-k, y-48-k, 1+2*k, 1, GOLD);
      }
    }
  }
  for (int i = 0; i < 3 && !gearHold; ++i) {
    GearArrow a = gearArrows[i];
    controlAt(ART_ARROWS+i, a.x, a.y, i == cur);
  }
}
