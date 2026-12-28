#include <math.h>
// Small four-function calculator. Independent of the investigation cursor.
static const int keypad[] = {1, 2, 3, 4, 5, 10, 11, 6, 7, 8, 9, 0, 12, 14};
static int padIndex = -1, calcOp, fresh = 1, calcError, rootShown, entered;
static int keyX(int i) {
  return (13 + (i % 7) * 31 + (i % 7 >= 5 ? 14 : 0)) * 5 / 4;
}
static double total, number;
static void calcButton(u32 k, int dx, int dy) {
  if (k & (KEY_B | KEY_Y)) {
    if (stage == WORLD)
      explore();
    else
      look();
    return;
  }
  if (dx || dy)
    padIndex = padIndex < 0 ? 0 : (padIndex + 14 + dx + 7 * dy) % 14;
  if (!(k & (KEY_A | KEY_X | KEY_L | KEY_R | KEY_START)))
    return;
  int op = k & KEY_X ? 16 : k & KEY_L ? 17 : k & KEY_R ? 13 :
           k & KEY_START ? 18 : keypad[padIndex < 0 ? 0 : padIndex];
  cue(S_SE_SYS_CLICK, 72, 0);
  if (op == 18) {
    rootShown = !calcError && number >= 0 && number == (int)number;
    return;
  }
  rootShown = 0;
  if (op == 16 || calcError) {
    entered = 0;
    calcOp = calcError = 0;
    number = total = 0;
    fresh = 1;
    if (op >= 10)
      return;
  }
  entered = 1;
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
  if (y >= 200) {
    padIndex = -1;
    return x < 87 ? KEY_Y : x < 200 ? KEY_START : KEY_X;
  }
  if (y < 115)
    return x < 72 ? (y < 56 ? KEY_L : KEY_R) : 0;
  for (int i = 0; i < 14; i++) {
    int left = keyX(i), topY = i < 7 ? 117 : 156;
    if (x >= left && x < left + 38 && y >= topY && y < topY + 39) {
      padIndex = i;
      return KEY_A;
    }
  }
  return 0;
}
static void calcDraw(void) {
  toolPage = LCD_PAGE;
  lcdText[0][0] = lcdText[1][0] = 0;
  box(bot, 15, 18, 40, 32, 0);
  box(bot, 15, 70, 40, 32, 0);
  label(513, 21, 24, 0x56c9);
  label(542, 28, 76, 0x56c9);
  if (calcError)
    label(514, 253, 25, GOLD);
  else if (entered) {
    int whole = (int)fabs(number);
    // Leave two cells for the extra controls, and keep the sign on screen.
    int precision = 6;
    int n;
    do {
      n = snprintf(lcdText[0], sizeof lcdText[0], "%.*f", precision, number);
    } while (n > 11 && --precision);
    if (precision) {
      while (n > 0 && lcdText[0][n-1] == '0')
        lcdText[0][--n] = 0;
      if (n > 0 && lcdText[0][n-1] == '.')
        lcdText[0][--n] = 0;
    }
    if (rootShown)
      lcdText[1][0] = '0' + (whole ? 1 + (whole - 1) % 9 : 0);
    if (calcOp)
      label(529 + calcOp, 76, 76, AQUA);
  }
  if (padIndex >= 0) {
    int x = keyX(padIndex), y = padIndex < 7 ? 117 : 156;
    box(bot, x, y, 36, 2, AQUA);
    box(bot, x, y + 34, 36, 2, AQUA);
    box(bot, x, y, 2, 36, AQUA);
    box(bot, x + 34, y, 2, 36, AQUA);
  }
}
