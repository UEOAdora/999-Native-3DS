// Host test for startup without calling the DSP service.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>
typedef int Result;
typedef int64_t s64;
typedef uint32_t u32;
#define R_SUCCEEDED(rc) ((rc) >= 0)
#define R_DESCRIPTION(rc) ((rc) & 1023)
#define RD_NOT_FOUND 1018

static int first, retry, query, calls, probes, placeholders;
static s64 emulator;
static Result ndspInit(void) { return calls++ ? retry : first; }
static Result svcGetSystemInfo(s64 *id, u32 type, int param) {
  assert(type == 0x20000 && param == 0);
  probes++;
  *id = emulator;
  return query;
}
static void ndspUseComponent(const void *data, u32 size, int prog, int mask) {
  assert(data && size && prog == 255 && mask == 255);
  placeholders++;
}
#include "../src/audio_init.h"

static void check(int rc, int result, int id, int second, int usesHle, int ok) {
  first = rc;
  query = result;
  emulator = id;
  retry = second;
  calls = probes = placeholders = 0;
  assert(initGameAudio() == ok);
  assert(probes == (rc < 0 && R_DESCRIPTION(rc) == RD_NOT_FOUND));
  assert(placeholders == usesHle && calls == 1 + usesHle);
}
int main(void) {
  const int missing = RD_NOT_FOUND - 1024;
  check(0, 0, 2, 0, 0, 1);
  check(-1, 0, 2, 0, 0, 0);
  check(missing, 1, 0, 0, 0, 0);
  check(missing, -1, 2, 0, 0, 0);
  check(missing, 0, 0, 0, 0, 0);
  check(missing, 0, 3, 0, 0, 0);
  check(missing, 0, 1, 0, 1, 1);
  check(missing, 0, 2, 0, 1, 1);
  check(missing, 0, 2, -1, 1, 0);
}
