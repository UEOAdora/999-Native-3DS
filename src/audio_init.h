// Only Citra/Azahar HLE can accept a placeholder component. A missing
// component on hardware should leave the game running without sound.
static int initGameAudio(void) {
  Result rc = ndspInit();
  if (R_SUCCEEDED(rc))
    return 1;
  if (R_DESCRIPTION(rc) != RD_NOT_FOUND)
    return 0;

  // Luma3DS returns 1 with ID 0 for this query. R_SUCCEEDED(1) is true.
  s64 id = 0;
  if (svcGetSystemInfo(&id, 0x20000, 0) != 0 || (id != 1 && id != 2))
    return 0;
  static const u32 hle[4] = {0};
  ndspUseComponent(hle, sizeof hle, 0xff, 0xff);
  return R_SUCCEEDED(ndspInit());
}
