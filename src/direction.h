// Scene state uses DS coordinates. Save only identifiers and timings, never
// offsets into the supplemental resource bank or transient GPU pointers.
typedef struct {
  int value, origin, target, left, duration;
} Motion;
typedef struct {
  Motion camera[2], actors, red[2];
  int mono[2], nameSides[2], outgoing;
} Direction;
static Direction direction;
static int noticeKind;
static int moveX, moveY, moveSide;
static const CameraImage *cameraImage(int id) {
  int l = 0, r = LEN(cameraImages);
  while (l < r) {
    int m = (l + r) / 2;
    if (cameraImages[m].id < id)
      l = m + 1;
    else
      r = m;
  }
  return l < LEN(cameraImages) && cameraImages[l].id == id ? cameraImages + l
                                                           : NULL;
}
static void moveTo(Motion *p, int target, int frames) {
  p->origin = p->value;
  p->target = target;
  p->duration = p->left = frames > 0 ? frames : 0;
  if (!p->duration)
    p->value = target;
  if (frames > delay)
    delay = frames;
}
static int motionTick(Motion *p, int finish) {
  if (!p->left)
    return 0;
  p->left = finish ? 0 : p->left - 1;
  p->value = p->target + (p->origin - p->target) * p->left / p->duration;
  return 1;
}
static int directionTick(int finish) {
  int changed = motionTick(&direction.actors, finish);
  for (int i = 0; i < 2; i++) {
    changed |= motionTick(&direction.red[i], finish);
    changed |= motionTick(&direction.camera[i], finish);
  }
  return changed;
}
static void beginCamera(int screen, int id, int offset) {
  if (screen != 1)
    direction.outgoing = direction.camera[0].value;
  const CameraImage *im = cameraImage(id);
  for (int i = 0; i < 2; i++)
    if (screen == 3 || screen == i)
      moveTo(direction.camera + i, im && im->color ? offset : 0, 0);
}
// Convert DS offsets only at draw time. 255 and 256 both occur at the
// end of the horizontal sweep. The vertical slides use a 192-line travel.
static int cameraOffset(int position, int span, int horizontal) {
  int extent = horizontal ? 256 : 192;
  if (position <= 0)
    return 0;
  if (position >= extent - horizontal)
    return span;
  return (position * span + extent / 2) / extent;
}
static void assignSide(int actor, int side) {
  for (int i = 0; i < 2; i++)
    if (direction.nameSides[i] == actor)
      direction.nameSides[i] = 0;
  if (side == 1 || side == 2)
    direction.nameSides[side - 1] = actor;
}
static int confirmInterlude(int accept) {
  if (mode != INTERLUDE)
    return 0;
  if (noticeKind == F_System_MoveIcon) {
    // Resume the pending conditional with a real result, including cancel.
    if (sp <= 0)
      return 0;
    stack[sp - 1] = !!accept;
  }
  if (noticeKind != F_System_KeyWait)
    spoken = -1;
  mode = PLAY;
  return 1;
}
