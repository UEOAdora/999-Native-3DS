// Host-side check of the actual generated code and the same VM as the 3DSX.
// Run after the local import with a C compiler and -Ilocal.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>

#include "../src/vm.h"

static int moviesPlayed;
static void movie(int id) {
  if (stage == HALL)
    assert(id == hallFilms[moviesPlayed % 3].id);
  else {
    const int four[] = {3, 1, 2, 3, 4, 5, 6, -1}, five[] = {0, 1, 7, 8, 9, -1};
    int i = moviesPlayed - 6;
    assert(i >= 0 && i < (stage == A11B ? LEN(four) : LEN(five)));
    int film = stage == A11B ? four[i] : five[i];
    assert(id == (film < 0 ? -1 : hallFilms[film].id));
  }
  moviesPlayed++;
}
static void adjust(int id, int volume, int duration) {}
static void adjustMusic(int volume, int duration) {}
static void cue(int id, int volume, int duration) {
  for (int i = 0; i < LEN(tracks); i++)
    if (tracks[i].id == id)
      return;
  assert(!"unmapped audio");
}
static int covered[843];
static void route(int a, int b, int root, int door) {
  int responses[] = {a, b, root, door};
  int page[843] = {0};
  int count = 0, branch = 0;
  historyCount = moviesPlayed = 0;
  startHall();
  for (int step = 0; step < 4000 && mode != CLEAR; step++) {
    assert(mode == PLAY);
    delay = waitTrack = 0;
    stageTick(1);
    run();
    if (mode == CHOOSE) {
      assert(question == count && count < 4);
      assert(pendingDoorSave == (question == 3));
      pendingDoorSave = 0;
      assert(line == questions[question].first - 1);
      answerQuestion(questions[question].count);
      assert(mode == CHOOSE);
      answerQuestion(responses[count++]);
    } else if (mode == TALK) {
      if (stage != HALL) {
        assert(stage == (door ? B11B : A11B));
        assert(line == (door ? B11B_LINE : A11B_LINE) + branch);
        if (stage == A11B && branch == 176) {
          assert(cast[0].pose && cast[1].pose && cast[0].corner == -1 &&
                 cast[1].corner == 3);
        }
        branch++;
        mode = PLAY;
        continue;
      }
      int n = line - HALL_LINE;
      assert(n >= 0 && n < 843 && !page[n]);
      page[n] = covered[n] = 1;
      mode = PLAY;
    }
  }
  assert(mode == CLEAR && count == 4 && moviesPlayed == (door ? 12 : 14) &&
         !pendingDoorSave);
  assert(hallVar[ROUTE_A] == !door && hallVar[ROUTE_B] == door);
  assert(branch == (door ? 147 : 185));
  assert(picture >= SCENE_BANK);
  assert(hallVar[DIGITAL_ROOT] == (root == 2));
  for (int i = 397; i < 412; i++)
    assert(page[i] == ((i - 397) / 5 == a));
  for (int i = 528; i < 552; i++)
    assert(page[i] == ((i < 537 ? 0 : i < 543 ? 1 : 2) == b));
  for (int i = 806; i < 809; i++)
    assert(page[i] == (root == (i == 808 ? 3 : i - 806)));
  for (int i = 809; i < 814; i++)
    assert(page[i] == (root != 2));
  assert(page[814] && page[839]);
}

int main(void) {
  assert(A11B_LINE - HALL_LINE == 843 && LEN(questions) == 4 + WORLD_QUESTIONS);
  assert(LEN(styled) == LEN(lines) &&
         LEN(speakers) == LEN(lines) - STAIRS_LINE);
  assert(STAIRS_SAVE_VERSION == 2017229523u && SAVE_VERSION == 1808753840u);
  for (int q = 0; q < 4; q++)
    for (int i = 0; i < questions[q].count; i++)
      assert(styled[questions[q].first + i].length <= 17);
  stairsReady = 1;
  startHall();
  assert(mode == MISSING);
  hallReady = 1;
  startDoor(A11B);
  assert(mode == MISSING);
  assert(HALL_SAVE_VERSION == 1832548813u && B11B_LINE - A11B_LINE == 185 &&
         WORLD_LINE - B11B_LINE == 147);
  doorsReady = 1;
  for (int i = 0; i < 72; i++)
    route(i / 24, i / 8 % 3, i / 2 % 4, i % 2);
  int pages = 0, voices = 0;
  for (int i = 0; i < 843; i++) {
    int choice = 0;
    for (int q = 0; q < 4; q++) {
      int offset = HALL_LINE + i - questions[q].first;
      choice |= offset >= 0 && offset <= questions[q].count;
    }
    assert(covered[i] == !choice);
    pages += covered[i];
    voices += !!lines[HALL_LINE + i].voice;
  }
  printf(
      "M10a: 72 routes, %d pages, %d voiced, 12 options and 4 cursor records\n",
      pages, voices);
  int clips = 0;
  for (int i = A11B_LINE; i < WORLD_LINE; i++)
    clips += !!lines[i].voice;
  printf("A11b / B11b: 185 + 147 pages, %d voiced, both Seek films and room "
         "boundaries verified\n",
         clips);
  return 0;
}
