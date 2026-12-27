static int chartMove(int here, int dx, int dy) {
  int next = here, cost = 99999;
  for (int j = 0; j < LEN(nodes); j++) {
    int x = nodes[j].x - nodes[here].x, y = nodes[j].y - nodes[here].y;
    if (dy * y <= 0 && !(dx * x > 0 && !y))
      continue;
    int score = abs(y) * 300 + abs(x);
    if (score < cost) {
      cost = score;
      next = j;
    }
  }
  return next;
}
