// Cells live outside the body in the same Morton-order texture. Swapping
// keeps the original pixels in the selected cell, even for missing variants.
typedef struct { int mouth, eye; } FaceState;
typedef struct { int start, end; } FaceRange;

static void swapFacePart(u16 *pixels, int width, const Part *base, int index,
                         FaceRange *range) {
  if (!index)
    return;
  Part cell = base[index];
  int x = base->u + cell.x - base->x, y = base->v + cell.y - base->y;
  if (y < range->start)
    range->start = y;
  if (y + cell.h > range->end)
    range->end = y + cell.h;
  for (int j = 0; j < cell.h; j++) {
    unsigned src = morton(0, cell.v + j, width);
    unsigned dst = morton(0, y + j, width);
    for (int i = 0; i < cell.w; i++) {
      unsigned a = src + morton(cell.u + i, 0, width);
      unsigned b = dst + morton(x + i, 0, width);
      u16 original = pixels[b];
      // Keep the base RGB under transparent edges. Filtering still uses it.
      // The condition must be symmetric so undo swaps the same texels.
      if (!((original | pixels[a]) & 1))
        continue;
      pixels[b] = pixels[a];
      pixels[a] = original;
    }
  }
}

static FaceRange composeFace(u16 *pixels, int width, const Part *base,
                             FaceState *state, int mouth, int eye) {
  FaceRange range = {1024, 0};
  if (!base[mouth].w)
    mouth = 0;
  if (!base[eye].w)
    eye = 0;
  if (mouth == state->mouth && eye == state->eye)
    return range;
  // Some expressions overlap. Undo in reverse draw order before repainting.
  swapFacePart(pixels, width, base, state->eye, &range);
  if (mouth != state->mouth) {
    swapFacePart(pixels, width, base, state->mouth, &range);
    swapFacePart(pixels, width, base, mouth, &range);
  }
  swapFacePart(pixels, width, base, eye, &range);
  *state = (FaceState){mouth, eye};
  return range;
}
