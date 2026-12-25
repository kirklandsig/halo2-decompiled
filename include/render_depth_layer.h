/* Sets up the depth range that a view is drawn in. */

#ifndef RENDER_DEPTH_LAYER_H
#define RENDER_DEPTH_LAYER_H

struct s_render_depth_layer;

/* Starts a layer with an empty transparent queue and always returns true. */
bool __fastcall depth_range_apply_parameters(s_render_depth_layer const *parameters);

#endif
