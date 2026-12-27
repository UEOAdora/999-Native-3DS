// Snapshot browsing has no execution side effects. Only an explicit second A
// loads.
static int chartOpen(void) { return chart; }
static void scanNodes(void) {
  if (chartScan)
    return;
  for (int i = 0; i < LEN(nodes); i++) {
    known[i] = scanPair(flowSlot(i)) >= 0;
    for (int j = 0; j < LEN(endNodes); j++)
      if (i == endNodes[j]) {
        known[i] = known[i] && latest.state[LEN(latest.state) - 2] == 1;
        if (known[i])
          earned[j] = 1;
      }
  }
  chartScan = 1;
}
static void rememberNode(void) {
  if (!safePoint() || chart)
    return;
  int n = currentNode();
  if (n < 0 || n >= LEN(nodes))
    return;
  if (stage == HALL && lastNode == 4 && n == 3)
    return;
  if (stage == WORLD && world.id != world.room && world.novelPc)
    return;
  if (mode != ENDING && stage == WORLD && endingIndex() >= 0 &&
      n == endNodes[endingIndex()]) {
    // Buffer the scene for replay. Don't publish it until its ending flag
    // is set and the game reaches the save screen.
    if (replayNode != n) {
      captureState(&endingReplay);
      replayNode = n;
    }
    return;
  }
  if (mode == ENDING) {
    int end = endingIndex();
    if (end < 0 || !world.v[endingVars[end]])
      return;
    n = endNodes[end];
    world.node = n;
  }
  if (lastNode == n && mode != ENDING)
    return;
  if (writePair(flowSlot(n))) {
    known[n] = 1;
    if (mode == ENDING) {
      earned[endingIndex()] = 1;
      replayNode = -1;
    }
    lastNode = n;
  } else {
    saveNotice = 62;
    noticeFrames = 90;
  }
}
#include "chart_move.h"
// A read-only anchor. Browsing must neither write nor advance the VM.
static int chartAnchor;
static int chartOrigin(void) {
  int origin = currentNode();
  if (origin >= 0 && origin < LEN(nodes))
    return origin;
  if (recentSlot >= 0) {
    int recent = catalog[recentSlot].node;
    if (recent >= 0 && recent < LEN(nodes) && known[recent])
      return recent;
  }
  int reached = 0;
  for (int j = 0; j < LEN(nodes); j++)
    if (known[j] && nodes[j].y >= nodes[reached].y)
      reached = j;
  return reached;
}
static void chartInput(u32 k) {
  if (!chart) {
    scanNodes();
    chartCursor = chartAnchor = chartOrigin();
    chart = 1;
    confirming = 0;
    return;
  }
  if (k & (KEY_B | KEY_SELECT)) {
    if (confirming)
      confirming = 0;
    else
      chart = 0;
    return;
  }
  if (!confirming && (k & KEY_X)) {
    chartCursor = chartAnchor;
    return;
  }
  if ((k & KEY_A) && known[chartCursor]) {
    if (!confirming) {
      confirming = 1;
      return;
    }
    chart = confirming = 0;
    int result = travelTo(flowSlot(chartCursor));
    if (result <= 0) {
      if (!result)
        known[chartCursor] = 0;
      saveNotice = result < 0 ? 62 : 63;
      noticeFrames = 100;
    }
    return;
  }
  if (!confirming)
    chartCursor = chartMove(chartCursor, !!(k & KEY_RIGHT) - !!(k & KEY_LEFT),
                            !!(k & KEY_DOWN) - !!(k & KEY_UP));
}
