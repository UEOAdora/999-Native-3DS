// State of the novel after the cabin, kept outside the original room arrays.
enum { STAIRS = 3, HALL, A11B, B11B, WORLD };
static int doorsReady, pendingDoorSave;
enum { ANSWER_VAR, DIGITAL_ROOT, ROUTE_A, ROUTE_B, HALL_VARS };
static int hallReady, question, hallVar[HALL_VARS], fixedEyes[2];
static const int questionStep = 36;
static int questionFirst(void) {
  return questions[question].count > 6 ? cur / 5 * 5 : 0;
}
static int questionRows(void) {
  int n = questions[question].count;
  if (n <= 6) return n;
  n -= questionFirst();
  return n < 5 ? n : 5;
}
static int questionTop(void) {
  return 119 - questionRows() * questionStep / 2;
}
typedef struct {
  int pose, x, corner, opacity, remaining, duration, leaving;
} Actor;
static Actor cast[2];
static int stairsReady, slideLeft, slideFrames;
static void adjustMusic(int volume, int duration);
static void startStairs(void) {
  memset(cast, 0, sizeof cast);
  stage = STAIRS;
  picture = secondary = fromPicture = spoken = -1;
  slideFrames = slideLeft = group = delay = waitTrack = sp = base = novelCount =
      0;
  for (int i = 0; i < 2; i++) {
    shade[i] = fade[i] = shake[i] = 0;
  }
  mode = stairsReady ? PLAY : MISSING;
  pc = STAIRS_OP;
}
static void startHall(void) {
  startStairs();
  stage = HALL;
  memset(hallVar, 0, sizeof hallVar);
  memset(fixedEyes, 0, sizeof fixedEyes);
  question = 0;
  pc = HALL_OP;
  if (!hallReady)
    mode = MISSING;
}
static void startDoor(int next) {
  // The JumpScript has already set the route flag. Leave the cabin inventory,
  // read history and global story flags intact across the transition.
  startStairs();
  stage = next;
  memset(fixedEyes, 0, sizeof fixedEyes);
  pc = stage == A11B ? A11B_OP : B11B_OP;
  if (!hallReady || !doorsReady)
    mode = MISSING;
}
static void worldAnswer(int selection);
static void answerQuestion(int selection) {
  if (mode != CHOOSE || selection < 0 || selection >= questions[question].count)
    return;
  if (stage == WORLD)
    worldAnswer(selection);
  else
    hallVar[ANSWER_VAR] = selection;
  cur = 0;
  mode = PLAY;
}
static void placeActor(int who, int expression, int x, int frames, int corner) {
  int pose = 0;
  for (int j = 0; j < LEN(poses); j++)
    if (poses[j].who == who && poses[j].expression == expression)
      pose = j + 1;
  int slot = -1;
  for (int j = 0; j < LEN(cast); j++) {
    if (cast[j].pose && poses[cast[j].pose - 1].who == who) {
      slot = j;
      break;
    }
    if (!cast[j].pose && slot < 0)
      slot = j;
  }
  if (stage == WORLD) {
    if (!pose)
      for (int j = 0; j < LEN(poses); j++)
        if (poses[j].who == who &&
            (poses[j].expression % 50 == expression % 50 || !pose))
          pose = j + 1;
    if (!pose)
      return;
    if (slot < 0)
      slot = cast[1].leaving || (!cast[0].leaving && x > 0) ? 1 : 0;
  }
  if (slot < 0 || !pose) {
    mode = ERROR;
    return;
  }
  fixedEyes[slot] = 0;
  cast[slot] = (Actor){pose, x, corner, frames ? 0 : 255, frames, frames, 0};
  if (frames > delay)
    delay = frames;
}
static void removeActors(int who, int frames) {
  for (int j = 0; j < LEN(cast); j++) {
    Actor *a = &cast[j];
    if (!a->pose || (who && poses[a->pose - 1].who != who))
      continue;
    if (!frames)
      a->pose = 0;
    else {
      a->leaving = 1;
      a->remaining = a->duration = frames;
      if (frames > delay)
        delay = frames;
    }
  }
}
static int stageTick(int finish) {
  int changed = stage == WORLD ? directionTick(finish) : 0;
  if (slideLeft) {
    slideLeft = finish ? 0 : slideLeft - 1;
    changed = 1;
  }
  for (int i = 0; i < LEN(cast); i++) {
    Actor *a = &cast[i];
    if (a->pose && a->remaining) {
      a->remaining = finish ? 0 : a->remaining - 1;
      int part = 255 * a->remaining / a->duration;
      a->opacity = a->leaving ? part : 255 - part;
      if (!a->remaining && a->leaving)
        a->pose = 0;
      changed = 1;
    }
  }
  return changed;
}
