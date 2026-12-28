// PICA200 8x8 Morton-order tiles, top row first in texture storage.
static inline unsigned morton(unsigned x, unsigned y, unsigned w) {
  return (y & ~7u) * w + (x & ~7u) * 8 + (x & 1) + 2 * (y & 1) + 2 * (x & 2) +
         4 * (y & 2) + 4 * (x & 4) + 8 * (y & 4);
}
