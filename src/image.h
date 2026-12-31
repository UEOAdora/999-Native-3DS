// Read-only media from a standalone homebrew image. SD saves stay separate.
#ifdef IMAGE_BUILD
#include "title_demo.h"
extern int LZ4_decompress_safe(const char *, char *, int, int);
enum { IMAGE_BANKS = 10, IMAGE_FRAME = 1024 * 544 / 2 };
typedef struct {
  u32 base, size, raw, table, count;
} ImageEntry;
static struct {
  u32 magic, version, size, count;
  ImageEntry entries[IMAGE_BANKS];
} volume;
static u32 *positions[IMAGE_BANKS];
#ifdef SPLIT_CIA
#include "sd_media.h"
#else
static Handle imageFile;
#ifdef CIA_BUILD
// makerom places the standalone volume inside the installed title's RomFS.
static u64 imageBase;
#endif
static int imageRead(u32 at, void *data, u32 size) {
  u32 got = 0;
  u64 offset = at;
#ifdef CIA_BUILD
  offset += imageBase;
#endif
  return R_SUCCEEDED(FSFILE_Read(imageFile, &got, offset, data, size)) &&
         got == size;
}
#endif
static int openVolume(void) {
#ifdef SPLIT_CIA
  if (!sdCheck())
    return 0;
  u64 size = SD_TOTAL;
  Result r = 0;
#else
  const u32 empty[3] = {0};
  FS_Path path = {PATH_BINARY, sizeof empty, empty};
  Result r = FSUSER_OpenFileDirectly(&imageFile, ARCHIVE_ROMFS,
                                     fsMakePath(PATH_EMPTY, ""), path,
                                     FS_OPEN_READ, 0);
  u64 size = 0;
  if (R_SUCCEEDED(r))
    r = FSFILE_GetSize(imageFile, &size);
#ifdef CIA_BUILD
  romfs_header hdr;
  romfs_file file;
  imageBase = 0;
  if (R_SUCCEEDED(r)) {
    if (!imageRead(0, &hdr, sizeof hdr) || hdr.headerSize != sizeof hdr ||
        hdr.fileTableSize < sizeof file || hdr.fileDataOff > size ||
        !imageRead(hdr.fileTableOff, &file, sizeof file) ||
        file.dataOff > size - hdr.fileDataOff ||
        file.dataSize > size - hdr.fileDataOff - file.dataOff) {
      svcOutputDebugString("romfs-layout-error", 18);
      return 0;
    }
    imageBase = hdr.fileDataOff + file.dataOff;
    size = file.dataSize;
  }
#endif
#endif
  if (R_FAILED(r) || !imageRead(4096, &volume, sizeof volume) ||
      volume.magic != 0x3953464E ||
      (u64)volume.size + DEMO_SIZE != size || volume.version != 1 ||
      volume.count != IMAGE_BANKS ||
      volume.entries[IMAGE_BANKS - 1].raw != MEDIA_SIZE) {
    char s[96];
    int len = snprintf(s, sizeof s, "volume-error %08x size=%u magic=%08x",
                       (unsigned)r, (unsigned)size, (unsigned)volume.magic);
    svcOutputDebugString(s, len);
    return 0;
  }
  for (int i = 0; i < IMAGE_BANKS; i++) {
    ImageEntry e = volume.entries[i];
    if (e.base < 8192 || e.base >= size || e.raw > e.size ||
        e.raw > size - e.base || e.count > 16000 ||
        e.size - e.raw != e.count * IMAGE_FRAME)
      return 0;
    if (!e.count)
      continue;
    u32 bytes = (e.count + 1) * 4;
    u32 *p = positions[i] = malloc(bytes);
    if (!p || e.table > size - bytes || !imageRead(e.table, p, bytes) ||
        p[0] != e.base + e.raw || p[e.count] != e.table)
      return 0;
    for (u32 j = 0; j < e.count; j++)
      if (p[j + 1] <= p[j] || p[j + 1] - p[j] > IMAGE_FRAME)
        return 0;
  }
  svcOutputDebugString("volume-ready", 12);
  return 1;
}
static Result assetOpen(Handle *f, int index, const char *name) {
  (void)name;
  *f = index + 1;
  return 0;
}
static Result assetSize(Handle f, u64 *size) {
  *size = volume.entries[f - 1].size;
  return 0;
}
static void assetClose(Handle f) { (void)f; }
static Result assetRead(Handle f, u32 *got, u32 at, void *dst, u32 bytes) {
  if (!f || f > IMAGE_BANKS)
    return -1;
  ImageEntry e = volume.entries[f - 1];
  if (at > e.raw || bytes > e.raw - at || !imageRead(e.base + at, dst, bytes))
    return -1;
  *got = bytes;
  return 0;
}
// Each entry in the index is a physical offset. Adjacent frames share
// one read, but each LZ4 block still has its own exact decode boundary.
static int frameRead(Handle f, u32 at, u8 *dst, u32 size, u8 *scratch) {
  if (!f || f > IMAGE_BANKS || !size || size % IMAGE_FRAME)
    return 0;
  ImageEntry e = volume.entries[f - 1];
  if (at < e.raw || at >= e.size || size > e.size - at ||
      (at - e.raw) % IMAGE_FRAME)
    return 0;
  u32 first = (at - e.raw) / IMAGE_FRAME, count = size / IMAGE_FRAME;
  const u32 *p = positions[f - 1] + first;
  u32 bytes = p[count] - p[0];
  if (bytes == size)
    return imageRead(p[0], dst, size);
  if (bytes > size || !imageRead(p[0], scratch, bytes))
    return 0;
  for (u32 i = 0; i < count; i++, dst += IMAGE_FRAME) {
    const u8 *src = scratch + (p[i] - p[0]);
    u32 n = p[i + 1] - p[i];
    if (n == IMAGE_FRAME)
      memcpy(dst, src, n);
    else if (LZ4_decompress_safe((const char *)src, (char *)dst, n,
                                 IMAGE_FRAME) != IMAGE_FRAME)
      return 0;
  }
  return 1;
}
#else
static Result assetOpen(Handle *f, int index, const char *name) {
  (void)index;
  return FSUSER_OpenFileDirectly(f, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""),
                                 fsMakePath(PATH_ASCII, name), FS_OPEN_READ, 0);
}
#define assetRead FSFILE_Read
#define assetSize FSFILE_GetSize
#define assetClose FSFILE_Close
#endif

// Only PCM, MJPEG and panorama payloads can span nonresident pages.
// Merge consecutive pages so a large sound does not require one IPC per page.
static int readArt(void *dst, u32 pos, u32 bytes) {
#ifdef IMAGE_BUILD
  if (pos > ART_SIZE || bytes > ART_SIZE - pos)
    return 0;
  u8 *out = dst;
  while (bytes) {
    u32 page = pos / ART_PAGE, n = ART_PAGE - pos % ART_PAGE;
    int p = artPages[page];
    int step = p < 0 ? -1 : 1;
    while (n < bytes && artPages[page + 1] == artPages[page] + step) {
      page++;
      n += ART_PAGE;
    }
    if (n > bytes)
      n = bytes;
    if (p < 0) {
      u32 offset = (~p) * ART_PAGE + pos % ART_PAGE;
      if (!imageRead(volume.entries[IMAGE_BANKS - 1].base + offset, out, n)) {
        memset(dst, 0, (out - (u8 *)dst) + bytes);
        svcOutputDebugString("media-read-error", 16);
        return 0;
      }
    } else {
      memcpy(out, artAt(pos), n);
    }
    out += n;
    pos += n;
    bytes -= n;
  }
#else
  memcpy(dst, artAt(pos), bytes);
#endif
  return 1;
}
