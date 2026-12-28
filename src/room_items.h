#pragma once

// Match the two inventory screens without opening them (which would replace
// the room action list). Consumed items retain their discovery flag of 2.
static int cycleRoomItem(void) {
  int cabin = mode == LOOK;
  int *active = cabin ? &hand : &world.hand;
  int first = 0, next = 0, found = 0;
  int count = cabin ? LEN(items) : LEN(roomItems);
  for (int j = 0; j < count; j++) {
    if (cabin ? !held[items[j]]
              : (roomItems[j].id != world.room || world.bag[j] != 1))
      continue;
    int key = cabin ? items[j] : roomItems[j].key;
    if (!first)
      first = key;
    if (found) {
      next = key;
      break;
    }
    found = key == *active;
  }
  if (!next)
    next = first;
  if (!next || *active == next)
    return 0;
  *active = next;
  return 1;
}
