// The game supplies all initial states, target arrays and per-room variants.
// Small touch boards use row-major positions. L restores the initial state.
static int board[32], picked;
// Depth in the DS action script also selects the position: top, right,
// left. Angles belong to the plate, while input targets the physical slot.
static int gearAt(int slot) {
  for (int i = 0; i < 3; ++i)
    if (board[i] == slot)
      return i;
  return -1;
}
static int extendedSize(void) {
  switch (device) {
  case MINI_B21_LIGHTSOUT:
  case MINI_A42_CROSS:
  case MINI_A42_NONARYGAME:
  case MINI_B32_LOCKINGDEVICE1:
  case MINI_B32_LOCKINGDEVICE2:
  case MINI_C31_PANEL:
    return 9;
  case MINI_A31_HELM:
  case MINI_A42_HELM:
    return 8;
  case MINI_A21_LUCYJOHN:
  case MINI_A41_CYLINDERLOCK:
    return 6;
  case MINI_A31_TELEGRAPH:
    return 5;
  case MINI_C32_BRAINWAVES1:
  case MINI_C32_BRAINWAVES2:
  case MINI_A41_BOOKSHELF:
    return 4;
  case MINI_B31_GEAR:
    return 3;
  case MINI_A32_MORSE:
  case MINI_A42_MORSE:
    return 2;
  case MINI_A41_PASSWORD:
    return 26;
  case MINI_B32_OSHIGURUMA:
    return 25;
  default:
    return 0;
  }
}
static int boardColumns(void) {
  switch (extendedSize()) {
  case 25:
    return 5;
  case 26:
    return 7;
  case 9:
    return device == MINI_C31_PANEL ? 9 : 3;
  case 8:
    return 4;
  case 6:
    return device == MINI_A21_LUCYJOHN ? 3 : 6;
  default:
    return extendedSize();
  }
}
static int same(const int *a, const int *b, int n) {
  return !memcmp(a, b, n * sizeof *a);
}
static int rootOf(int n) { return n ? 1 + (n - 1) % 9 : 0; }
static int gameRound(void) {
  return deviceParam >= 0 && deviceParam < 4 ? deviceParam : 0;
}
static void boardInit(void) {
  memset(board, 0, sizeof board);
  picked = -1;
  switch (device) {
  case MINI_B21_LIGHTSOUT:
    for (int i = 0; i < 9; i++)
      board[i] = b21_lightsout_PNL_FIRST_FLAG[3 * (i % 3) + i / 3] - 1;
    break;
  case MINI_A42_CROSS:
    for (int i = 0; i < 9; i++)
      board[i] = !a42_cross_DEFAULT_PNL_FLG[i];
    break;
  case MINI_A42_NONARYGAME:
    for (int i = 0; i < 4; i++) {
      int n = a42_nonarygame_NOT_OPERATE[gameRound() * 4 + i];
      if (n > 0 && n <= 9)
        board[n - 1] = -1;
    }
    break;
  case MINI_A41_BOOKSHELF:
    for (int i = 0; i < 4; i++)
      board[i] = i;
    break;
  case MINI_C31_PANEL:
    for (int i = 0; i < 9; i++)
      board[i] = i;
    break;
  case MINI_B31_GEAR:
    for (int i = 0; i < 3; i++) {
      board[i] = b31_gear_BEGIN_DEP[i];
      board[3 + i] = b31_gear_BASIC_ANGLE[i] / 45;
    }
    break;
  case MINI_B32_LOCKINGDEVICE1:
    memcpy(board + 9, b32_lockingdevice1_BEGIN_LAMP,
           sizeof b32_lockingdevice1_BEGIN_LAMP);
    break;
  case MINI_B32_OSHIGURUMA:
    for (int i = 0; i < 25; i++) {
      int s = b32_oshiguruma_map[(i % 5) * 5 + i / 5];
      board[i] = s == 5 ? 1 : s == 2 || s == 3 ? -1 : 0;
      if (s == 6)
        cur = i;
    }
    break;
  case MINI_C32_BRAINWAVES1:
  case MINI_C32_BRAINWAVES2:
    for (int i = 0; i < 4; i++)
      board[i] = 1;
    break;
  }
}
static int rowSum(int i) {
  int s = 0;
  for (int j = 0; j < 3; j++) {
    int p = i < 3    ? 3 * i + j
            : i < 6  ? i - 3 + 3 * j
            : i == 6 ? 4 * j
                     : 2 + 2 * j;
    s +=
        board[p] * (device == MINI_A42_CROSS ? a42_cross_EACH_PNL_VALUE[p] : 1);
  }
  return s;
}
static int teamSum(int id) {
  int s = 0;
  for (int i = 0; i < 9; i++)
    if (board[i] == id)
      s += i + 1;
  return rootOf(s);
}
static int weight(int side) {
  int n = 300;
  for (int j = 0; j < 6; j++)
    n += a21_lucyjohn_BODY_WEIGHT[2 * j + (side ^ board[j])];
  return n;
}
static int areaPower(int area, int target) {
  int total = 0, b = device == MINI_C32_BRAINWAVES2;
  const int *weights =
      b ? c32_brainwaves2_BTN_VALUE : c32_brainwaves1_BTN_VALUE;
  const int *answer = b ? c32_brainwaves2_ANSWER : c32_brainwaves1_ANSWER;
  for (int i = 0; i < 4; i++)
    total +=
        weights[(i * (2 + b) + (target ? answer[i] : board[i]) - 1) * 4 + area];
  return total;
}
static void finishDevice(int ok);
static void resetDevice(void);
static int cartGoal(int pos) {
  return b32_oshiguruma_map[(pos % 5) * 5 + pos / 5] == 4;
}
static int adjacent(int a, int b) {
  return b >= 0 && b < 25 && abs(a / 5 - b / 5) + abs(a % 5 - b % 5) == 1;
}
static void cartMove(int next) {
  if (wrong || !adjacent(cur, next) || board[next] < 0)
    return;
  if (board[next]) {
    int beyond = next + (next - cur);
    if (!adjacent(next, beyond) || board[beyond])
      return;
    board[beyond] = 1;
    board[next] = 0;
  }
  cur = next;
  used++;
  for (int j = 0; j < 25; j++)
    if (cartGoal(j) && !board[j]) {
      if (deviceParam > 0 && used >= deviceParam)
        wrong = 1;
      return;
    }
  finishDevice(1);
}
static int signalLength(const int **answer) {
  switch (device) {
  case MINI_A31_TELEGRAPH:
    *answer = a31_telegraph_ANSWER;
    return 7;
  case MINI_A41_PASSWORD:
    *answer = a41_password_ANSWER;
    return LEN(a41_password_ANSWER);
  case MINI_A31_HELM:
    *answer = a31_helm_ANSWER;
    return LEN(a31_helm_ANSWER);
  case MINI_A42_HELM:
    *answer = a42_helm_ANSWER;
    return LEN(a42_helm_ANSWER);
  case MINI_A32_MORSE:
    *answer = a32_morse_ANSWER;
    return LEN(a32_morse_ANSWER) - 1;
  case MINI_A42_MORSE:
    *answer = a42_morse_ANSWER;
    return LEN(a42_morse_ANSWER) - 1;
  default:
    return 0;
  }
}
static void extendedStep(int submit) {
  const int *answer = NULL;
  int n = signalLength(&answer);
  if (n) {
    int v = cur;
    if (device == MINI_A31_HELM || device == MINI_A42_HELM)
      v *= 45;
    if (device == MINI_A32_MORSE || device == MINI_A42_MORSE)
      v += 2;
    if (submit) {
      if (used == n && same(board, answer, n))
        finishDevice(1);
      else
        wrong = 1;
    } else {
      if (wrong || used >= n)
        used = wrong = 0;
      board[used++] = v;
    }
    return;
  }
  int i = cur;
  switch (device) {
  case MINI_A21_LUCYJOHN:
    if (!submit)
      board[i] ^= 1;
    if (same(board, a21_lucyjohn_ANSWER, 6))
      finishDevice(1);
    break;
  case MINI_A42_CROSS:
  case MINI_B21_LIGHTSOUT:
    if (submit)
      return;
    if (wrong) {
      resetDevice();
      cur = i;
    }
    for (int j = 0; j < 9; j++)
      if (abs(i / 3 - j / 3) + abs(i % 3 - j % 3) <= 1)
        board[j] ^= 1;
    if (device == MINI_B21_LIGHTSOUT) {
      used++;
      for (int j = 0; j < 9; j++)
        if (!board[j]) {
          wrong = used >= b21_lightsout_PRESS_LIMIT[0];
          return;
        }
    } else
      for (int j = 0; j < 6; j++)
        if (rowSum(j) != a42_cross_ANSWER[j])
          return;
    finishDevice(1);
    break;
  case MINI_A42_NONARYGAME:
    if (!submit) {
      if (board[i] >= 0)
        board[i] = (board[i] + 1) % 3;
      wrong = 0;
      return;
    } else {
      int count[3] = {0};
      for (int j = 0; j < 9; j++)
        if (board[j] >= 0)
          count[board[j]]++;
      int last = gameRound() == 3;
      int ok =
          !count[0] && count[1] >= 3 && count[1] <= 5 && count[2] <= 5 &&
          teamSum(1) == a42_nonarygame_ANSWER[2 * gameRound()] &&
          (last ? !count[2]
                : count[2] >= 3 &&
                      teamSum(2) == a42_nonarygame_ANSWER[2 * gameRound() + 1]);
      if (ok)
        finishDevice(1);
      else
        wrong = 1;
    }
    break;
  case MINI_A41_CYLINDERLOCK:
    board[i] = (board[i] + (submit ? 9 : 1)) % 10;
    if (same(board, a41_cylinderlock_ANSWER, 6))
      finishDevice(1);
    break;
  case MINI_A41_BOOKSHELF:
    if (picked < 0) {
      picked = i;
      return;
    }
    {
      int t = board[picked];
      board[picked] = board[i];
      board[i] = t;
      picked = -1;
    }
    // The DS stores a position for each book. Here the board stores a book per
    // slot.
    for (int j = 0; j < 4; j++)
      if (a41_bookshelf_ANSWER[board[j]] != j)
        return;
    finishDevice(1);
    break;
  case MINI_C31_PANEL:
    if (board[i] == 101)
      board[i] = i;
    else {
      int cnt = 0;
      for (int j = 0; j < 9; j++)
        cnt += board[j] == 101;
      if (cnt < 4)
        board[i] = 101;
    }
    if (same(board, c31_panel_ANSWER, 9))
      finishDevice(1);
    break;
  case MINI_B31_GEAR:
    if (submit) {
      // The three arrows join the upper-left, upper-right and lower pair.
      int other = (i + 2) % 3;
      for (int j = 0; j < 3; ++j) {
        if (board[j] != i && board[j] != other)
          continue;
        board[j] = board[j] == i ? other : i;
        board[3 + j] = b31_gear_BASIC_ANGLE[j] / 45;
      }
    } else {
      int j = gearAt(i);
      if (j < 0)
        return;
      board[3 + j] = (board[3 + j] + 7) % 8;
    }
    if (same(board, b31_gear_ANSWER_DEP, 3) && !board[3] && !board[4] &&
        !board[5])
      finishDevice(1);
    break;
  case MINI_B32_LOCKINGDEVICE1:
    wrong = 0;
    if (!submit) {
      for (int j = 0; j < used; j++)
        if (board[j] == i + 1) {
          for (int k = j + 1; k < used; k++)
            board[k - 1] = board[k];
          board[--used] = 0;
          return;
        }
      if (used < 6)
        board[used++] = i + 1;
      else
        wrong = 1;
    } else if (used != 6) {
      wrong = 1; // Keep the partial group and lamp state available for correction.
    } else {
      for (int j = 0; j < 2; j++)
        board[8 + rootOf(rowSum(j))] ^= 1;
      used = 0;
      memset(board, 0, 9 * sizeof *board);
      for (int j = 9; j < 18; j++)
        if (!board[j])
          return;
      finishDevice(1);
    }
    break;
  case MINI_B32_LOCKINGDEVICE2:
    if (submit) {
      board[i] = 0;
      return;
    }
    for (int step = 0; step < 10; step++) {
      int v = (board[i] + 1) % 10, ok = 1;
      board[i] = v;
      if (!v)
        break;
      for (int j = 0; j < 9; j++)
        if (i != j && board[j] == v)
          ok = 0;
      if (ok)
        break;
    }
    for (int j = 0; j < 8; j++)
      if (rowSum(j) != 15)
        return;
    finishDevice(1);
    break;
  case MINI_C32_BRAINWAVES1:
  case MINI_C32_BRAINWAVES2:
    if (submit) {
      if (same(board,
               device == MINI_C32_BRAINWAVES1 ? c32_brainwaves1_ANSWER
                                              : c32_brainwaves2_ANSWER,
               4))
        finishDevice(1);
      else
        wrong = 1;
    } else {
      wrong = 0;
      board[i] = 1 + board[i] % (device == MINI_C32_BRAINWAVES1 ? 2 : 3);
    }
    break;
  }
}
