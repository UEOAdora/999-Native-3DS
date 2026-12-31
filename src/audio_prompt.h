#include "dsp_labels.h"
static void dspText(u16 *fb, const DspLabel *label, int center, int y, int color) {
  int left = center - label->width / 2;
  for (int j = 0; j < 20; j++)
    for (int x = 0; x < label->width; x++)
      if (label->bits[j][x/8] & (128 >> (x%8)))
        pixel(fb, left+x, y+j, color);
}
static void presentStartup(void) {
  for (int i = 0; i < 2; i++) {
    int w = i ? 320 : 400;
    C3D_TexFlush(uiTex + i);
    C2D_TargetClear(screens[i], C2D_Color32(0, 0, 0, 255));
    C2D_Flush();
    C3D_FrameDrawOn(screens[i]);
    C2D_SceneSize(240, w, true);
    draw(uiTex + i, 0, 0, w, 240, 0, 0, w, 240);
  }
  C3D_FrameEnd(0);
}
#ifdef SPLIT_CIA
static void sdWarning(void) {
  beginUI();
  box(top, 0, 0, 400, 240, INK);
  box(bot, 0, 0, 320, 240, INK);
#ifdef VOICE_EN
  dspText(top, &dsp_sd_en, 200, 54, GOLD);
#else
  dspText(top, &dsp_sd_jp, 200, 54, GOLD);
#endif
  dspText(top, &dsp_sd_path, 200, 108, AQUA);
  dspText(top, &dsp_sd_help, 200, 162, WHITE);
  dspText(bot, &dsp_sd_back, 160, 110, WHITE);
  presentStartup();
  while (aptMainLoop()) {
    hidScanInput();
    if (hidKeysDown() & KEY_B)
      break;
    gspWaitForVBlank();
  }
}
#endif
static void drawDspWarning(enum AudioStatus status, int retried) {
  const DspLabel *reason[] = {NULL, &dsp_missing, &dsp_read, &dsp_invalid,
                              &dsp_hash, &dsp_failed};
  beginUI();
  box(top, 0, 0, 400, 240, INK);
  box(top, 0, 0, 400, 40, PANEL);
  box(top, 0, 39, 400, 1, AQUA);
  dspText(top, &dsp_title, 200, 10, AQUA);
  dspText(top, reason[status], 200, 54, GOLD);
  dspText(top, &dsp_path, 200, 83, WHITE);
  box(top, 15, 116, 370, 1, SEA);
  dspText(top, &dsp_step1, 200, 133, WHITE);
  dspText(top, &dsp_step2, 200, 166, WHITE);
  dspText(top, &dsp_step3, 200, 199, AQUA);
  box(bot, 0, 0, 320, 240, INK);
  dspText(bot, retried ? &dsp_again : &dsp_back, 160, 21, retried ? GOLD : WHITE);
  for (int i = 0; i < 2; i++) {
    int y = 59 + 66*i;
    box(bot, 24, y, 272, 52, i ? PANEL : 0x124e);
    outline(bot, 24, y, 272, 52, i ? AQUA : GOLD);
    dspText(bot, i ? &dsp_mute : &dsp_retry, 160, y+16, i ? WHITE : GOLD);
  }
  dspText(bot, &dsp_note, 160, 197, AQUA);
  presentStartup();
}
static int startAudio(void) {
  int retried = 0;
  for (;;) {
    enum AudioStatus status = initGameAudio();
    if (status == AUDIO_OK) {
      buffer = linearAlloc(MAX_SPEECH * 2);
      if (buffer) {
        ndspSetOutputMode(NDSP_OUTPUT_STEREO);
        ndspChnReset(0);
        audio = 1;
        return 1;
      }
      ndspExit();
      releaseDspImage();
      status = AUDIO_FAILED;
    }
    drawDspWarning(status, retried);
    for (;;) {
      if (!aptMainLoop())
        return 0;
      hidScanInput();
      u32 key = hidKeysDown();
      if (key & KEY_TOUCH) {
        touchPosition pos;
        hidTouchRead(&pos);
        if (pos.px >= 24 && pos.px < 296) {
          if (pos.py >= 59 && pos.py < 111) key |= KEY_A;
          if (pos.py >= 125 && pos.py < 177) key |= KEY_B;
        }
      }
      if (key & KEY_B)
        return 1;
      if (key & KEY_A)
        break;
      gspWaitForVBlank();
    }
    retried = 1;
  }
}
