// Host-backed stand-in for libctru file handles. Never touches a player's SD
// card.
typedef unsigned char u8;
typedef unsigned int u32;
typedef int Handle;
typedef int Result;
enum {
  KEY_SELECT = 1,
  KEY_A = 2,
  KEY_B = 4,
  KEY_RIGHT = 8,
  KEY_LEFT = 16,
  KEY_DOWN = 32,
  KEY_UP = 64,
  KEY_X = 128,
  FS_OPEN_READ = 1,
  FS_OPEN_WRITE = 2,
  FS_OPEN_CREATE = 4
};
static struct {
  int id, stop, target;
  struct {
    int looping;
  } wave;
} ch[11];
static int dirty, offset, nextOffset;
static void play(void) {}
static void stopChannel(int i) {}
static struct {
  char name[96];
  u8 data[20000];
  int size;
} slots[200];
static int fileCount, failNextWrite;
static void resetTestSlots(void) { fileCount = 0; }
static int openSlot(Handle *fd, const char *name, int flags) {
  for (int i = 0; i < fileCount; i++)
    if (!strcmp(slots[i].name, name)) {
      *fd = i;
      return 0;
    }
  if (!(flags & FS_OPEN_CREATE))
    return -1;
  assert(fileCount < LEN(slots) && strlen(name) < sizeof slots[0].name);
  *fd = fileCount++;
  strcpy(slots[*fd].name, name);
  slots[*fd].size = 0;
  return 0;
}
static void corruptSlot(const char *name) {
  int fd;
  assert(!openSlot(&fd, name, FS_OPEN_READ));
  slots[fd].data[4] ^= 1;
}
static int loadSlot(Handle fd, u32 *got, void *data, int bytes) {
  if (bytes != slots[fd].size) {
    *got = 0;
    return -1;
  }
  memcpy(data, slots[fd].data, bytes);
  *got = bytes;
  return 0;
}
static int storeSlot(Handle fd, u32 *put, const void *data, int bytes) {
  if (failNextWrite) {
    failNextWrite = 0;
    *put = 0;
    return -1;
  }
  assert(bytes <= sizeof slots[fd].data);
  memcpy(slots[fd].data, data, bytes);
  slots[fd].size = *put = bytes;
  return 0;
}
#define FSUSER_OpenFileDirectly(fd, a, b, path, flags, v)                      \
  openSlot(fd, path, flags)
#define fsMakePath(t, path) path
#define FSFILE_Read(fd, got, off, dst, n) loadSlot(fd, got, dst, n)
#define FSFILE_Write(fd, put, off, src, n, f) storeSlot(fd, put, src, n)
#define FSFILE_Close(fd) ((void)0)
#define R_SUCCEEDED(x) ((x) == 0)
#define R_FAILED(x) ((x) != 0)
#define svcOutputDebugString(s, n) ((void)0)
#include "../src/save.h"

#include "../src/flow.h"
