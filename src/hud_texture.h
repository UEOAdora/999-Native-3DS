#pragma once
// Keep only the visible 3x DS controls on the GPU. The map, arrows and
// selected item never depend on the lifetime of the room background.
#include "room_hud.h"
__asm__(".section .rodata.assets,\"a\"\n.balign 4\n.global hudPixels\n"
        "hudPixels:\n.incbin \"" UI_DIR "room-hud.bin\"\n.text");
extern const u16 hudPixels[];
_Static_assert(HUD_COUNT == LEN(items) + LEN(roomItems), "HUD item order");
enum { H_ITEM, H_FILE, H_MAP, H_PREV, H_NEXT, H_BACK, H_HELD, H_COUNT };
static const int hudUV[H_COUNT][2] = {
    {1,1}, {1,53}, {1,105}, {151,108}, {205,108}, {1,157}, {177,1}};
typedef struct { int x, y, w, h, source; } HudQuad;
static HudQuad hudQuad[H_COUNT];
static C3D_Tex hudTex;
static int hudVisible, hudDirty;

static void roomSprite(int slot, int x, int y, int pos, int w, int h) {
  const u16 *src = hudPixels + pos;
  if (!hudTex.data) {
    // A missing optional cache must not prevent a low-memory system boot.
    int dw = w * 5 / 12, dh = h * 5 / 12;
    for (int j = 0; j < dh; j++)
      for (int i = 0; i < dw; i++) {
        u16 c = src[((j * h + h / 2) / dh) * w + (i * w + w / 2) / dw];
        if ((c & 15) && x+i < 320 && y+j < 240)
          bot[morton(x+i, y+j, 512)] = c;
      }
    return;
  }
  HudQuad *q = &hudQuad[slot];
  if (q->source != pos + 1) {
    int u = hudUV[slot][0], v = hudUV[slot][1];
    u16 *dst = hudTex.data;
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++)
        dst[morton(u+i,v+j,256)] = *src++;
    hudDirty = 1;
  }
  *q = (HudQuad){x, y, w, h, pos + 1};
  hudVisible |= 1 << slot;
}

static void drawHudSprites(void) {
  if (hudDirty) {
    C3D_TexFlush(&hudTex);
    hudDirty = 0;
  }
  for (int j = 0; j < H_COUNT; j++)
    if (hudVisible & (1 << j)) {
      HudQuad q = hudQuad[j];
      draw(&hudTex, hudUV[j][0], hudUV[j][1], q.w, q.h, q.x, q.y,
           q.w * 5 / 12, q.h * 5 / 12);
    }
}
