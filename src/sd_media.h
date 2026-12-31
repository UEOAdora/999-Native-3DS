// Read-only virtual volume. No SD-provided offsets or filenames are trusted.
#include <string.h>
typedef struct {
  u32 at, size;
  const char *path;
  u8 header[40];
} SdPart;
#include "sd_volume.h"
enum { SD_PARTS = sizeof sdParts / sizeof sdParts[0] };
static struct {
  const SdPart *part;
  Handle file;
} sdCache[4];
static unsigned sdNext;

static Handle sdOpen(const SdPart *p) {
  Handle f;
  if (R_FAILED(FSUSER_OpenFileDirectly(&f, ARCHIVE_SDMC,
                                       fsMakePath(PATH_EMPTY, ""),
                                       fsMakePath(PATH_ASCII, p->path),
                                       FS_OPEN_READ, 0)))
    return 0;
  u64 length;
  u8 header[sizeof p->header];
  u32 got;
  if (R_FAILED(FSFILE_GetSize(f, &length)) || length != sizeof header + p->size ||
      R_FAILED(FSFILE_Read(f, &got, 0, header, sizeof header)) ||
      got != sizeof header || memcmp(header, p->header, sizeof header)) {
    FSFILE_Close(f);
    return 0;
  }
  return f;
}
static LightLock sdLock;
static int sdCheck(void) {
  LightLock_Init(&sdLock);
  // Check identifiers and lengths at boot. Full hashes are verified off-device.
  for (unsigned i = 0; i < SD_PARTS; i++) {
    Handle f = sdOpen(sdParts + i);
    if (!f) {
      svcOutputDebugString(sdParts[i].path, strlen(sdParts[i].path));
      return 0;
    }
    FSFILE_Close(f);
  }
  return 1;
}
static void sdClose(void) {
  for (unsigned i = 0; i < 4; i++)
    if (sdCache[i].file) {
      FSFILE_Close(sdCache[i].file);
      sdCache[i].file = 0;
      sdCache[i].part = NULL;
    }
}
static Handle sdGet(const SdPart *p) {
  for (unsigned i = 0; i < 4; i++)
    if (sdCache[i].part == p)
      return sdCache[i].file;
  unsigned i = sdNext++ % 4;
  if (sdCache[i].file)
    FSFILE_Close(sdCache[i].file);
  sdCache[i].file = sdOpen(p);
  sdCache[i].part = sdCache[i].file ? p : NULL;
  return sdCache[i].file;
}
static int sdReadLocked(u32 at, void *data, u32 size) {
  if (at > SD_TOTAL || size > SD_TOTAL - at)
    return 0;
  unsigned lo = 0, hi = SD_PARTS;
  while (lo + 1 < hi) {
    unsigned mid = (lo + hi) / 2;
    if (sdParts[mid].at <= at)
      lo = mid;
    else
      hi = mid;
  }
  while (size) {
    if (lo >= SD_PARTS)
      return 0;
    const SdPart *p = sdParts + lo++;
    u32 pos = at - p->at;
    if (pos >= p->size)
      return 0;
    u32 n = p->size - pos, got;
    if (n > size)
      n = size;
    Handle f = sdGet(p);
    if (!f || R_FAILED(FSFILE_Read(f, &got, sizeof p->header + pos, data, n)) ||
        got != n)
      return 0;
    size -= n;
    at += n;
    data = (u8 *)data + n;
  }
  return 1;
}
// The cinema worker and foreground voice/art reads share these handles.
static int imageRead(u32 at, void *data, u32 size) {
  LightLock_Lock(&sdLock);
  int ok = sdReadLocked(at, data, size);
  LightLock_Unlock(&sdLock);
  return ok;
}
