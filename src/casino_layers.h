#pragma once
#include "slot_ids.h"

// The open lid and both solved panels replace the same PC texture blocks.
// Keep the DS flags intact for hit testing and existing saves.
static int panelVisible(int pic, int layer) {
  if (!world.layers[layer])
    return 0;
  if (roomViews[pic].id == EP_B12 && roomViews[pic].base == HUD_EXIT_PANEL &&
      roomLayers[layer].obj == HUD_LID) {
    for (int j = layerStart(pic); j >= 0; j = nextLayer[j])
      if (world.layers[j] && (roomLayers[j].obj == HUD_OPEN234 ||
                             roomLayers[j].obj == HUD_OPEN567))
        return 0;
  }
  return 1;
}
