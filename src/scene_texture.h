#pragma once
// Reuse RGB565 storage without changing its owning descriptor. In citro3d
// C3D_TexInitWithParams sets bit 5 for ETC1. TexBind does not infer this bit
// from fmt. Both fields are needed by the handheld's texture sampler.
static inline C3D_Tex sceneTexture(const C3D_Tex *storage, void *data) {
  C3D_Tex view = *storage;
  view.data = data;
  view.fmt = GPU_ETC1;
  view.param |= GPU_TEXTURE_ETC1_PARAM;
  view.size = view.width * view.height / 2;
  return view;
}
