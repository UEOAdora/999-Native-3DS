// Orthographic, z-buffered rendering of the local PC B3D meshes.
// The small interactive viewport fits in the software UI layer.
#include <math.h>
typedef struct {
  int x, y, z, u, v;
} Vertex;

enum { ITEM_W = 168, ITEM_H = 168, ZOOM_W = 272 };
static short depth[ZOOM_W * ITEM_H];
static inline int high(int a, int b) { return a > b ? a : b; }
// Keep only the selected item's 2x sheet resident. Meshes and interaction
// coordinates stay in their original 128-unit space, including rotated UVs.
_Static_assert(LEN(modelsHD) == LEN(models) + LEN(roomModels), "Item sheet order");
_Static_assert(INSPECTION_POSE_COUNT == LEN(roomModels), "Reimport inspection poses");
static u16 itemSheet[256 * 256];
static const u16 *itemTexture(int slot, const u16 *fallback) {
  static u32 active;
  if (active != modelsHD[slot]) {
    active = 0;
    if (!bankRead(7, modelsHD[slot], itemSheet, sizeof itemSheet))
      return fallback;
    active = modelsHD[slot];
  }
  return itemSheet;
}
static inline unsigned blend565(unsigned a, unsigned b, unsigned w) {
  const unsigned mask = 0x07e0f81f;
  unsigned x = (a | (a << 16)) & mask, y = (b | (b << 16)) & mask;
  unsigned z = ((x * (32 - w) + y * w) >> 5) & mask;
  return (z | (z >> 16)) & 65535;
}
static void triangle(Vertex a, Vertex b, Vertex c, const u16 *tex, int light,
                     int width) {
  int bx = b.x - a.x, by = b.y - a.y, cx = c.x - a.x, cy = c.y - a.y;
  int det = bx * cy - by * cx;
  if (!det)
    return;
  int sign = det > 0 ? 1 : -1;
  det *= sign;
  float inv = 1.f / det;
  int x0 = low(a.x, low(b.x, c.x)), x1 = high(a.x, high(b.x, c.x));
  int y0 = low(a.y, low(b.y, c.y)), y1 = high(a.y, high(b.y, c.y));
  // A magnified model can extend beyond the inspection viewport.
  x0 = high(0, x0);
  x1 = low(width - 1, x1);
  y0 = high(0, y0);
  y1 = low(ITEM_H - 1, y1);
  for (int y = y0; y <= y1; y++) {
    int s = sign * ((x0 - a.x) * cy - (y - a.y) * cx),
        t = sign * ((y - a.y) * bx - (x0 - a.x) * by);
    for (int x = x0; x <= x1; x++, s += sign * cy, t -= sign * by) {
      if (s < 0 || t < 0 || s + t > det)
        continue;
      int z = a.z + (int)(((b.z - a.z) * s + (c.z - a.z) * t) * inv);
      int p = y * width + x;
      if (depth[p] > z)
        continue;
      depth[p] = z;
      float u = a.u + ((b.u - a.u) * s + (c.u - a.u) * t) * inv;
      float v = a.v + ((b.v - a.v) * s + (c.v - a.v) * t) * inv;
      unsigned col;
      if (tex == itemSheet) {
        // 0..127 maps to 0.5..254.5. Both filter taps stay in the sheet.
        int tx = (int)(u * 64 + 16), ty = (int)(v * 64 + 16);
        const u16 *q = tex + (ty >> 5) * 256 + (tx >> 5);
        col = blend565(blend565(q[0], q[1], tx & 31),
                       blend565(q[256], q[257], tx & 31), ty & 31);
      } else {
        col = tex[(int)(v + .5f) * 128 + (int)(u + .5f)];
      }
      int r = ((col >> 11) * light) >> 5, g = (((col >> 5) & 63) * light) >> 5,
          bl = ((col & 31) * light) >> 5;
      pixel(bot, 160 - width / 2 + x, 32 + y, (r << 11) | (g << 5) | bl | 4);
    }
  }
}
// Screen Y increases downwards, and the depth buffer keeps the nearest
// (largest) value. Convert the DS object's initial rotation before applying
// the player's horizontal and vertical drags in view space.
typedef struct { float x, y, z; } ItemAxis;
static inline float itemDot(ItemAxis a, const short *v) {
  return a.x * v[0] + a.y * v[1] + a.z * v[2];
}
static void itemBasis(const RoomModel *m, ItemAxis out[3]) {
  float x = m->qx, y = m->qy, z = m->qz, w = m->qw;
  float k = 2.f / (x*x + y*y + z*z + w*w);
  out[0] = (ItemAxis){1 - k*(y*y + z*z), k*(x*y - z*w), k*(x*z + y*w)};
  out[1] = (ItemAxis){-k*(x*y + z*w), k*(x*x + z*z) - 1, -k*(y*z - x*w)};
  out[2] = (ItemAxis){-k*(x*z - y*w), -k*(y*z + x*w), k*(x*x + y*y) - 1};
}
static int previewZoom;
static int inspectionWidth(void) { return previewZoom ? ZOOM_W : ITEM_W; }
static void drawMesh(int index, const u16 *tex, const short *p, int faces,
                     float scale, const RoomModel *room) {
  int width = room ? inspectionWidth() : ITEM_W;
  memset(depth, 0x80, width * ITEM_H * sizeof *depth);
  ItemAxis basis[3];
  if (room)
    itemBasis(room, basis);
  float a = yaw * 0.017453293f, b = pitch * 0.017453293f;
  float ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b);
  int cy = ITEM_H / 2;
  if (room && previewZoom) {
    // Rotated pop-up pages are asymmetric around the original model pivot.
    // Center the projected height, leaving the title and controls clear.
    int ymin = 1000, ymax = -1000;
    const short *v = p;
    for (int i = 0; i < faces; i++) {
      int n = *v++;
      for (int j = 0; j < n; j++, v += 8) {
        float d = itemDot(basis[2], v) * ca - itemDot(basis[0], v) * sa;
        int y = (int)((itemDot(basis[1], v) * cb - d * sb) * scale);
        ymin = low(ymin, y);
        ymax = high(ymax, y);
      }
    }
    cy -= (ymin + ymax) / 2;
  }
  for (int i = 0; i < faces; i++) {
    int count = *p++;
    Vertex q[4];
    float light = 0;
    for (int j = 0; j < count; j++, p += 8) {
      float x, y, z, nx, ny, nz;
      // The photo UVs run along Y then Z. Give the print a level horizon on
      // both faces, so a horizontal drag reveals the back right-side up.
      if (room) {
        x = itemDot(basis[0], p);
        y = itemDot(basis[1], p);
        z = itemDot(basis[2], p);
        nx = itemDot(basis[0], p+3);
        ny = itemDot(basis[1], p+3);
        nz = itemDot(basis[2], p+3);
      } else if (index == 0) {
        x = p[1];
        y = p[2];
        z = p[0];
        nx = p[4];
        ny = p[5];
        nz = p[3];
      } else if (index == 2) {
        x = p[2];
        y = -p[1];
        z = p[0];
        nx = p[5];
        ny = -p[4];
        nz = p[3];
      } else {
        if (index == 5 || index == 7) {
          x = p[2];
          y = p[0];
          z = p[1];
          nx = p[5];
          ny = p[3];
          nz = p[4];
        } else {
          x = p[0];
          y = -p[2];
          z = p[1];
          nx = p[3];
          ny = -p[5];
          nz = p[4];
        }
      }
      float d = z * ca - x * sa, nd = nz * ca - nx * sa;
      light += (nd * cb + ny * sb) * .85f - (ny * cb - nd * sb) * .35f -
               (nx * ca + nz * sa) * .25f;
      q[j] = (Vertex){width / 2 + (int)((x * ca + z * sa) * scale),
                      cy + (int)((y * cb - d * sb) * scale),
                      (int)(d * cb + y * sb), p[6], p[7]};
    }
    int intensity = high(18, low(32, 23 + (int)(10 * light / (count * 4096))));
    triangle(q[0], q[1], q[2], tex, intensity, width);
    if (count == 4)
      triangle(q[0], q[2], q[3], tex, intensity, width);
  }
}

static void modelDraw(int index) {
  if ((unsigned)index >= LEN(models))
    return;
  Model m = models[index];
  const u16 *texture = (const u16 *)(artAt(m.tex));
  for (int j = 0; j < LEN(clueModels); j++)
    if (clueModels[j].scene == index)
      texture = cluePixels + clueModels[j].fn;
  drawMesh(index, itemTexture(index, texture), (const short *)(artAt(m.mesh)), m.faces,
           index == 0 ? .024f : .020f, NULL);
}
static void campaignModel(int index) {
  static u16 data[(MODEL_BYTES + 1) / 2];
  static int current = -1;
  if ((unsigned)index >= LEN(roomModels))
    return;
  RoomModel m = roomModels[index];
  if (current != index) {
    current = -1;
    if (!bankRead(7, m.pos, data, m.size))
      return;
    current = index;
  }
  drawMesh(-1, itemTexture(LEN(models) + index, data),
           (const short *)(data + 128 * 128), m.faces,
           previewZoom ? .032f : .020f, &m);
}
