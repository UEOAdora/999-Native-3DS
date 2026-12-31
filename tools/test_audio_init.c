// Exercise the production preflight with an in-memory SD file and DSP stub.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef int Result, Handle;
typedef int64_t s64;
typedef uint64_t u64;
typedef uint32_t u32;
typedef uint8_t u8;
#define R_SUCCEEDED(rc) ((rc) >= 0)
#define R_FAILED(rc) ((rc) < 0)
#define R_SUMMARY(rc) (rc)
#define R_DESCRIPTION(rc) (rc)
#define RS_NOTFOUND (-1)
#define RD_NOT_FOUND (-2)

static int openResult, query, emulator, failure, calls, loaded, closed;
static u8 image[0x308];
static u32 length, shortRead;
#define FSUSER_OpenFileDirectly(f, ...) (*(f) = 1, openResult)
static Result FSFILE_GetSize(Handle f, u64 *v) { *v = length; return 0; }
static Result FSFILE_Read(Handle f, u32 *got, int offset, void *dst, u32 n) {
  assert(n <= sizeof image);
  *got = n - shortRead;
  memcpy(dst, image, *got);
  return 0;
}
static void FSFILE_Close(Handle f) { closed++; }
static Result svcGetSystemInfo(s64 *id, u32 type, int param) {
  assert(type == 0x20000 && !param);
  *id = emulator;
  return query;
}
// The ARM build uses mbedTLS. This stub checks the exact span and digest
// comparison without linking a host crypto library.
static int mbedtls_sha256_ret(const u8 *src, size_t n, u8 *hash, int shortHash) {
  assert(n == 4 && !shortHash);
  memset(hash, *src, 32);
  return 0;
}
static void ndspUseComponent(const void *data, u32 size, int prog, int mask) {
  assert(prog == 255 && mask == 255);
  if (!data) return;
  if (size == 16) assert(!query && (emulator == 1 || emulator == 2));
  else assert(size == sizeof image && !memcmp(data, image, size));
  loaded++;
}
static Result ndspInit(void) { calls++; return failure; }
#include "../src/audio_init.h"

static void check(enum AudioStatus want) {
  calls = loaded = closed = 0;
  assert(initGameAudio() == want);
  assert(calls == (want == AUDIO_OK || want == AUDIO_FAILED));
  assert(loaded == calls && closed == !openResult);
  if (want == AUDIO_OK) releaseDspImage();
  assert(!dspImage);
}
static void word(int at, u32 x) { memcpy(image + at, &x, 4); }
int main(void) {
  openResult = RS_NOTFOUND;
  query = 1;
  check(AUDIO_MISSING);
  emulator = 2;
  check(AUDIO_MISSING);
  query = 0;
  check(AUDIO_OK);
  emulator = 1;
  check(AUDIO_OK);
  emulator = 3;
  check(AUDIO_MISSING);
  openResult = -3;
  check(AUDIO_READ);
  openResult = 0;
  emulator = 2; // Even an emulator must not load a corrupt file.
  check(AUDIO_INVALID);
  length = 16;
  check(AUDIO_INVALID);
  length = DSP_LIMIT + 1;
  check(AUDIO_INVALID);
  length = sizeof image;
  shortRead = 1;
  check(AUDIO_READ);
  shortRead = 0;
  check(AUDIO_INVALID);
  memcpy(image + 0x100, "DSP1", 4);
  word(0x104, length - 1);
  check(AUDIO_INVALID);
  word(0x104, length);
  check(AUDIO_INVALID);
  image[0x10e] = 11;
  check(AUDIO_INVALID);
  image[0x10e] = 2;
  for (int i = 0; i < 2; i++) {
    int at = 0x120 + i * 48;
    word(at, DSP_HEADER + 4*i);
    word(at+8, 4);
    image[DSP_HEADER + 4*i] = 10+i;
    memset(image+at+16, 10+i, 32);
  }
  check(AUDIO_OK);
  image[0x304]++;
  check(AUDIO_HASH);
  image[0x304]--;
  word(0x158, UINT32_MAX);
  check(AUDIO_INVALID);
  word(0x158, 4);
  word(0x150, 0x2ff);
  check(AUDIO_INVALID);
  word(0x150, 0x304);
  failure = -1;
  check(AUDIO_FAILED);
  failure = 0;
  check(AUDIO_OK);
}
