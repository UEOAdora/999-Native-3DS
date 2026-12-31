// Cache the PC atlas and composite expressions before scaling. Filtering
// three independent rectangles samples neighbouring cells along their edges.
#include "face_parts.h"
static FaceState faceState[2];
static C3D_Tex actorTexture[2];
static int resident[2], mouths[2], eyes[2];
static void animateFaces(void) {
  if (stage < STAIRS)
    return;
  int actor = mode == TALK && spoken == line && line >= STAIRS_LINE
                  ? speakers[line - STAIRS_LINE].actor
                  : 0;
  int mouth = 0;
  if (!reviewAudio && actor && audio && voice &&
      wave.status == NDSP_WBUF_PLAYING) {
    unsigned pos = ndspChnGetSamplePos(0);
    int level = 0;
    for (int i = 0; i < 128 && pos + i < wave.nsamples; i += 4)
      level += abs(buffer[pos + i]);
    mouth = level > 92000 ? 2 : level > 16000;
  }
  for (int j = 0; j < LEN(cast); j++) {
    if (!cast[j].pose)
      continue;
    Pose p = poses[cast[j].pose - 1];
    int m = p.who == actor ? mouth : 0;
    int blink = (frameNo + p.who * 29) % 203;
    int e = !fixedEyes[j] && parts[p.first + 4].w && blink < 8
                ? (blink >= 2 && blink <= 5 ? 2 : 1)
                : 0;
    if (mouths[j] != m || eyes[j] != e)
      dirty = 1;
    mouths[j] = m;
    eyes[j] = e;
  }
}
static void drawActor(int j) {
  Actor a = cast[j];
  if (!a.pose)
    return;
  Pose p = poses[a.pose - 1];
  C3D_Tex *tex = actorTexture + j;
  int gray = stage == WORLD && direction.mono[0];
  int cacheId = gray ? -a.pose : a.pose;
  int fresh = resident[j] != cacheId;
  if (fresh) {
    if (!tex->data) {
      if (!C3D_TexInit(tex, 1024, 1024, GPU_RGBA5551)) {
        svcOutputDebugString("actor-alloc-fail", 16);
        mode = ERROR;
        return;
      }
      C3D_TexSetFilter(tex, GPU_LINEAR, GPU_LINEAR);
    }
    if (!readStory(tex->data, p.pos, p.bytes))
      return;
    if (gray) {
      // PICA RGBA5551: keep the alpha bit of cutout parts intact.
      u16 *pixels = tex->data;
      for (int i = 0; i < p.bytes / 2; i++) {
        unsigned v = pixels[i];
        unsigned y = ((v >> 11) * 77 + ((v >> 6) & 31) * 150 +
                      ((v >> 1) & 31) * 29 + 128) >>
                     8;
        pixels[i] = (y * 0x842) | (v & 1);
      }
    }
    tex->width = p.width;
    tex->size = p.width * 1024 * 2;
    faceState[j] = (FaceState){0};
    resident[j] = cacheId;
  }
  const Part *base = parts + p.first;
  FaceRange range = composeFace(tex->data, p.width, base, faceState + j,
                                1 + mouths[j], 4 + eyes[j]);
  if (fresh)
    GSPGPU_FlushDataCache(tex->data, p.bytes);
  else if (range.end > range.start) {
    // Morton order is contiguous across a band of complete 8-pixel tiles.
    int first = (range.start & ~7) * p.width;
    int end = ((range.end + 7) & ~7) * p.width;
    GSPGPU_FlushDataCache((u16 *)tex->data + first, (end - first) * sizeof(u16));
  }
  // Claim the cache on the same tick as Chara.In, even at zero alpha.
  // A paired entrance can span more than a dozen VM operations.
  if (!a.opacity)
    return;
  C2D_ImageTint opacity;
  C2D_AlphaImageTint(&opacity, a.opacity / 255.f);
  int clipX = 0, clipY = 0, clipR = 400, clipB = 240;
  float scale = 240.f / 544;
  float x = 200 +
            (a.x + (stage == WORLD ? direction.actors.value : 0)) * 1.25f -
            427 * scale,
        y = 0;
  if (a.corner) {
    Part anchor = parts[p.first + 1];
    int side = a.corner < 0 ? -1 : 1;
    int dx = side * (255 - a.opacity) / 6;
    clipX = (side < 0 ? 32 : 240) + dx;
    clipY = (a.corner == -1 || a.corner == 2) ? 34 : 78;
    // M10a's SlideXY portraits enter from x = +/-150. The VM
    // preserves the destination x (including any script subtraction).
    // CutIn_SOLO in A11b keeps the previous upper-left face visible.
    if (a.corner == 3)
      clipY = 65;
    if (stage >= HALL && a.x) {
      int center = a.x + (side * 150 - a.x) * (255 - a.opacity) / 255;
      clipX = 136 + center * 3 / 2;
    }
    clipR = clipX + 128;
    clipB = clipY + 57;
    C2D_DrawRectSolid(clipX - 2, clipY - 2, 0, 132, 61,
                      C2D_Color32(255, 255, 255, a.opacity));
    C2D_DrawRectSolid(clipX, clipY, 0, 128, 57,
                      C2D_Color32(0, 0, 0, a.opacity));
    scale = stage >= A11B ? 0.435f : 0.49f;
    x = clipX + 64 - (anchor.x + anchor.w * .5f) * scale;
    y = clipY + (stage >= A11B ? 42 : 45) - (anchor.y + anchor.h * .5f) * scale;
  }
  Part b = *base;
  int sx = 0, sy = 0, w = b.w, h = b.h;
  float left = x + b.x * scale, topY = y + b.y * scale;
  if (left < clipX)
    sx = (clipX - left) / scale;
  if (topY < clipY)
    sy = (clipY - topY) / scale;
  if (left + w * scale > clipR)
    w = (clipR - left) / scale;
  if (topY + h * scale > clipB)
    h = (clipB - topY) / scale;
  if (w <= sx || h <= sy)
    return;
  drawTint(tex, b.u + sx, b.v + sy, w - sx, h - sy, left + sx * scale,
           topY + sy * scale, (w - sx) * scale, (h - sy) * scale, &opacity);
}
enum { SCENE_BYTES = 1024 * 544 / 2 };
// Split the current native-size viewport at tile seams. All tiles for a
// panorama live in one existing background allocation, including during fades.
static void drawStoryScene(C3D_Tex *tex, int lower, int id, int slot,
                           C2D_ImageTint *opacity) {
  static C3D_Tex surface[3][4];
  if ((gearHold || (mode == MACHINE && device == MINI_B31_GEAR)) &&
      slot < 2 && !opacity && id >= 0x74000000) {
    C3D_Tex *view = &surface[slot][0];
    *view = sceneTexture(tex, tex->data);
    int size = lower ? GEAR_SMALL : GEAR_LARGE;
    draw(view, 0, 0, 960, 544, gearScreenX(0,size), gearScreenY(0,size),
         4*size, 544.f*size/240);
    return;
  }
  const CameraImage *cam = cameraImage(id);
  int nx = 1, ny = 1, width = 960, height = 544;
  int srcW = lower ? 724 : 906, baseX = (960 - srcW) / 2, baseY = 0;
  if (id == TALL_BG) {
    ny = 2;
    height = 1088;
    if (slideFrames)
      baseY = 544 - 544 * slideLeft / slideFrames;
  } else if (cam && cam->color) {
    nx = cam->nx;
    ny = cam->ny;
    width = cam->width;
    height = cam->height;
    int position =
        slot == 2 ? direction.outgoing : direction.camera[lower].value;
    baseX += cameraOffset(position, width - 960, 1);
    baseY = cameraOffset(position, height - 544, 0);
  }
  int w = lower ? 320 : 400, s = shake[lower] * 2;
  int shakeX = shake[lower] * ((frameNo * 7 % 5) - 2);
  int shakeY = shake[lower] * ((frameNo * 3 % 5) - 2);
  float sx = (w + 2 * s) / (float)srcW, sy = (240 + 2 * s) / 544.f;
  for (int j = 0; j < ny; j++)
    for (int i = 0; i < nx; i++) {
      int tileX = low(i * 958, width - 960),
          tileY = id == TALL_BG ? 544 * j : low(j * 542, height - 544);
      int x0 = i ? i * 958 + 1 : 0,
          y0 = j ? (id == TALL_BG ? 544 : j * 542 + 1) : 0;
      int x1 = low(baseX + srcW, i + 1 < nx ? 958 * (i + 1) + 1 : width);
      int y1 =
          low(baseY + 544,
              j + 1 < ny ? (id == TALL_BG ? 544 : 542 * (j + 1) + 1) : height);
      if (x0 < baseX)
        x0 = baseX;
      if (y0 < baseY)
        y0 = baseY;
      if (x1 <= x0 || y1 <= y0)
        continue;
      int index = j * nx + i;
      C3D_Tex *view = &surface[slot][index];
      *view = sceneTexture(tex, (u8 *)tex->data + index * SCENE_BYTES);
      drawTint(view, x0 - tileX, y0 - tileY, x1 - x0, y1 - y0,
               shakeX - s + (x0 - baseX) * sx, shakeY - s + (y0 - baseY) * sy,
               (x1 - x0) * sx, (y1 - y0) * sy, opacity);
    }
}
