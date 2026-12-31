#include <citro2d.h>
#include "casino_layers.h"
static C3D_RenderTarget *screens[2];
static u64 gearHold;
enum { GEAR_SMALL = 92, GEAR_LARGE = 144 };
static int gearScreenX(int x, int size) {
  return (size == GEAR_SMALL ? 160 : 200) +
         (x - (size == GEAR_SMALL ? 480 : 464)) * size / 240;
}
static int gearScreenY(int y, int size) {
  return size == GEAR_SMALL ? y*size/240 : 120+(y-255)*size/240;
}
static C3D_Tex previous;
static int previousId = -1;
static C3D_Tex backgrounds[2], uiTex[2], atlas;
#define CLOCK_FIRST (LEN(sprites) + LEN(systemSprites))
#define NUM_SPRITES (CLOCK_FIRST + LEN(clockDigits))
_Static_assert(LEN(clockDigits) == 10, "Opening countdown needs all digits 9 to 0");
static Sprite getSprite(int i) {
  if (i >= CLOCK_FIRST)
    return clockDigits[i - CLOCK_FIRST];
  return i < LEN(sprites) ? sprites[i] : systemSprites[i - LEN(sprites)];
}
static int textureId[2] = {-1, -1}, iconX[NUM_SPRITES], iconY[NUM_SPRITES];
#define SHADE 2
#include "morton.h"
static void draw(C3D_Tex *, int, int, int, int, float, float, float, float);
#include "hud_texture.h"
// Draw into the mapped PICA texture after the previous GPU frame has finished.
// No linear-to-Morton conversion of both full screens for each revealed glyph.
static inline u16 packedUI(int c) {
  return c == SHADE
             ? 11
             : (c & 0xf000) | ((c << 1) & 0xf00) | ((c << 3) & 0xf0) | 15;
}
static inline void pixel(u16 *fb, int x, int y, int c) {
  if ((unsigned)x >= 400 || (unsigned)y >= 240)
    return;
  fb[morton(x, y, 512)] = packedUI(c);
}
// Reuse the lower scene texture for pre-tiled, 3x DS utility pages.
__asm__(".section .rodata.assets,\"a\"\n.balign 4\n.global toolPixels\n"
        "toolPixels:\n.incbin \"" UI_DIR "tool-pages.bin\"\n.text");
extern const u16 toolPixels[];
enum { LCD_PAGE = -10, INDEX_PAGE = -11 };
static int toolPage, toolRows, toolTabs[6];
static char lcdText[2][20];
static void beginUI(void) {
  hudVisible = 0;
  toolPage = toolRows = 0;
  // gspWaitForVBlank already paces the outer loop. An additional FrameSync
  // here would drop every other refresh during fades and hold each streamed
  // frame.
  C3D_FrameBegin(0);
  top = uiTex[0].data;
  bot = uiTex[1].data;
  if (film < 0 && panStart < 0) {
    memset(top, 0, 512 * 240 * sizeof(u16));
    memset(bot, 0, 512 * 240 * sizeof(u16));
  }
}
static bool setup(void) {
  if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE) || !C2D_Init(512))
    return false;
  C2D_Prepare();
  for (int i = 0; i < 2; i++) {
    screens[i] = C2D_CreateScreenTarget(i ? GFX_BOTTOM : GFX_TOP, GFX_LEFT);
    if (!screens[i] || !C3D_TexInit(&backgrounds[i], 1024, 1024, GPU_RGB565) ||
        !C3D_TexInit(&uiTex[i], 512, 256, GPU_RGBA4))
      return false;
    C3D_TexSetFilter(&backgrounds[i], GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetFilter(&uiTex[i], GPU_NEAREST, GPU_NEAREST);
  }
  if (!C3D_TexInit(&atlas, 1024, 1024, GPU_RGBA5551))
    return false;
  C3D_TexSetFilter(&atlas, GPU_LINEAR, GPU_LINEAR);
  memset(atlas.data, 0, 1024 * 1024 * 2);
  int x = 0, y = 0, h = 0;
  int order[NUM_SPRITES];
  for (int i = 0; i < NUM_SPRITES; i++) {
    int j = i;
    while (j && getSprite(order[j - 1]).h < getSprite(i).h) {
      order[j] = order[j - 1];
      j--;
    }
    order[j] = i;
  }
  for (int j0 = 0; j0 < NUM_SPRITES; j0++) {
    int i = order[j0];
    Sprite s = getSprite(i);
    if (x + s.w > 1024) {
      x = 0;
      y += h + 2;
      h = 0;
    }
    if (y + s.h > 1024)
      return false;
    iconX[i] = x;
    iconY[i] = y;
    const u16 *src = (const u16 *)(artAt(s.offset));
    for (int k = 0; k < LEN(clueIcons); k++)
      if (i == 37 + clueIcons[k].scene)
        src = cluePixels + clueIcons[k].fn;
    for (int j = 0; j < s.h; j++)
      for (int k = 0; k < s.w; k++)
        ((u16 *)atlas.data)[morton(x + k, y + j, 1024)] = src[j * s.w + k];
    x += s.w + 2;
    if (h < s.h)
      h = s.h;
  }
  C3D_TexFlush(&atlas);
  if (C3D_TexInit(&previous, 1024, 1024, GPU_RGB565))
    C3D_TexSetFilter(&previous, GPU_LINEAR, GPU_LINEAR);
  if (C3D_TexInit(&hudTex, 256, 256, GPU_RGBA4)) {
    memset(hudTex.data, 0, 256 * 256 * sizeof(u16));
    C3D_TexSetFilter(&hudTex, GPU_LINEAR, GPU_LINEAR);
  }
  return true;
}
// A scene is reusable until one of its own visible overlays changes.
static u32 textureMask[2];
static int grayCache[2];
_Static_assert(LEN(layers) <= 32, "Extend the room visibility mask");

static int chartOpen(void);
static int worldTex(int id) {
  if (stage != WORLD || !world.room)
    return -1;
  int i = actualView(world.view), j = actualView(world.home);
  return roomViews[i].tex == id ? i : roomViews[j].tex == id ? j : -1;
}
static int applyLayers(void *dst, int pic, int bytes) {
  if (pic < 0)
    return 1;
  for (int i = layerStart(pic); i >= 0; i = nextLayer[i]) {
    RoomLayer l = roomLayers[i];
    if (!panelVisible(pic, i))
      continue;
    int offset = 0;
    for (int k = 0; k < LEN(clueLayers); k++)
      if (l.pos == clueLayers[k].original) {
        offset = clueLayers[k].offset;
        l.size = clueLayers[k].size;
      }
    u32 *data = malloc(l.size);
    if (!data || !(offset ? bankRead(7, offset, data, l.size)
                          : readStory(data, l.pos, l.size))) {
      free(data);
      return 0;
    }
    int count = l.size / 4;
    for (int j = 0; j < count;) {
      if (j + 2 > count) {
        free(data);
        return 0;
      }
      u32 at = data[j++], n = data[j++];
      if (at > bytes / 8 || n > bytes / 8 - at || n > (count - j) / 2) {
        free(data);
        return 0;
      }
      memcpy((u8 *)dst + 8 * at, data + j, 8 * n);
      j += 2 * n;
    }
    free(data);
  }
  return 1;
}
static u32 visibleLayers(int id) {
  if (stage == WORLD) {
    int pic = worldTex(id);
    u32 value = 0;
    for (int i = layerStart(pic); i >= 0; i = nextLayer[i])
      value = value * 31 + panelVisible(pic, i);
    return value;
  }
  if (stage != 1)
    return 0;
  int active = id == sceneImage ? view : homeView();
  if (id != pictures[active])
    return 0;
  u32 mask = 0;
  for (int j = 0; j < LEN(layers); j++)
    if (shown[j] && layers[j].scene == active)
      mask |= 1u << j;
  return mask;
}

// Printed text uses the same visibility as its originating item layer.
// A picked-up note must disappear even after a save load or chart replay.
static void cabinClues(u16 *dst, int id, u32 mask) {
  for (int k = 0; k < LEN(clueDecals); k++) {
    ClueDecal d = clueDecals[k];
    if (pictures[d.scene] != id)
      continue;
    if (d.object >= 0) {
      int visible = 0;
      for (int i = 0; i < LEN(layers); i++)
        if ((mask & (1u << i)) && layers[i].scene == d.scene &&
            layers[i].obj == d.object)
          visible = 1;
      if (!visible)
        continue;
    }
    for (int y = 0; y < d.h; y++)
      for (int x = 0; x < d.w; x++)
        dst[morton(d.x + x, d.y + y, 1024)] =
            cluePixels[d.offset + y * d.w + x];
  }
}
// The 2x DS screens are smaller than the PC scene buffers. Reuse their
// storage and use a 512-pixel stride without allocating another GPU texture.
static C3D_Tex dsPage[2];
static int dsScale[2];
static void loadPage(int slot, u32 pos, const u16 *original, int tiled) {
  C3D_Tex *view = dsPage + slot;
  *view = backgrounds[slot];
  int scale = bankRead(7, pos, view->data, 512 * 384 * 2) ? 2 : 1;
  dsScale[slot] = scale;
  view->width = view->height = 256 * scale;
  view->size = view->width * view->height * 2;
  C3D_TexSetWrap(view, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
  u16 *dst = view->data;
  if (scale == 1) {
    if (tiled)
      memcpy(dst, original, 256 * 192 * 2);
    else
      for (int y = 0; y < 192; y++)
        for (int x = 0; x < 256; x++)
          dst[morton(x, y, 256)] = original[y * 256 + x];
  }
  // Extend the bottom edge for linear filtering at high internal resolutions.
  int h = 192 * scale, w = view->width;
  for (int x = 0; x < w; x++)
    dst[morton(x, h, w)] = dst[morton(x, h - 1, w)];
  GSPGPU_FlushDataCache(dst, w * (h + 8) * 2);
}
static int mapIndex(int id) {
  for (int j = 0; j < LEN(roomMaps); j++)
    if (roomMaps[j] == id)
      return j;
  return -1;
}
static void loadScene(int slot, int id) {
  if (id < 0)
    return;
  u32 mask = visibleLayers(id);
  int gray = stage == WORLD && direction.mono[slot] && id >= SCENE_BANK;
  if (textureId[slot] == id && textureMask[slot] == mask &&
      grayCache[slot] == gray)
    return;
  grayCache[slot] = gray;
  textureId[slot] = id;
  textureMask[slot] = mask;
  u16 *dst = backgrounds[slot].data;
  if (id >= SCENE_BANK) {
    const CameraImage *cam = cameraImage(id);
    int supplement = cam ? (gray && cam->gray ? cam->gray : cam->color) : 0;
    int bytes = 1024 * 544 / 2 *
                (supplement      ? cam->nx * cam->ny
                 : id == TALL_BG ? 2
                                 : 1);
    if (supplement) {
      if (!bankRead(7, supplement, dst, bytes)) {
        textureId[slot] = -1;
        mode = ERROR;
        return;
      }
      GSPGPU_FlushDataCache(dst, bytes);
      return;
    }
    // Images from the world pack extend beyond 0x70000000. Use a disjoint
    // texture range so their offsets cannot accidentally select the UI bank.
    if ((id >= 0x74000000 ? bankRead(7, id - 0x74000000, dst, bytes)
                          : readStory(dst, id - SCENE_BANK, bytes)) &&
        applyLayers(dst, worldTex(id), bytes))
      GSPGPU_FlushDataCache(dst, bytes);
    else
      textureId[slot] = -1;
    return;
  }
  const u8 *src = artAt(id) + 4;
  int map = mapIndex(id);
  if (map >= 0) {
    loadPage(slot, mapsHD[map], (const u16 *)src, 0);
    return;
  } else if (*artAt(id) == 'P') {
    // Four 4x4 blocks form a PICA tile. Each already contains a byte
    // offset into the shared RGB565 palette and Morton-ordered selectors.
    for (int y = 0; y < 544; y += 8) {
      u16 *out = dst + 1024 * y;
      for (int block = 0; block < 960 / 2; block++, src += 8, out += 16) {
        u32 offset, bits;
        memcpy(&offset, src, 4);
        memcpy(&bits, src + 4, 4);
        const u16 *pal = (const u16 *)(artAt(offset));
#pragma clang loop unroll(full)
        for (int j = 0; j < 16; j++) {
          out[j] = pal[bits & 3];
          bits >>= 2;
        }
      }
    }
  } else {
    for (int y = 0; y < 544; y += 8)
      memcpy(dst + 1024 * y, src + y * 960 * 2, 960 * 8 * 2);
  }
  for (int i = 0; i < LEN(layers); i++) {
    if (!(mask & (1u << i)))
      continue;
    Layer l = layers[i];
    const u16 *pixels = (const u16 *)(artAt(l.offset));
    for (int y = 0; y < l.h; y += 8) {
      u16 *out = dst + (y + l.y) * 1024 + l.x * 8;
      for (int x = 0; x < l.w * 8; x++) {
        u16 c = *pixels++;
        if (c & 1)
          out[x] = (c & 0xffc0) | ((c >> 1) & 31);
      }
    }
  }
  cabinClues(dst, id, mask);
  GSPGPU_FlushDataCache(dst, 544 * 1024 * 2);
}
static void drawTint(C3D_Tex *tex, int x, int y, int w, int h, float dx,
                     float dy, float dw, float dh, C2D_ImageTint *tint) {
  Tex3DS_SubTexture uv = {w,
                          h,
                          (float)x / tex->width,
                          1.f - (float)y / tex->height,
                          (float)(x + w) / tex->width,
                          1.f - (float)(y + h) / tex->height};
  C2D_Image img = {tex, &uv};
  C2D_DrawImageAt(img, dx, dy, 0, tint, dw / w, dh / h);
}
static void draw(C3D_Tex *tex, int x, int y, int w, int h, float dx, float dy,
                 float dw, float dh) {
  drawTint(tex, x, y, w, h, dx, dy, dw, dh, NULL);
}
static void icon(int id, int x, int y, int w, int h) {
  Sprite s = getSprite(id);
  draw(&atlas, iconX[id], iconY[id], s.w, s.h, x, y, w, h);
}
// Portlib contains the TurboJPEG ABI but not its headers.
extern void *tjInitDecompress(void);
extern int tjDecompress2(void *, const unsigned char *, unsigned long,
                         unsigned char *, int, int, int, int, int);
extern int tjDestroy(void *);
static void *decoder;

// Retain native video in the package. Use scaled IDCT if full frames miss the
// deadline.
static int movieScale = 1;
static void drawFilm(int isPan) {
  if (isPan) {
    Clip part = panTiles[panStart + panDir * panStep];
    textureId[0] = -1;
    video = sceneTexture(backgrounds, backgrounds[0].data);
    if (!readArt(video.data, part.pos, part.n))
      return;
    GSPGPU_FlushDataCache(video.data, part.n);
    return;
  }
  if (streaming) {
    textureId[0] = textureId[1] = -1;
    if (prefetched == filmFrame ||
        readVideo(backgrounds + (filmFrame & 1), filmFrame))
      return;
  }
  if (film >= LEN(films))
    return;
  static u64 last;
  if (filmFrame == 0)
    last = osGetTime();
  else if (filmFrame > 0 && osGetTime() - last > 180)
    movieScale = 2;
  last = osGetTime();
  int w = film ? 960 / movieScale : 256, h = film ? 544 / movieScale : 384;
  int index = filmFrame * (film ? 10 : 15) / filmRate;
  if (index >= films[film].count)
    index = films[film].count - 1;
  Clip f = filmFrames[films[film].start + index];
  if (!decoder)
    decoder = tjInitDecompress();
  // Film frames share one texture, so the second buffer can hold linear RGB.
  u8 *rgb = backgrounds[1].data;
  textureId[1] = -1;
  if (!rgb || !decoder) {
    svcOutputDebugString("movie-error memory", 18);
    return;
  }
  // The output texture is unused until the RGB decode completes.
  u8 *jpeg = backgrounds[0].data;
  if (f.n > 1024 * 1024 * 2 || !readArt(jpeg, f.pos, f.n) ||
      tjDecompress2(decoder, jpeg, f.n, rgb, w, 0, h, 0, 256 | 2048) <
      0) {
    svcOutputDebugString("movie-error", 11);
    return;
  }
  u16 *dst = backgrounds[0].data;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      u8 *p = rgb + (y * w + x) * 3;
      dst[morton(x, y, 1024)] = RGB8_to_565(p[0], p[1], p[2]);
    }
  textureId[0] = -1;
  C3D_TexFlush(backgrounds);
}
#include "actors.h"
static void present(int t, int b) {
  if (film >= 0 || panStart >= 0) {
    drawFilm(panStart >= 0);
    t = b = 0;
  } else {
    // Preserve the outgoing picture without a CPU copy during a scripted
    // dissolve.
    if (previous.data && stage != 1 && fade[0] && fromPicture >= 0 &&
        textureId[0] == fromPicture && t != fromPicture) {
      C3D_Tex tmp = previous;
      previous = backgrounds[0];
      backgrounds[0] = tmp;
      previousId = fromPicture;
      textureId[0] = -1;
    }
    loadScene(0, t);
  }
  int separate = t != b || (stage == WORLD && film < 0 &&
                            direction.mono[0] != direction.mono[1]);
  if (toolPage) {
    if (textureId[1] != toolPage) {
      int lcd = toolPage == LCD_PAGE;
      int width = lcd ? 768 : 1024, height = lcd ? 672 : 992;
      const u16 *src = toolPixels + (lcd ? 0 : 768 * 672);
      u16 *dst = backgrounds[1].data;
      for (int y = 0; y < height; y += 8)
        memcpy(dst + y * 1024, src + y * width, width * 8 * sizeof(u16));
      GSPGPU_FlushDataCache(dst, 1024 * height * sizeof(u16));
      textureId[1] = toolPage;
    }
  } else if (separate)
    loadScene(1, b);
  for (int i = 0; i < 2; i++) {
    int w = i ? 320 : 400;
    if (film < 0 && panStart < 0)
      C3D_TexFlush(uiTex + i);
    C2D_TargetClear(screens[i], C2D_Color32(0, 0, 0, 255));
    C2D_Flush();
    C3D_FrameDrawOn(screens[i]);
    C2D_SceneSize(240, w, true);
    if (mode == TITLE && !chartOpen()) {
      if (textureId[i] != -20 - i) {
        loadPage(i, titleHD[i], titlePixels + i * 256 * 192, 1);
        textureId[i] = -20 - i;
      }
      int scale = dsScale[i];
      if (i)
        draw(dsPage + i, 0, 0, 256 * scale, 192 * scale, 0, 0, 320, 240);
      else {
        // Only the outer door jambs extend onto the wider 3DS display.
        draw(dsPage, 0, 0, 8 * scale, 192 * scale, 0, 0, 50, 240);
        draw(dsPage, 8 * scale, 0, 240 * scale, 192 * scale, 50, 0, 300, 240);
        draw(dsPage, 248 * scale, 0, 8 * scale, 192 * scale, 350, 0, 50, 240);
        u32 dark = C2D_Color32(0, 4, 11, 248), clear = C2D_Color32(0, 4, 11, 0);
        C2D_DrawRectangle(0, 0, 0, 65, 240, dark, clear, dark, clear);
        C2D_DrawRectangle(335, 0, 0, 65, 240, clear, dark, clear, dark);
      }
      draw(uiTex + i, 0, 0, w, 240, 0, 0, w, 240);
      continue;
    }
    if (i && toolPage) {
      C3D_Tex *tex = backgrounds + 1;
      draw(tex, 0, 0, 768, 576, 0, 0, 320, 240);
      for (int j = 0; j < toolRows; j++) {
        int tab = toolTabs[j];
        draw(tex, tab % 3 * 342, 580 + tab / 3 * 46, 340, 40,
             54, 42 + 27 * j, 212, 25);
      }
      if (toolPage == LCD_PAGE)
        for (int row = 0; row < 2; row++) {
          int col = 0;
          for (int j = strlen(lcdText[row]); j-- > 0;) {
            int d = lcdText[row][j] - '0';
            if (d == '.' - '0')
              box(bot, 302 - (95 * col) / 4, 44 + 52 * row, 3, 4, 0x07e0);
            else {
              if (d < 0)
                box(bot, 284 - (95 * col) / 4, 33 + 52 * row, 12, 3, 0x07e0);
              else
                draw(tex, d * 66, 582, 57, 78, 278.75f - 23.75f * col,
                     17.5f + 52.5f * row, 23.75f, 32.5f);
              col++;
            }
          }
        }
      draw(uiTex + i, 0, 0, w, 240, 0, 0, w, 240);
      continue;
    }
    if ((i ? b : t) >= 0) {
      C3D_Tex *tex = backgrounds + (i && separate);
      if (panStart >= 0 || (film >= 0 && streaming))
        tex = &video;
      if (panStart >= 0)
        draw(tex, i ? 118 : 27, 0, i ? 724 : 906, 544, 0, 0, w, 240);
      else if (film >= 0) {
        if (!film && hdShip && streaming) {
          if (i) {
            // Center crop in the GPU. Retain the 960x544 source in the SD
            // cache.
            draw(tex, 118, 0, 724, 544, 0, 0, 320, 240);
          } else if (filmFrame >= 427) {
            int digit = (clockFrame() - CLOCK_START) / CLOCK_STEP;
            if (digit < 0)
              digit = 0;
            if (digit >= LEN(clockDigits))
              digit = LEN(clockDigits) - 1;
            icon(CLOCK_FIRST + digit, 160, 80, 80, 80);
            if (filmFrame < 456)
              C2D_DrawRectSolid(
                  0, 0, 0, 400, 240,
                  C2D_Color32(0, 0, 0, (456 - filmFrame) * 255 / 29));
            if (filmFrame >= 821) {
              int a = filmFrame >= 843 ? 255 : (filmFrame - 821) * 255 / 22;
              C2D_DrawRectSolid(40, 0, 0, 320, 240,
                                C2D_Color32(255, 255, 255, a));
            }
          }
        } else if (!film) {
          draw(tex, 0, 192 * i, 256, 192, (w - 320) / 2, 0, 320, 240);
          int clockIndex = clockFrame();
          if (!i && clockIndex >= CLOCK_START &&
              clockIndex < CLOCK_START + (LEN(clockDigits) - 1) * CLOCK_STEP)
            icon(CLOCK_FIRST + (clockIndex - CLOCK_START) / CLOCK_STEP, 160, 80,
                 80, 80);
        } else if (i == lowerMovie)
          draw(tex, 0, 0, 960 / movieScale, 544 / movieScale, 0, i ? 29 : 6, w,
               i ? 181 : 227);
      } else if ((i ? b : t) >= SCENE_BANK)
        drawStoryScene(tex, i, i ? b : t, i, NULL);
      else if (!i && mapIndex(t) >= 0)
        draw(dsPage, 0, 0, 256 * dsScale[0], 192 * dsScale[0], 40, 0, 320, 240);
      else if (i && (mode == DIAL || mode == CARD))
        draw(tex, 0, 0, 960, 544, 0, 29, 320, 181);
      else {
        int s = shake[i], x = s * ((frameNo * 7 % 5) - 2),
            y = s * ((frameNo * 3 % 5) - 2);
        draw(tex, i ? 118 : 27, 0, i ? 724 : 906, 544, x - 2 * s, y - 2 * s,
             w + 4 * s, 240 + 4 * s);
      }
    }
    if (film >= 0 || panStart >= 0)
      continue;
    if (chartOpen()) {
      draw(uiTex + i, 0, 0, w, 240, 0, 0, w, 240);
      continue;
    }
    if (!i && stage != 1 && fade[0] && fromPicture >= 0 &&
        previousId == fromPicture && dissolve > 0) {
      C2D_ImageTint tint;
      C2D_AlphaImageTint(&tint, (float)fade[0] / dissolve);
      if (previousId >= SCENE_BANK)
        drawStoryScene(&previous, 0, previousId, 2, &tint);
      else
        drawTint(&previous, 27, 0, 906, 544, 0, 0, 400, 240, &tint);
    }
    if (!i && stage >= STAIRS &&
        (mode == PLAY || mode == TALK || mode == CHOOSE))
      for (int j = 0; j < LEN(cast); j++)
        drawActor(j);
    if (stage == WORLD && direction.red[i].value &&
        (mode == PLAY || mode == TALK || mode == CHOOSE || mode == INTERLUDE))
      C2D_DrawRectSolid(0, 0, 0, w, 240,
                        C2D_Color32(255, 0, 0, direction.red[i].value));
    if (shade[i] && mode != CREDITS && mode != ENDING && mode != MACHINE &&
        mode != RECORDS && mode != INVENTORY) {
      int c = shade[i] > 0 ? 255 : 0;
      C2D_DrawRectSolid(0, 0, 0, w, 240, C2D_Color32(c, c, c, abs(shade[i])));
    }
    if (i && mode == TALK && stage != 1)
      C2D_DrawRectSolid(0, 0, 0, w, 240, C2D_Color32(0, 0, 0, 65));
    if (!i && mode == CARD) {
      for (int j = 0; j < numInserted; j++)
        icon(20 + inserted[j], 112 + j * 62, 82, 52, 67);
    }
    if (i && mode == DIAL) {
      for (int j = 0; j < 4; j++)
        icon(10 + code[j], 59 + 37 * j, 112, 32, 32);
      icon((turn ? 35 : 6) + blue, 204, 93, 70, 59);
    }
    if (i && mode == CARD) {
      for (int j = 0; j < 6; j++)
        icon(((mask >> j & 1) ? 28 : 20) + j, 8 + 46 * (j % 3),
             49 + 66 * (j / 3), 42, 54);
      if (turn)
        icon(34, 272, 115, 48, 53);
      else
        icon(26, 272, 69, 48, 91);
      int n = 0;
      for (int j = 0; j < 6; j++)
        if (mask >> j & 1)
          icon(27, 199 + 12 * n++, 66, 10, 10);
    }
    if (i && hudVisible)
      drawHudSprites();
    draw(uiTex + i, 0, 0, w, 240, 0, 0, w, 240);
    if (i && mode == BAG && combining >= 0) {
      icon(37 + combining, 84, 84, 52, 52);
      if (pairReady)
        icon(37 + inventory[cur], 184, 84, 52, 52);
    }
    if (i && bagOpen) {
      for (int j = 0; j < nin; j++)
        icon(37 + inventory[j], j >= 5 ? 277 : 7, 41 + 39 * (j % 5), 34, 34);
    }
  }
  C3D_FrameEnd(0);
}
