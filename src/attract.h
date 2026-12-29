// The DS title is silent until it transitions into the two-screen demo.
// Use the music stream for its soundtrack, without entering story playback.
static int drawTitleDemo(int index) {
  u32 pos = demoFrames[index].offset;
  u32 n = demoFrames[index+1].offset - pos;
  if (!decoder)
    decoder = tjInitDecompress();
  if (!decoder || n > 1024*1024 || pos > DEMO_SIZE - n)
    return 0;
  C3D_FrameBegin(0);
  u8 *jpeg = backgrounds[0].data, *rgb = backgrounds[1].data;
  textureId[0] = textureId[1] = -1;
  if (!imageRead(volume.size + pos, jpeg, n) ||
      tjDecompress2(decoder, jpeg, n, rgb, 256, 0, 384, 0, 256 | 2048) < 0) {
    C3D_FrameEnd(0);
    return 0;
  }
  u16 *dst = backgrounds[0].data;
  for (int y = 0; y < 384; y++)
    for (int x = 0; x < 256; x++) {
      u8 *p = rgb + (256*y + x)*3;
      dst[morton(x, y, 1024)] = RGB8_to_565(p[0], p[1], p[2]);
    }
  GSPGPU_FlushDataCache(dst, 1024*384*2);
  for (int i = 0; i < 2; i++) {
    int w = i ? 320 : 400;
    C2D_TargetClear(screens[i], C2D_Color32(0, 0, 0, 255));
    C2D_Flush();
    C3D_FrameDrawOn(screens[i]);
    C2D_SceneSize(240, w, true);
    draw(backgrounds, 0, 192*i, 256, 192, (w-320)/2, 0, 320, 240);
  }
  C3D_FrameEnd(0);
  return 1;
}

static int titleIdle(u32 *key) {
  static u64 idle, started;
  static int last = -1;
  u64 now = osGetTime();
  if (!started) {
    if (mode != TITLE || settingsOpen || chart || saveMenu || flash.shape ||
        *key || hidKeysHeld()) {
      idle = 0;
      return 0;
    }
    if (!idle)
      idle = now;
    if (now - idle < 20000)
      return 0;
    started = now;
    queueTrack(1, (Track){-2, 0, DEMO_SAMPLES, 0}, 100, 0);
  }
  u64 sample = (now - started) * 24;
  if (!*key && sample < DEMO_SAMPLES) {
    int next = last;
    while (next+1 < LEN(demoFrames)-1 && demoFrames[next+1].sample <= sample)
      next++;
    if (next == last || drawTitleDemo(next)) {
      last = next;
      return 1;
    }
  }
  // Consume the skip press; never activate the highlighted game action.
  *key = 0;
  stopChannel(1);
  started = idle = 0;
  last = -1;
  dirty = 1;
  return 0;
}
