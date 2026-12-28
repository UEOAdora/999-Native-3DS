#include <citro2d.h>
#include "scene_texture.h"
// Local SD acceleration is optional. The standalone 3DSX retains its MJPEG
// films.
static Handle movieFile;
static u32 vid[32];
static u16 shipTicks[448];
static int nativeVideo, hdShip, lastFilmDraw;
#define BASE_FILMS (LEN(films) + LEN(hallFilms))
#define TOTAL_FILMS (BASE_FILMS + LEN(campaignFilms))
static Film filmAt(int i) {
  if (i >= BASE_FILMS)
    return campaignFilms[i - BASE_FILMS];
  return i >= LEN(films) ? hallFilms[i - LEN(films)] : films[i];
}
static u32 videoBase(void) {
  return film >= BASE_FILMS ? filmAt(film).start : vid[2 + film * 2];
}
static Handle filmSource(void) {
  return film >= BASE_FILMS ? banks[6] : movieFile;
}
static int clockFrame(void) {
  if (!nativeVideo || film != 0)
    return filmFrame;
  return hdShip ? filmFrame / 2 : shipTicks[filmFrame] / 4;
}
static int openingTime(int frame) {
  if (hdShip)
    return frame * 2;
  return nativeVideo ? shipTicks[frame] : openingTicks[frame];
}
static int filmRate, filmCount, streaming, startFilm;
static u64 filmStart;
static C3D_Tex video;
// One sequential reader decodes the next pair while the renderer consumes
// the current pair. Only the renderer touches GPU textures.
enum { FRAME_BYTES = 1024 * 544 / 2, VIDEO_BATCH = 2 };
typedef struct {
  Thread thread;
  Handle file;
  LightEvent request, ready;
  int pending, ok;
  u32 pos, size;
  u8 *front, *back, *scratch;
} FilmRead;
static FilmRead reader;
#ifdef TEST_RUN
static int videoReads, videoFrames;
#endif
static void filmWorker(void *arg) {
  FilmRead *q = arg;
  for (;;) {
    LightEvent_Wait(&q->request);
    if (!q->size)
      return;
#ifdef IMAGE_BUILD
    q->ok = frameRead(q->file, q->pos, q->back, q->size, q->scratch);
#else
    u32 got = 0;
    q->ok = R_SUCCEEDED(assetRead(q->file, &got, q->pos, q->back, q->size)) &&
            got == q->size;
#endif
    LightEvent_Signal(&q->ready);
  }
}
static void drainFilm(void) {
  if (reader.pending)
    LightEvent_Wait(&reader.ready);
  reader.pending = 0;
}
static void closeCinema(void) {
  drainFilm();
  if (reader.thread) {
    reader.size = 0;
    LightEvent_Signal(&reader.request);
    threadJoin(reader.thread, U64_MAX);
    threadFree(reader.thread);
  }
  free(reader.front);
  free(reader.back);
  free(reader.scratch);
  if (movieFile)
    assetClose(movieFile);
}
static void queueFrames(int idx, u32 size) {
  int count = filmCount - idx;
  if (count <= 0)
    return;
  reader.file = filmSource();
  reader.pos = videoBase() + idx * size;
  reader.size = (count < VIDEO_BATCH ? count : VIDEO_BATCH) * size;
#ifdef TEST_RUN
  videoReads++;
  videoFrames += reader.size / size;
#endif
  reader.pending = 1;
  LightEvent_Signal(&reader.request);
}
static int stageVideo(void *dest, int idx, u32 size) {
  if (idx == 0) {
    drainFilm();
    queueFrames(0, size);
  }
  if (idx % VIDEO_BATCH == 0) {
    if (!reader.pending || reader.file != filmSource() ||
        reader.pos != videoBase() + idx * size)
      return 0;
    drainFilm();
    if (!reader.ok)
      return 0;
    u8 *old = reader.front;
    reader.front = reader.back;
    reader.back = old;
    queueFrames(idx + VIDEO_BATCH, size);
  }
  memcpy(dest, reader.front + (idx % VIDEO_BATCH) * size, size);
  return 1;
}
static void openCinema(void) {
  u32 n = 0;
  if (R_FAILED(assetOpen(&movieFile, 8, "/native999-a01-video.bin")))
    return;
  u64 size = 0;
  int ok = R_SUCCEEDED(assetRead(movieFile, &n, 0, vid, sizeof vid)) &&
           n == sizeof vid;
  hdShip = ok && vid[0] == 0x334d564e && vid[1] == 30;
  nativeVideo = hdShip || (ok && vid[0] == 0x324d564e && vid[1] == 30);
  if (hdShip)
    ok = vid[3] == 850;
  else if (nativeVideo) {
    ok = R_SUCCEEDED(assetRead(movieFile, &n, sizeof vid, shipTicks,
                               sizeof shipTicks)) &&
         n == sizeof shipTicks && vid[3] > 0 && vid[3] <= LEN(shipTicks) &&
         shipTicks[0] == 0;
    for (int j = 1; ok && j < vid[3]; j++)
      ok = shipTicks[j] > shipTicks[j - 1] && shipTicks[j] < 1700;
  } else
    ok = ok && vid[0] == 0x314d564e && vid[1] == 15 &&
         vid[3] == LEN(openingTicks);
  u32 expected = nativeVideo ? 1024 : 64;
  int count = LEN(films) + (nativeVideo ? LEN(hallFilms) : 0);
  for (int i = 0; ok && i < count; i++) {
    int frames = vid[3 + i * 2];
    if (vid[2 + i * 2] != expected || frames <= 0 || frames > 850 ||
        (i && abs(frames * (nativeVideo ? 800 : 1600) - filmAt(i).n) > 4800))
      ok = 0;
    expected += frames * ((i || hdShip) ? 1024 * 544 / 2 : 256 * 384 * 2);
  }
  if (!ok || R_FAILED(assetSize(movieFile, &size)) || size != expected) {
    assetClose(movieFile);
    movieFile = 0;
    nativeVideo = hdShip = 0;
    svcOutputDebugString("movie-cache-invalid", 19);
  }
  if (nativeVideo) {
    reader.front = malloc(VIDEO_BATCH * FRAME_BYTES);
    reader.back = malloc(VIDEO_BATCH * FRAME_BYTES);
#ifdef IMAGE_BUILD
    reader.scratch = malloc(VIDEO_BATCH * FRAME_BYTES);
#endif
    int allocated = reader.front && reader.back;
#ifdef IMAGE_BUILD
    allocated = allocated && reader.scratch;
#endif
    if (allocated) {
      LightEvent_Init(&reader.request, RESET_ONESHOT);
      LightEvent_Init(&reader.ready, RESET_ONESHOT);
      reader.thread = threadCreate(filmWorker, &reader, 8192, 0x30, -2, false);
    }
    if (!reader.thread) {
      free(reader.front);
      free(reader.back);
      free(reader.scratch);
      reader = (FilmRead){0};
    }
    char msg[48];
    int length = snprintf(msg, sizeof msg, "movie-readers=%d batch=%d",
                          reader.thread != NULL, reader.thread ? VIDEO_BATCH : 1);
    svcOutputDebugString(msg, length);
  }
}
static Film activeFilm(void) { return filmAt(film); }
static int prefetched = -1;
static int readVideo(C3D_Tex *dest, int idx) {
  const void *copy = !film && !nativeVideo && idx > 0 &&
                             prefetched == idx - 1 && openingCopy[idx]
                         ? video.data
                         : NULL;
  prefetched = idx;
  u32 got = 0, bytes;
  if (!film && !hdShip) {
    video = *dest;
    video.width = 256;
    video.height = 512;
    video.size = video.width * video.height * 2;
    bytes = 256 * 384 * 2;
  } else {
    video = sceneTexture(dest, dest->data);
    bytes = 1024 * 544 / 2;
  }
  if (nativeVideo && reader.thread) {
    if (!stageVideo(video.data, idx, bytes)) {
      svcOutputDebugString("movie-error queue", 17);
      film = -1;
      mode = ERROR;
      return 0;
    }
#ifdef IMAGE_BUILD
  } else if (nativeVideo) {
    u8 *work = malloc(bytes);
    int ok = work && frameRead(filmSource(), videoBase() + idx * bytes,
                               video.data, bytes, work);
    free(work);
    if (!ok) {
      film = -1;
      mode = ERROR;
      return 0;
    }
#endif
  } else if (film >= BASE_FILMS) {
    if (!bankRead(6, videoBase() + idx * bytes, video.data, bytes)) {
      mode = ERROR;
      film = -1;
      return 0;
    }
  } else if (!nativeVideo && film >= LEN(films)) {
    if (!readStory(video.data, activeFilm().start + idx * bytes, bytes))
      return 0;
  } else if (copy)
    memcpy(video.data, copy, bytes);
  else if (R_FAILED(assetRead(movieFile, &got, vid[2 + film * 2] + idx * bytes,
                              video.data, bytes)) ||
           got != bytes) {
    svcOutputDebugString("movie-error sd", 14);
    streaming = 0;
    return 0;
  }
  GSPGPU_FlushDataCache(video.data, bytes);
  return 1;
}
