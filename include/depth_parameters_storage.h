/* The depth range that a layer of a view is drawn in, and the current one. */

#ifndef DEPTH_PARAMETERS_STORAGE_H
#define DEPTH_PARAMETERS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* mode: 0 the whole range, 1 the part beyond the distance, 2 the part before it */
struct s_render_depth_layer
{
    long identifier, mode;
    real distance;
};

extern s_render_depth_layer g_render_current_depth_layer;

typedef char assert_depth_parameters_size[(
    offsetof(s_render_depth_layer, mode) == 4 &&
    offsetof(s_render_depth_layer, distance) == 8 &&
    sizeof(s_render_depth_layer) == 12) ? 1 : -1];

/* Stores a depth, clamped to 0 to 16777215, the range of a 24-bit depth buffer. It takes a pointer to match
   the original's code. */
static inline void depth_value_store(real *value, real depth)
{
    if (depth < 0.0f) depth = 0.0f;
    else if (depth > 16777215.0f) depth = 16777215.0f;
    *value = depth;
}

#endif
