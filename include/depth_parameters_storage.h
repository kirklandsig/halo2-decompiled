/* The depth range that a layer of a view is drawn in, and the current one. */

#ifndef DEPTH_PARAMETERS_STORAGE_H
#define DEPTH_PARAMETERS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

/* The part of the depth range that a view is drawn in. Depth of field draws the far part and the near part one
   after the other. */
enum e_depth_layer_mode
{
	_depth_layer_none = 0,
	_depth_layer_far = 1,
	_depth_layer_near = 2,  /* into _render_target_screen_copy */
};

struct s_render_depth_layer
{
	long identifier, mode;
	real distance;  /* where the far part and the near part meet */
};

extern s_render_depth_layer g_render_current_depth_layer;

CHECK_LAYOUT(offsetof(s_render_depth_layer, mode) == 4 &&
    offsetof(s_render_depth_layer, distance) == 8 &&
    sizeof(s_render_depth_layer) == 12);

/* The largest value of the 24-bit depth buffer, the farthest from the viewer */
#define k_maximum_depth 16777215.0f

/* Stores a depth, clamped to the range of the depth buffer. It takes a pointer to match the original's code. */
static inline void depth_value_store(real *value, real depth)
{
    if (depth < 0.0f) depth = 0.0f;
    else if (depth > k_maximum_depth) depth = k_maximum_depth;
    *value = depth;
}

#endif
