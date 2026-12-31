// Exercise normal machine inputs using the validation data imported from DS.
static int solve(int d) {
  const int *a;
  int n = signalLength(&a);
  if (n) {
    for (int i = 0; i < n; i++)
      press(extendedSize() == 8   ? a[i] / 45
            : extendedSize() == 2 ? a[i] - 2
                                  : a[i],
            0);
    press(0, 1);
  } else if (devicePin() >= 0) {
    char s[12];
    sprintf(s, "%d", devicePin());
    for (int i = 0; s[i]; i++)
      press(s[i] - '0', 0);
    press(0, 1);
  } else if (d == MINI_A21_LUCYJOHN) {
    for (int i = 0; i < 6; i++)
      if (a21_lucyjohn_ANSWER[i])
        press(i, 0);
  } else if (d == MINI_B21_LIGHTSOUT || d == MINI_A42_CROSS) {
    for (int m = 0; m < 512 && mode == MACHINE; m++) {
      resetDevice();
      for (int j = 0; j < 9 && mode == MACHINE && !wrong; j++)
        if (m & (1 << j))
          press(j, 0);
    }
  } else if (d == MINI_A42_NONARYGAME) {
    for (int m = 0; m < 512 && mode == MACHINE; m++) {
      resetDevice();
      for (int j = 0; j < 9; j++)
        if (board[j] >= 0) {
          press(j, 0);
          if (m & (1 << j))
            press(j, 0);
        }
      press(0, 1);
    }
  } else if (d == MINI_A41_CYLINDERLOCK) {
    for (int i = 0; i < 6; i++)
      for (int j = 0; j < a41_cylinderlock_ANSWER[i]; j++)
        press(i, 0);
  } else if (d == MINI_A41_BOOKSHELF) {
    press(0, 0);
    press(3, 0);
    press(2, 0);
    press(3, 0);
  } else if (d == MINI_C31_PANEL) {
    for (int j = 0; j < 9; j++)
      if (c31_panel_ANSWER[j] == 101)
        press(j, 0);
  } else if (d == MINI_B31_GEAR) {
    // Wrong move first: changing the upper pair leaves the left plate alone.
    press(2, 0);
    press(0, 0);
    press(1, 1);
    assert(board[0] == 1 && board[1] == 0 && board[2] == 2);
    assert(board[3] == 4 && board[4] == 6 && board[5] == 4);
    press(0, 1);
    assert(board[0] == 1 && board[1] == 2 && board[2] == 0);
    assert(board[5] == 5);
    resetDevice();
    for (int j = 0; j < 3; ++j)
      for (int t = 0; t < b31_gear_BASIC_ANGLE[j] / 45; ++t)
        press(j, 0);
    assert(mode == MACHINE); // Correct angles, wrong positions.
    press(0, 1);
    press(1, 1);
    // Gold and silver have been reset, and so has copper.
    assert(board[3] == 4 && board[4] == 6 && board[5] == 5);
    for (int slot = 0; slot < 3; ++slot) {
      int steps[] = {6, 5, 4};
      for (int t = 0; t < steps[slot]; ++t)
        press(slot, 0);
    }
  } else if (d == MINI_B32_LOCKINGDEVICE1) {
    int lamps[9];
    memcpy(lamps, board + 9, sizeof lamps);
    press(0, 0);
    press(0, 1);
    assert(wrong && used == 1 && board[0] == 1 && same(lamps, board + 9, 9));
    for (int j = 1; j <= 6; ++j)
      press(j, 0);
    assert(wrong && used == 6 && same(lamps, board + 9, 9));
    press(0, 0);
    assert(!wrong && used == 5 && board[0] == 2);
    resetDevice();
    const char *s = "127389129346149258124359";
    for (int j = 0; s[j]; j++) {
      press(s[j] - '1', 0);
      if (j % 6 == 5)
        press(0, 1);
    }
  } else if (d == MINI_B32_LOCKINGDEVICE2) {
    int cells[] = {8, 1, 6, 3, 5, 7, 4, 9, 2};
    for (int j = 0; j < 9; j++)
      for (int i = 0; i < 11 && board[j] != cells[j]; i++)
        press(j, 0);
  } else if (d == MINI_C32_BRAINWAVES1 || d == MINI_C32_BRAINWAVES2) {
    for (int i = 0; i < 4; i++) {
      int a = d == MINI_C32_BRAINWAVES2 ? c32_brainwaves2_ANSWER[i]
                                        : c32_brainwaves1_ANSWER[i];
      while (board[i] != a)
        press(i, 0);
    }
    press(0, 1);
  } else if (d == MINI_B32_OSHIGURUMA) {
    const char *s = "LDLDDRDRRURUULDDRDLUUUULLDDDRRLLUURURDDDURD";
    for (int j = 0; s[j]; j++) {
      char c = s[j];
      cartMove(cur + (c == 'U' ? -5 : c == 'D' ? 5 : c == 'L' ? -1 : 1));
    }
  }
  return mode == PLAY;
}
