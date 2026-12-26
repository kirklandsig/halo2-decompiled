/* Decal layers control how a mark blends with the surface underneath. */

#ifndef DECAL_RENDER_STATE_H
#define DECAL_RENDER_STATE_H

/* layer is an e_decal_layer from decal_records.h. Resets the cached bitmap and color and selects
   the layer's blend and depth tests. The test layer draws solid red without testing depth. */
void __stdcall decal_layer_set_render_state(long layer);

#endif
