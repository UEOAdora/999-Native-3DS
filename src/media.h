// NDSP channel 0 carries speech, 1 music, 2 movie audio, 3..10 effects.
// Reserve 3.7 dB before mixing. Voice peaks can reach full scale on their
// own, even as the cabin water and music channels continue underneath.
#define GAME_GAIN 0.65f
enum { OPT_VOICE, OPT_MUSIC, OPT_SE, OPT_MOVIE, OPT_TEXT, OPT_FONT, OPT_COUNT };
static const u8 defaultLevels[OPT_COUNT] = {10, 10, 10, 10, 1, 0};
static u8 levels[OPT_COUNT] = {10, 10, 10, 10, 1, 0};
static void mixVoice(void) {
  float gain = GAME_GAIN * levels[OPT_VOICE] / 10;
  float mix[12] = {gain, gain};
  ndspChnSetMix(0, mix);
}
typedef struct {
  ndspWaveBuf wave;
  int id, volume, target, left, stop;
} Channel;
static Channel ch[11];
// Keep only two seconds of PCM queued in the DSP. A single 70-second
// wave forces the emulator to manage 1,680,000 samples on the same channel.
enum { BGM_BLOCK = 12000, BGM_SLOTS = 4 };
static ndspWaveBuf music[BGM_SLOTS];
static int head, musicOffset, musicUnderruns;
static Track song;
// Prime adjacent DSP slots with a single sample read up to the loop point.
// The DSP still consumes independent half-second buffers.
static void submitBlocks(int slot, int count) {
  s16 *dst = (s16 *)ch[1].wave.data_pcm16 + slot * BGM_BLOCK;
  int samples = count * BGM_BLOCK;
  for (int done = 0; done < samples;) {
    int n = song.n - musicOffset;
    if (n > samples - done)
      n = samples - done;
#ifdef IMAGE_BUILD
    if (song.id == -2) {
      if (n && !imageRead(volume.size + musicOffset * 2, dst + done, n * 2))
        memset(dst + done, 0, n * 2);
      if (musicOffset + n == song.n) {
        memset(dst + done + n, 0, (samples - done - n) * 2);
        musicOffset = song.n;
        break;
      }
    } else
#endif
    if (!readSamples(dst + done, song.pos, musicOffset, n * 2))
      memset(dst + done, 0, n * 2);
    musicOffset = (musicOffset + n) % song.n;
    done += n;
  }
  DSP_FlushDataCache(dst, samples * 2);
  for (int i = 0; i < count; i++) {
    ndspWaveBuf *w = &music[slot + i];
    memset(w, 0, sizeof *w);
    w->data_pcm16 = dst + i * BGM_BLOCK;
    w->nsamples = BGM_BLOCK;
    ndspChnWaveBufAdd(1, w);
  }
}
static void pumpMusic(void) {
  if (!ch[1].id)
    return;
  if (music[(head + BGM_SLOTS - 1) % BGM_SLOTS].status == NDSP_WBUF_DONE)
    musicUnderruns++;
  for (int n = 0; n < BGM_SLOTS && music[head].status == NDSP_WBUF_DONE; n++) {
    submitBlocks(head, 1);
    head = (head + 1) % BGM_SLOTS;
  }
}

static void stopChannel(int i) {
  if (!audio || !ch[i].id)
    return;
  ndspChnWaveBufClear(i);
  linearFree((void *)ch[i].wave.data_pcm16);
  memset(&ch[i], 0, sizeof ch[i]);
}
static int channel(int id) {
  for (int i = 1; i < LEN(ch); i++)
    if (ch[i].id == id && ch[i].wave.status != NDSP_WBUF_DONE)
      return i;
  return 0;
}
static void mixTrack(int i) {
  float v = ch[i].volume * (i == 1 ? 0.0030f : i == 2 ? 0.0060f : 0.0048f);
  if (i != 2)
    v *= GAME_GAIN;
  v *= levels[i == 1 ? OPT_MUSIC : i == 2 ? OPT_MOVIE : OPT_SE] / 10.f;
  float m[12] = {v, v};
  ndspChnSetMix(i, m);
}
static void adjust(int id, int volume, int duration) {
  if (!id && volume < 0) {
    for (int i = 1; i < LEN(ch); i++)
      stopChannel(i);
    return;
  }
  int i = channel(id);
  if (!i)
    return;
  Channel *p = ch + i;
  p->stop = volume < 0;
  p->target = p->stop ? 0 : volume;
  p->left = duration;
  if (!duration) {
    p->volume = p->target;
    mixTrack(i);
    if (p->stop)
      stopChannel(i);
  }
}
static void adjustMusic(int volume, int duration) {
  if (ch[1].id)
    adjust(ch[1].id, volume, duration);
}
static void queueTrack(int i, Track t, int volume, int duration) {
  stopChannel(i);
  if (!audio)
    return;
  s16 *data = linearAlloc((i == 1 ? BGM_BLOCK * BGM_SLOTS : t.n) * 2);
  if (!data) {
    svcOutputDebugString("audio-alloc-fail", 16);
    return;
  }
  if (i != 1) {
    if (!(i == 2 && film >= BASE_FILMS
              ? bankRead(6, t.pos, data, t.n * 2)
              : readSamples(data, t.pos, 0, t.n * 2))) {
      linearFree(data);
      return;
    }
    DSP_FlushDataCache(data, t.n * 2);
  }
  Channel *p = ch + i;
  p->id = t.id;
  p->volume = duration ? 0 : volume;
  p->left = duration;
  p->target = volume;
  p->wave.data_pcm16 = data;
  p->wave.nsamples = t.n;
  p->wave.looping = t.loop;
  ndspChnReset(i);
  ndspChnSetRate(i, 24000);
  ndspChnSetFormat(i, NDSP_FORMAT_MONO_PCM16);
  mixTrack(i);
  if (i == 1) {
    head = musicOffset = 0;
    song = t;
    submitBlocks(0, BGM_SLOTS);
  } else
    ndspChnWaveBufAdd(i, &p->wave);
}
static void cue(int id, int volume, int duration) {
  if (!audio)
    return;
  for (int j = 0; j < LEN(tracks); j++)
    if (tracks[j].id == id) {
      Track t = tracks[j];
      if (t.loop && channel(id)) {
        adjust(id, volume, duration);
        return;
      }
      int i = 1;
      if (t.loop != 2 && id != S_M04_BGM_D_04 && id != S_M05_BGM_E_01 &&
          id != S_M19_BGM_E_13 && id != S_M08_BGM_E_04 &&
          id != S_M16_BGM_E_10 && id != S_M18_BGM_E_12 &&
          id != S_M17_BGM_E_11) {
        for (i = 3;
             i < LEN(ch) && ch[i].id && ch[i].wave.status != NDSP_WBUF_DONE;
             i++)
          ;
        if (i == LEN(ch))
          for (i = 3; i < LEN(ch) && ch[i].wave.looping; i++)
            ;
        if (i == LEN(ch))
          return;
      }
      if (t.loop == 2)
        t.loop = 1;
      queueTrack(i, t, volume, duration);
      return;
    }
}
static void movie(int id) {
  if (stage == WORLD && banks[6]) {
    for (int i = 0; i < LEN(campaignFilms); i++)
      if (campaignFilms[i].id == id) {
        film = BASE_FILMS + i;
        filmFrame = 0;
        filmRate = 30;
        filmCount = campaignFilms[i].count;
        streaming = startFilm = movieScale = 1;
        prefetched = -1;
        return;
      }
  }
  if (nativeVideo) {
    for (int i = 0; i < LEN(films) + LEN(hallFilms); i++) {
      if (filmAt(i).id != id)
        continue;
      film = i;
      filmFrame = 0;
      filmRate = film || hdShip ? 30 : 60;
      filmCount = vid[3 + i * 2];
      streaming = startFilm = movieScale = 1;
      prefetched = -1;
      return;
    }
  }
  for (int i = 0; i < LEN(hallFilms); i++)
    if (hallFilms[i].id == id) {
      film = LEN(films) + i;
      filmFrame = 0;
      filmRate = 15;
      streaming = startFilm = movieScale = 1;
      filmCount = hallFilms[i].count;
      prefetched = -1;
      return;
    }
  for (int i = 0; i < LEN(films); i++)
    if (films[i].id == id) {
      Film f = films[i];
      film = i;
      filmFrame = 0;
      streaming = movieFile != 0;
      filmRate = streaming || !i ? 15 : 10;
      filmCount = streaming ? vid[3 + i * 2] : f.count;
      startFilm = 1;
      prefetched = -1;
      movieScale = 1;
      return;
    }
}
static void mediaTick(void) {
  if (stage >= STAIRS && stageTick(0))
    dirty = 1;
  for (int i = 1; i < LEN(ch); i++) {
    Channel *p = ch + i;
    if (!p->id)
      continue;
    if (p->wave.status == NDSP_WBUF_DONE) {
      stopChannel(i);
      continue;
    }
    if (p->left) {
      p->volume += (p->target - p->volume) / p->left;
      mixTrack(i);
      if (!--p->left && p->stop)
        stopChannel(i);
    }
  }
  for (int i = 0; i < 2; i++) {
    if (shake[i]) {
      dirty = 1;
      if (shakeTime[i] > 0 && --shakeTime[i] == 0)
        shake[i] = 0;
    }
    if (fade[i]) {
      shade[i] += (fadeGoal[i] - shade[i]) / fade[i];
      if (!--fade[i]) {
        shade[i] = fadeGoal[i];
        if (!i)
          fromPicture = -1;
      }
      dirty = 1;
    }
  }
}
