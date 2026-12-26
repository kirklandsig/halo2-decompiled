/* Depth of field splits the view into near and far layers. Each layer uses part of the depth buffer. */

#ifndef DEPTH_PARAMETERS_STORAGE_H
#define DEPTH_PARAMETERS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

/* The far end of the 24-bit depth buffer. */
#define k_maximum_depth 16777215.0f

/* Depth of field draws the far layer first, then the near layer. */
enum e_depth_layer_mode
{
	_depth_layer_none = 0,
	_depth_layer_far = 1,
	_depth_layer_near = 2,  /* into _render_target_screen_copy */
};

/* The renderer starts each layer with a new identifier and saves these settings for the draw passes. */
struct s_render_depth_layer
{
	long identifier;
	long mode;  /* e_depth_layer_mode */
	real distance;  /* split distance from the camera in world units, ignored for _depth_layer_none */
};

CHECK_LAYOUT(offsetof(s_render_depth_layer, mode) == 4 &&
	offsetof(s_render_depth_layer, distance) == 8 &&
	sizeof(s_render_depth_layer) == 12);

extern s_render_depth_layer g_render_current_depth_layer;

/* Stores a depth, clamped to the range of the depth buffer. It takes a pointer to match the original's code. */
static inline void depth_value_store(real *value, real depth)
{
	if (depth < 0.0f)
		depth = 0.0f;
	else if (depth > k_maximum_depth)
		depth = k_maximum_depth;
	*value = depth;
}

#endif
