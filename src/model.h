// Orthographic, z-buffered rendering of the local PC B3D meshes.
// The small interactive viewport fits in the software UI layer.
#include <math.h>
typedef struct {
  int x, y, z, u, v;
} Vertex;

static short depth[168 * 168];
static inline int high(int a, int b) { return a > b ? a : b; }
static void triangle(Vertex a, Vertex b, Vertex c, const u16 *tex, int light) {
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
  x1 = low(167, x1);
  y0 = high(0, y0);
  y1 = low(167, y1);
  for (int y = y0; y <= y1; y++) {
    int s = sign * ((x0 - a.x) * cy - (y - a.y) * cx),
        t = sign * ((y - a.y) * bx - (x0 - a.x) * by);
    for (int x = x0; x <= x1; x++, s += sign * cy, t -= sign * by) {
      if (s < 0 || t < 0 || s + t > det)
        continue;
      int z = a.z + (int)(((b.z - a.z) * s + (c.z - a.z) * t) * inv);
      int p = y * 168 + x;
      if (depth[p] > z)
        continue;
      depth[p] = z;
      int u = (int)(a.u + 0.5f + ((b.u - a.u) * s + (c.u - a.u) * t) * inv);
      int v = (int)(a.v + 0.5f + ((b.v - a.v) * s + (c.v - a.v) * t) * inv);
      unsigned col = tex[v * 128 + u];
      int r = ((col >> 11) * light) >> 5, g = (((col >> 5) & 63) * light) >> 5,
          bl = ((col & 31) * light) >> 5;
      pixel(bot, 76 + x, 32 + y, (r << 11) | (g << 5) | bl | 4);
    }
  }
}
static void drawMesh(int index, const u16 *tex, const short *p, int faces,
                     float scale) {
  memset(depth, 0x80, sizeof depth);
  float a = yaw * 0.017453293f, b = pitch * 0.017453293f;
  float ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b);
  for (int i = 0; i < faces; i++) {
    int count = *p++;
    Vertex q[4];
    float light = 0;
    for (int j = 0; j < count; j++, p += 8) {
      float x, y, z, nx, ny, nz;
      // The photo UVs run along Y then Z. Give the print a level horizon on
      // both faces, so a horizontal drag reveals the back right-side up.
      if (index == 0) {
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
      q[j] = (Vertex){84 + (int)((x * ca + z * sa) * scale),
                      84 + (int)((y * cb - d * sb) * scale),
                      (int)(d * cb + y * sb), p[6], p[7]};
    }
    int intensity = high(18, low(32, 23 + (int)(10 * light / (count * 4096))));
    triangle(q[0], q[1], q[2], tex, intensity);
    if (count == 4)
      triangle(q[0], q[2], q[3], tex, intensity);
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
  drawMesh(index, texture, (const short *)(artAt(m.mesh)), m.faces,
           index == 0 ? .024f : .020f);
}
static int previewZoom;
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
  drawMesh(-1, data, (const short *)(data + 128 * 128), m.faces,
           previewZoom ? .033f : .020f);
}
