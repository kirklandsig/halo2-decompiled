/* The state that the graphics device draws decals with. */

#ifndef DECAL_RENDER_STATE_H
#define DECAL_RENDER_STATE_H

/* Sets the texture, depth, blend and shader states that the decals of one layer (e_decal_layer) are drawn with. */
void __stdcall decal_layer_set_render_state(long layer);

#endif
