// Render and hit-test the same ordered list. An old fixed left reset
// zone could erase a puzzle when touching its displayed A action.
typedef struct {
  const u8 *text;
  u32 key;
} DeviceKey;
static int deviceKeys(DeviceKey *keys) {
  const u8 *first = actionKey, *second = submitKey;
  const int *answer;
  int undo = signalLength(&answer) > 0;
  switch (device) {
  case MINI_B32_OSHIGURUMA:
    first = moveKey;
    second = NULL;
    break;
  case MINI_B11_PIANO:
    first = pianoKey;
    second = NULL;
    break;
  case MINI_B12_SLOT:
    first = stopKey;
    second = NULL;
    break;
  case MINI_B31_GEAR:
    first = rotateKey;
    second = gearHelp;
    break;
  case MINI_A11_TRICKINGPICTURE:
    first = rotateKey;
    second = swapKey;
    break;
  case MINI_A41_CYLINDERLOCK:
    first = upKey;
    second = downKey;
    break;
  case MINI_B32_LOCKINGDEVICE2:
    first = inputKey;
    second = clearKey;
    break;
  case MINI_C31_PANEL:
    first = panelHelp;
    second = NULL;
    break;
  case MINI_A41_BOOKSHELF:
    first = actionKey;
    second = NULL;
    break;
  case MINI_A21_LUCYJOHN:
    first = swapOnlyKey;
    second = NULL;
    break;
  case MINI_A42_CROSS:
  case MINI_B21_LIGHTSOUT:
    first = toggleKey;
    second = NULL;
    break;
  default:
    if (undo || devicePin() >= 0)
      first = inputKey;
    break;
  }
  int n = 0;
  keys[n++] = (DeviceKey){first, first == moveKey ? 0 : KEY_A};
  if (second)
    keys[n++] = (DeviceKey){second, KEY_X};
  if (undo)
    keys[n++] = (DeviceKey){undoKey, KEY_Y};
  keys[n++] = (DeviceKey){resetKey, KEY_L};
  keys[n++] = (DeviceKey){backKey, KEY_B};
  return n;
}
static u32 deviceKeyTouch(int x) {
  DeviceKey keys[5];
  int n = deviceKeys(keys);
  return keys[x * n / 320].key;
}
static void drawDeviceKeys(void) {
  DeviceKey keys[5];
  int n = deviceKeys(keys);
  box(bot, 0, 210, 320, 30, INK);
  for (int i = 0; i < n; i++) {
    int left = (320 * i + n - 1) / n, right = (320 * (i + 1) + n - 1) / n;
    box(bot, left + 1, 211, right - left - 2, 28, PANEL);
    caption(bot, keys[i].text, (left + right) / 2, 214,
            keys[i].key == KEY_L ? GOLD : WHITE);
  }
}
// One coordinate transform for stylus and d-pad, including the short final row.
static int tileRows(void) {
  return (extendedSize() + boardColumns() - 1) / boardColumns();
}
static u32 boardTouch(int x, int y) {
  if (y < 52 || y >= 202 || x < 10 || x >= 310)
    return 0;
  int i = (y - 52) * tileRows() / 150 * boardColumns() +
          (x - 10) * boardColumns() / 300;
  if (i >= extendedSize())
    return 0;
  if (device == MINI_B32_OSHIGURUMA) {
    if (!adjacent(cur, i))
      return 0;
    return i == cur + 1   ? KEY_RIGHT
           : i == cur - 1 ? KEY_LEFT
           : i > cur      ? KEY_DOWN
                          : KEY_UP;
  }
  cur = i;
  return KEY_A;
}
static int signalLabel(int val) {
  switch (device) {
  case MINI_A41_PASSWORD:
    return letters[val];
  case MINI_A31_TELEGRAPH:
    return switchLabels[23 + val];
  case MINI_A31_HELM:
  case MINI_A42_HELM:
    return directions[val / 45];
  default:
    return switchLabels[45 + val];
  }
}
static void boardNumber(int x, int y, int v, int c) {
  if (v >= 100) {
    centerText(bot, digitLabels[v / 100], x - 12, y, c);
    centerText(bot, digitLabels[(v / 10) % 10], x, y, c);
    centerText(bot, digitLabels[v % 10], x + 12, y, c);
  } else if (v >= 0)
    centerText(bot, digitLabels[v], x, y, c);
}
static void drawBoard(void) {
  int n = extendedSize(), cols = boardColumns(), rows = tileRows();
  const int *ans;
  box(bot, 0, 0, 320, 240, INK);
  if (banks[7] && device == MINI_B31_GEAR)
    gearStack();
  box(top, 0, 209, 400, 31, INK);
  centerText(top, nodes[world.node].title, 200, 213, WHITE);
  if (signalLength(&ans)) {
    for (int j = 0; j < used; j++) {
      int step = n == 2 ? 16 : n == 26 ? 35 : 42;
      if (n == 2)
        box(bot, 160 + step * (2 * j - used) / 2 + 1, 21,
            board[j] == 2 ? 4 : 12, 4, GOLD);
      else
        centerText(bot, signalLabel(board[j]),
                   160 + step * (2 * j - used + 1) / 2, 12, GOLD);
    }
    if (!used)
      centerText(bot, switchLabels[37], 160, 12, AQUA);
  } else if (device == MINI_A21_LUCYJOHN) {
    for (int j = 0; j < 2; j++) {
      centerText(bot, switchLabels[34 + j], 50 + 160 * j, 13, AQUA);
      boardNumber(103 + 160 * j, 13, weight(j), GOLD);
    }
  } else if (device == MINI_A41_CYLINDERLOCK) {
    centerText(bot, switchLabels[13], 160, 12, AQUA);
  } else if (device == MINI_A41_BOOKSHELF) {
    centerText(bot, switchLabels[62], 160, 12, AQUA);
  } else if (device == MINI_B21_LIGHTSOUT) {
    centerText(bot, switchLabels[1], 146, 12, AQUA);
    boardNumber(255, 12, b21_lightsout_PRESS_LIMIT[0] - used, GOLD);
  } else if (device == MINI_A42_CROSS) {
    for (int i = 0; i < 6; i++) {
      int x = 35 + 50 * i, ok = rowSum(i) == a42_cross_ANSWER[i];
      boardNumber(x, 1, a42_cross_ANSWER[i], WHITE);
      boardNumber(x, 23, rowSum(i), ok ? AQUA : GOLD);
    }
  } else if (device == MINI_A42_NONARYGAME) {
    for (int i = 0; i < (gameRound() == 3 ? 1 : 2); i++) {
      int x = 40 + i * 160;
      centerText(bot, switchLabels[60 + i], x, 11, i ? AQUA : GOLD);
      boardNumber(x + 35, 11, teamSum(i + 1), WHITE);
      centerText(bot, switchLabels[21], x + 71, 11, WHITE);
      boardNumber(x + 100, 11, a42_nonarygame_ANSWER[2 * gameRound() + i],
                  GOLD);
    }
  } else if (device == MINI_B31_GEAR) {
    centerText(bot, switchLabels[14], 160, 12, AQUA);
  } else if (device == MINI_B32_LOCKINGDEVICE1) {
    for (int j = 0; j < 9; j++)
      boardNumber(40 + 30 * j, 1, j + 1, board[j + 9] ? GOLD : SEA);
    for (int j = 0; j < used; j++)
      boardNumber(64 + 34 * j + (j >= 3 ? 22 : 0), 24, board[j], WHITE);
  } else if (device == MINI_B32_LOCKINGDEVICE2) {
    centerText(bot, switchLabels[41], 160, 12, AQUA);
  } else if (device == MINI_B32_OSHIGURUMA) {
    centerText(bot, switchLabels[9], 74, 12, AQUA);
    centerText(bot, switchLabels[20], 192, 12, WHITE);
    boardNumber(236, 12, used, GOLD);
    boardNumber(270, 12, deviceParam, WHITE);
  } else if (device == MINI_C31_PANEL)
    centerText(bot, switchLabels[17], 160, 12, AQUA);
  else {
    centerText(bot, switchLabels[21], 46, 1, WHITE);
    centerText(bot, switchLabels[19], 46, 23, WHITE);
    for (int i = 0; i < 4; i++) {
      int v = areaPower(i, 0), t = areaPower(i, 1);
      boardNumber(111 + i * 52, 1, t, WHITE);
      boardNumber(111 + i * 52, 23, v, t == v ? AQUA : GOLD);
    }
  }
  for (int i = 0; i < n; i++) {
    int x = 10 + i % cols * 300 / cols, y = 52 + i / cols * 150 / rows,
        w = 300 / cols - 2, h = 150 / rows - 2;
    int c = WHITE, fill = PANEL, lab = -1, sub = -1;
    int v = board[i];
    switch (device) {
    case MINI_A21_LUCYJOHN:
      lab = switchLabels[28 + i];
      sub = switchLabels[34 + v];
      if (v)
        fill = SEA;
      break;
    case MINI_B21_LIGHTSOUT:
      fill = v ? AQUA : PANEL;
      break;
    case MINI_A42_CROSS:
      lab = digitLabels[a42_cross_EACH_PNL_VALUE[i]];
      if (!v)
        c = SEA;
      break;
    case MINI_A42_NONARYGAME:
      lab = digitLabels[1 + i];
      c = v < 0 ? SEA : v == 1 ? GOLD : v == 2 ? AQUA : WHITE;
      break;
    case MINI_B31_GEAR:
      lab = digitLabels[v + 1];
      sub = angles[board[3 + i]];
      break;
    case MINI_B32_LOCKINGDEVICE1:
      lab = digitLabels[1 + i];
      for (int j = 0; j < used; j++)
        if (board[j] == 1 + i)
          c = GOLD;
      break;
    case MINI_B32_LOCKINGDEVICE2:
      lab = v ? digitLabels[v] : -1;
      break;
    case MINI_B32_OSHIGURUMA:
      fill = v < 0 ? 0x4208 : cartGoal(i) ? SEA : PANEL;
      if (v == 1) {
        lab = letters[1];
        c = cartGoal(i) ? AQUA : GOLD;
      }
      if (i == cur)
        lab = letters[15];
      break;
    case MINI_C31_PANEL:
      lab = v == 101 ? digitLabels[14] : letters[panelLetters[i]];
      c = v == 101 ? GOLD : WHITE;
      break;
    case MINI_A41_CYLINDERLOCK:
    case MINI_C32_BRAINWAVES1:
    case MINI_C32_BRAINWAVES2:
      lab = digitLabels[v];
      break;
    case MINI_A41_BOOKSHELF:
      lab = digitLabels[1 + v];
      if (i == picked)
        fill = SEA;
      break;
    case MINI_A31_HELM:
    case MINI_A42_HELM:
      lab = directions[i];
      sub = angles[i];
      break;
    default:
      lab = signalLabel(n == 2 ? i + 2 : i);
      break;
    }
    box(bot, x, y, w, h, fill);
    outline(bot, x, y, w, h, cur == i ? GOLD : SEA);
    if (i == cur)
      outline(bot, x + 1, y + 1, w - 2, h - 2, GOLD);
    if (device == MINI_B31_GEAR)
      caption(bot,
              i == 0   ? goldHelp
              : i == 1 ? silverHelp
                       : copperHelp,
              x + w / 2, y + 13, cur == i ? GOLD : WHITE);
    if (device == MINI_A41_BOOKSHELF && banks[7])
      puzzlePiece(bot, spines, LEN(spines), v, x + w / 2 - 10, y + 7, 20, 134,
                  0);
    else if (lab >= 0)
      centerText(bot, lab, x + w / 2, y + h / 2 - (sub < 0 ? 11 : 23), c);
    if (sub >= 0)
      centerText(bot, sub, x + w / 2, y + h / 2 + 2, AQUA);
  }
  if (wrong) {
    box(bot, 0, 0, 320, 47, INK);
    centerText(bot, W_UI_24, 160, 13, GOLD);
  }
  drawDeviceKeys();
}
