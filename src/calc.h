#include <math.h>
// Small four-function calculator. Independent of the investigation cursor.
static const int keypad[] = {7, 8, 9, 13, 4,  5, 6,  12,
                             1, 2, 3, 11, 16, 0, 14, 10};
static int padIndex, calcOp, fresh = 1, calcError;
static double total, number;
static void calcButton(u32 k, int dx, int dy) {
  if (k & (KEY_B | KEY_Y)) {
    if (stage == WORLD)
      explore();
    else
      look();
    return;
  }
  padIndex = (padIndex + 16 + dx + 4 * dy) % 16;
  if (!(k & (KEY_A | KEY_X | KEY_L)))
    return;
  int op = k & KEY_X ? 16 : k & KEY_L ? 17 : keypad[padIndex];
  cue(S_SE_SYS_CLICK, 72, 0);
  if (op == 16 || calcError) {
    calcOp = calcError = 0;
    number = total = 0;
    fresh = 1;
    if (op >= 10)
      return;
  }
  if (op < 10) {
    if (fresh)
      number = 0;
    if (number < 10000000)
      number = number * 10 + op;
    fresh = 0;
  } else if (op == 17) {
    if (!fresh)
      number = (int)number / 10;
  } else {
    if (!fresh) {
      if (calcOp == 10)
        number = total + number;
      if (calcOp == 11)
        number = total - number;
      if (calcOp == 12)
        number = total * number;
      if (calcOp == 13) {
        if (number == 0)
          calcError = 1;
        else
          number = total / number;
      }
    }
    if (number > 99999999 || number < -99999999)
      calcError = 1;
    total = number;
    fresh = 1;
    calcOp = op == 14 ? 0 : op;
  }
}
static u32 calcTouch(int x, int y) {
  if (y < 36)
    return x < 97 ? KEY_B : x > 226 ? KEY_L : 0;
  if (y < 78 || x < 8 || x >= 312 || y >= 238)
    return 0;
  padIndex = (y - 78) / 40 * 4 + (x - 8) / 76;
  return KEY_A;
}
static void calcDraw(void) {
  panel(0, 0, 320, 240);
  label(501, 24, 9, AQUA);
  label(510, 136, 9, WHITE);
  label(513, 257, 9, AQUA);
  panel(10, 35, 300, 39);
  if (calcError)
    label(514, 249, 43, GOLD);
  else {
    double positive = fabs(number);
    int whole = (int)positive;
    char digits[20];
    int n =
        snprintf(digits, sizeof digits, "%s%d", number < 0 ? "-" : "", whole);
    int frac = (int)((positive - whole) * 1000000 + 0.5);
    if (frac) {
      if (frac == 1000000)
        n = snprintf(digits, sizeof digits, "%s%d", number < 0 ? "-" : "",
                     whole + 1);
      else {
        n += snprintf(digits + n, sizeof digits - n, ".%06d", frac);
        while (digits[n - 1] == '0')
          n--;
      }
    } else if (number >= 0) {
      label(511, 19, 43, AQUA);
      label(529 + (whole ? 1 + (whole - 1) % 9 : 0), 76, 43, GOLD);
    }
    for (int i = 0; i < n; i++) {
      int d = digits[i] == '-' ? 11 : digits[i] == '.' ? 15 : digits[i] - '0';
      label(529 + d, 296 - (n - i) * 11, 43, WHITE);
    }
    if (calcOp)
      label(529 + calcOp, 289, 43, AQUA);
  }
  for (int i = 0; i < 16; i++) {
    int x = 8 + 76 * (i % 4), y = 78 + 40 * (i / 4);
    panel(x, y, 75, 39);
    int v = keypad[i];
    label(v == 16 ? 512 : 529 + v, x + (v == 16 ? 21 : 31), y + 8,
          i == padIndex ? GOLD
          : v < 10      ? WHITE
                        : AQUA);
  }
}
