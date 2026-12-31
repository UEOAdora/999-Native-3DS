// The SD component must remain valid for NDSP's entire lifetime (including
// sleep/resume). Never ask libctru to reopen a file after validating it.
enum AudioStatus {
  AUDIO_OK, AUDIO_MISSING, AUDIO_READ, AUDIO_INVALID, AUDIO_HASH, AUDIO_FAILED
};
enum { DSP_HEADER = 0x300, DSP_LIMIT = 0x10000 };
static u32 dspWord(const u8 *p) {
  u32 n;
  memcpy(&n, p, sizeof n);
  return n;
}
static enum AudioStatus checkDsp(const u8 *data, u32 size) {
  if (size < DSP_HEADER || size > DSP_LIMIT ||
      memcmp(data + 0x100, "DSP1", 4) || dspWord(data + 0x104) != size)
    return AUDIO_INVALID;
  int count = data[0x10e];
  if (!count || count > 10)
    return AUDIO_INVALID;
  for (int i = 0; i < count; i++) {
    const u8 *entry = data + 0x120 + i * 0x30;
    u32 start = dspWord(entry), length = dspWord(entry + 8);
    if (!length || start < DSP_HEADER || start > size || length > size - start)
      return AUDIO_INVALID;
    u8 hash[32];
    if (mbedtls_sha256_ret(data + start, length, hash, 0) ||
        memcmp(hash, entry + 16, sizeof hash))
      return AUDIO_HASH;
  }
  return AUDIO_OK;
}

static u8 *dspImage;
static void releaseDspImage(void) {
  ndspUseComponent(NULL, 0, 0xff, 0xff);
  free(dspImage);
  dspImage = NULL;
}
static enum AudioStatus initGameAudio(void) {
  Handle file;
  Result rc = FSUSER_OpenFileDirectly(&file, ARCHIVE_SDMC,
      fsMakePath(PATH_EMPTY, ""), fsMakePath(PATH_ASCII, "/3ds/dspfirm.cdc"),
      FS_OPEN_READ, 0);
  if (R_FAILED(rc)) {
    // Luma returns 1 with ID 0. Only accept an explicit emulator ID.
    s64 id = 0;
    if (svcGetSystemInfo(&id, 0x20000, 0) != 0 || (id != 1 && id != 2))
      return R_SUMMARY(rc) == RS_NOTFOUND || R_DESCRIPTION(rc) == RD_NOT_FOUND
                 ? AUDIO_MISSING : AUDIO_READ;
    static const u32 hle[4] = {0};
    ndspUseComponent(hle, sizeof hle, 0xff, 0xff);
  } else {
    u64 size = 0;
    u32 got = 0;
    enum AudioStatus status = AUDIO_READ;
    if (R_SUCCEEDED(FSFILE_GetSize(file, &size))) {
      if (size < DSP_HEADER || size > DSP_LIMIT)
        status = AUDIO_INVALID;
      else if ((dspImage = malloc(size)) &&
               R_SUCCEEDED(FSFILE_Read(file, &got, 0, dspImage, size)) &&
               got == size)
        status = checkDsp(dspImage, got);
    }
    FSFILE_Close(file);
    if (status != AUDIO_OK) {
      free(dspImage);
      dspImage = NULL;
      return status;
    }
    ndspUseComponent(dspImage, got, 0xff, 0xff);
  }
  if (R_SUCCEEDED(ndspInit()))
    return AUDIO_OK;
  releaseDspImage();
  return AUDIO_FAILED;
}
