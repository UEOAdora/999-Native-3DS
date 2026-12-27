#include <citro2d.h>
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
// SD reads can occupy more than one display interval in Azahar.
// Keep a small pipeline of independent reads. Workers only write to RAM.
// The render thread owns both textures and consumes the slots in order.
enum { FRAME_BYTES = 1024 * 544 / 2 };
typedef struct {
  Thread thread;
  Handle file;
  LightEvent request, ready;
  int pending, ok;
  u32 pos, size;
  u8 *pixels;
} FilmRead;
static FilmRead queue[4];
static int readers;
static void filmWorker(void *arg) {
  FilmRead *q = arg;
  for (;;) {
    LightEvent_Wait(&q->request);
    if (!q->size)
      return;
#ifdef IMAGE_BUILD
    q->ok =
        frameRead(q->file, q->pos, q->pixels, q->size, q->pixels + FRAME_BYTES);
#else
    u32 got = 0;
    q->ok = R_SUCCEEDED(assetRead(q->file, &got, q->pos, q->pixels, q->size)) &&
            got == q->size;
#endif
    LightEvent_Signal(&q->ready);
  }
}
static void drainFilm(void) {
  for (int i = 0; i < readers; i++) {
    FilmRead *q = queue + i;
    if (q->pending)
      LightEvent_Wait(&q->ready);
    q->pending = 0;
  }
}
static void closeCinema(void) {
  drainFilm();
  for (int i = 0; i < readers; i++) {
    FilmRead *q = queue + i;
    q->size = 0;
    LightEvent_Signal(&q->request);
    threadJoin(q->thread, U64_MAX);
    threadFree(q->thread);
    free(q->pixels);
  }
  if (movieFile)
    assetClose(movieFile);
}
static void queueFrame(int idx, u32 size) {
  if (idx >= filmCount)
    return;
  FilmRead *q = &queue[idx % readers];
  q->file = filmSource();
  q->pos = videoBase() + idx * size;
  q->size = size;
  q->pending = 1;
  LightEvent_Signal(&q->request);
}
static int stageVideo(void *dest, int idx, u32 size) {
  if (idx == 0) {
    drainFilm();
    for (int i = 0; i < readers; i++)
      queueFrame(i, size);
  }
  FilmRead *q = &queue[idx % readers];
  if (!q->pending || q->file != filmSource() ||
      q->pos != videoBase() + idx * size)
    return 0;
  LightEvent_Wait(&q->ready);
  q->pending = 0;
  if (!q->ok)
    return 0;
  memcpy(dest, q->pixels, size);
  queueFrame(idx + readers, size);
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
    for (; readers < LEN(queue); readers++) {
      FilmRead *q = queue + readers;
#ifdef IMAGE_BUILD
      q->pixels = malloc(2 * FRAME_BYTES);
#else
      q->pixels = malloc(FRAME_BYTES);
#endif
      if (!q->pixels)
        break;
      LightEvent_Init(&q->request, RESET_ONESHOT);
      LightEvent_Init(&q->ready, RESET_ONESHOT);
      q->thread = threadCreate(filmWorker, q, 8192, 0x30, -2, false);
      if (!q->thread) {
        free(q->pixels);
        break;
      }
    }
    char msg[48];
    int length = snprintf(msg, sizeof msg, "movie-readers=%d", readers);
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
  video = *dest;
  prefetched = idx;
  u32 got = 0, bytes;
  if (!film && !hdShip) {
    video.width = 256;
    video.height = 512;
    bytes = 256 * 384 * 2;
  } else {
    video.fmt = GPU_ETC1;
    bytes = 1024 * 544 / 2;
  }
  video.size = video.width * video.height * ((film || hdShip) ? 1 : 4) / 2;
  if (nativeVideo && readers) {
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
