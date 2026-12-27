// Read-only media from a standalone homebrew image. SD saves stay separate.
#ifdef IMAGE_BUILD
extern int LZ4_decompress_safe(const char *, char *, int, int);
enum { IMAGE_FRAME = 1024 * 544 / 2 };
typedef struct {
  u32 base, size, raw, table, count;
} ImageEntry;
static struct {
  u32 magic, version, size, count;
  ImageEntry entries[9];
} volume;
static Handle imageFile;
static u32 *positions[9];
static int imageRead(u32 at, void *data, u32 size) {
  u32 got = 0;
  return R_SUCCEEDED(FSFILE_Read(imageFile, &got, at, data, size)) &&
         got == size;
}
static int openVolume(void) {
  const u32 empty[3] = {0};
  FS_Path path = {PATH_BINARY, sizeof empty, empty};
  Result r = FSUSER_OpenFileDirectly(&imageFile, ARCHIVE_ROMFS,
                                     fsMakePath(PATH_EMPTY, ""), path,
                                     FS_OPEN_READ, 0);
  u64 size = 0;
  if (R_FAILED(r) || R_FAILED(FSFILE_GetSize(imageFile, &size)) ||
      !imageRead(4096, &volume, sizeof volume) || volume.magic != 0x3953464E ||
      volume.size != size || volume.version != 1 || volume.count != 9) {
    char s[96];
    int len = snprintf(s, sizeof s, "volume-error %08x size=%u magic=%08x",
                       (unsigned)r, (unsigned)size, (unsigned)volume.magic);
    svcOutputDebugString(s, len);
    return 0;
  }
  for (int i = 0; i < 9; i++) {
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
  if (!f || f > 9)
    return -1;
  ImageEntry e = volume.entries[f - 1];
  if (at > e.raw || bytes > e.raw - at || !imageRead(e.base + at, dst, bytes))
    return -1;
  *got = bytes;
  return 0;
}
static int frameRead(Handle f, u32 at, void *dst, u32 size, void *scratch) {
  if (!f || f > 9 || size != IMAGE_FRAME)
    return 0;
  ImageEntry e = volume.entries[f - 1];
  if (at < e.raw || at >= e.size || (at - e.raw) % size)
    return 0;
  u32 i = (at - e.raw) / size;
  u32 *p = positions[f - 1];
  u32 n = p[i + 1] - p[i];
  if (n == size)
    return imageRead(p[i], dst, size);
  return imageRead(p[i], scratch, n) &&
         LZ4_decompress_safe(scratch, dst, n, size) == (int)size;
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
