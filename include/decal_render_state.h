/* Decal layers control how a mark blends with the surface underneath. */

#ifndef DECAL_RENDER_STATE_H
#define DECAL_RENDER_STATE_H

/* Prepares the graphics device to draw one decal layer. Resets the cached bitmap and color
   and selects the layer's blend and depth tests. layer is an e_decal_layer from decal_records.h.
   The test layer draws solid red without testing depth. */
void __stdcall decal_layer_set_render_state(long layer);

#endif
