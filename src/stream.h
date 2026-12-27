// Story banks are opened separately so an older A01 installation still runs.
static Handle banks[8];
static const u32 bankSizes[] = {STAIRS_SIZE,     HALL_SIZE,    A11B_SIZE,
                                B11B_SIZE,       WORLD_SIZE,   SPEECH_SIZE,
                                CINEMATICS_SIZE, EXHIBITS_SIZE};
static const u32 bankTags[] = {STAIRS_TAG,     HALL_TAG,    A11B_TAG,
                               B11B_TAG,       WORLD_TAG,   SPEECH_TAG,
                               CINEMATICS_TAG, EXHIBITS_TAG};
static const char *bankPaths[] = {
    "/native999-stairs.bin",     "/native999-m10a.bin",
    "/native999-a11b.bin",       "/native999-b11b.bin",
    "/native999-world.bin",      "/native999-speech.bin",
    "/native999-cinematics.bin", "/native999-exhibits.bin"};
static int bankRead(int bank, u32 offset, void *data, u32 count) {
  u32 got = 0;
  return banks[bank] && offset <= bankSizes[bank] &&
         count <= bankSizes[bank] - offset &&
         R_SUCCEEDED(assetRead(banks[bank], &got, offset, data, count)) &&
         got == count;
}
static Handle openBank(int index, const char *path, u32 bytes, u32 tag) {
  Handle f;
  if (R_FAILED(assetOpen(&f, index, path)))
    return 0;
  u32 header[4], got;
  u64 size;
  if (R_SUCCEEDED(assetSize(f, &size)) && size == bytes &&
      R_SUCCEEDED(assetRead(f, &got, 0, header, sizeof header)) &&
      got == sizeof header && header[0] == 0x3154534E && header[1] == tag &&
      header[2] == size)
    return f;
  assetClose(f);
  return 0;
}
static void openStory(void) {
  for (int i = 0; i < LEN(banks); i++)
    banks[i] = openBank(i, bankPaths[i], bankSizes[i], bankTags[i]);
  worldReady = banks[4] && banks[5] && banks[6] && banks[7];
  stairsReady = banks[0] != 0;
  hallReady = banks[1] != 0;
  doorsReady = banks[2] && banks[3];
}
static int fetchStory(void *dst, u32 pos, u32 bytes) {
  // Use a distinct virtual range for the external Japanese speech bank.
  if (pos >= 0x80000000u)
    return bankRead(5, pos - 0x80000000u, dst, bytes);
  unsigned bank = pos / HALL_BANK;
  if (pos >= 0x40000000u)
    bank = 4;
  if (bank >= LEN(banks))
    return 0;
  u32 got, size = bankSizes[bank];
  Handle f = banks[bank];
  if (bank == 4)
    pos -= 0x40000000u;
  else
    pos %= HALL_BANK;
  return f && pos <= size && bytes <= size - pos &&
         R_SUCCEEDED(assetRead(f, &got, pos, dst, bytes)) && got == bytes;
}
// Warm upcoming resources a piece at a time, including during static dialogue.
// Keep enough slack for two actors in one group, but bound the working set.
// A quick tap through a page can only force a synchronous read of the tail.
typedef struct {
  ReadAhead item;
  u8 *data;
  int used;
} Warm;
static Warm warm[8];
static int warmHits, warmMisses;
// Follow only the straight-line part of a script. Never evaluate a choice
// or advance the interpreter speculatively. At most one 40 KiB read per tick.
static ReadAhead speechPlan[4];
static int planSpeech(int start) {
  int count = 0;
  for (int i = start; i >= WORLD_OP && i < LEN(ops) && i < start + 192; i++) {
    Op op = ops[i];
    if (op.code == 38 || op.code == 48 || op.code == 53 || op.code == 55)
      break;
    if (op.code == 102)
      switch (op.value) {
      case F_System_CallScript:
      case F_System_JumpScript:
      case F_System_CallNovel:
      case F_System_Search:
      case F_System_MiniGame:
      case F_System_Exit:
      case F_System_PlayMovie:
      case F_System_PlayMovieSub:
      case F_System_PlayMovieBoth:
      case F_System_SaveScreen:
      case F_System_StaffRoll:
        return count;
      }
    if (op.code != 47)
      continue;
    int id = lines[op.value].voice;
    if (id <= 0 || id >= LEN(clips))
      continue;
    Clip clip = clips[id];
    if (clip.pos < 0x10000000 || clip.n < 1)
      continue;
    speechPlan[count++] =
        (ReadAhead){i, 0x80000000u + (clip.pos - 0x10000000), clip.n * 2};
    if (count == LEN(speechPlan))
      break;
  }
  return count;
}
static void warmStory(void) {
  int active = stage >= STAIRS && stairsReady && (mode == PLAY || mode == TALK);
  static int planAt = -1, planSize;
  int campaign = stage == WORLD && active;
  int changed = campaign && pc != planAt;
  if (changed)
    planSize = planSpeech(pc);
  planAt = campaign ? pc : -1;
  int available = 6 * 1024 * 1024, freeSlot = -1;
  for (int j = 0; j < LEN(warm); j++) {
    Warm *w = warm + j;
    int expired =
        !active || w->item.at < pc || (!campaign && w->item.at >= WORLD_OP);
    if (changed && w->data) {
      expired = 1;
      for (int i = 0; i < planSize; i++)
        if (w->item.at == speechPlan[i].at)
          expired = 0;
    }
    if (w->data && expired) {
      free(w->data);
      *w = (Warm){0};
    }
    if (!w->data) {
      if (freeSlot < 0)
        freeSlot = j;
    } else
      available -= w->item.bytes;
  }
  if (!active)
    return;
  // Never prefetch dialogue from the other branch after entering a door.
  int end = stage == STAIRS ? HALL_OP
            : stage == HALL ? A11B_OP
            : stage == A11B ? B11B_OP
                            : LEN(ops);
  const ReadAhead *schedule = campaign ? speechPlan : upcoming;
  int limit = campaign ? planSize : LEN(upcoming);
  int low = 0, high = limit;
  while (low < high) {
    int m = (low + high) / 2;
    if (schedule[m].at < pc)
      low = m + 1;
    else
      high = m;
  }
  for (int n = low; n < limit; n++) {
    ReadAhead item = schedule[n];
    if (item.at >= end)
      return;
    int slot = -1;
    for (int j = 0; j < LEN(warm); j++)
      if (warm[j].data && warm[j].item.pos == item.pos &&
          warm[j].item.bytes == item.bytes)
        slot = j;
    if (slot < 0) {
      if (freeSlot < 0 || available < item.bytes)
        return;
      slot = freeSlot;
      warm[slot] = (Warm){item, malloc(item.bytes), 0};
      if (!warm[slot].data)
        return;
    }
    Warm *w = warm + slot;
    if (w->used == item.bytes)
      continue;
    u32 size = item.bytes - w->used;
    if (size > 40960)
      size = 40960;
    if (fetchStory(w->data + w->used, item.pos + w->used, size))
      w->used += size;
    return;
  }
}
static int readStory(void *dst, u32 pos, u32 bytes) {
  for (int j = 0; j < LEN(warm); j++) {
    Warm *w = warm + j;
    if (w->data && w->item.pos == pos && w->item.bytes == bytes) {
      memcpy(dst, w->data, w->used);
      if (w->used == bytes) {
        warmHits++;
        return 1;
      }
      dst = (u8 *)dst + w->used;
      pos += w->used;
      bytes -= w->used;
      break;
    }
  }
  if (bytes > 24000)
    warmMisses++;
  if (fetchStory(dst, pos, bytes))
    return 1;
  svcOutputDebugString("story-read-error", 16);
  if (pos >= 0x40000000u)
    worldReady = 0;
  else if (pos >= A11B_BANK)
    doorsReady = 0;
  else if (pos >= HALL_BANK)
    hallReady = 0;
  else
    stairsReady = 0;
  mode = MISSING;
  memset(dst, 0, bytes);
  return 0;
}
// Small positive offsets address embedded samples. Larger positive offsets
// select the speech bank. Negative offsets address the other story banks.
static int readSamples(void *dst, int pos, int first, int bytes) {
  if (pos >= 0x10000000) {
    return readStory(dst, 0x80000000u + (pos - 0x10000000) + first * 2, bytes);
  }
  if (pos < 0)
    return readStory(dst, -pos + first * 2, bytes);
  memcpy(dst, art + pos + first * 2, bytes);
  return 1;
}
