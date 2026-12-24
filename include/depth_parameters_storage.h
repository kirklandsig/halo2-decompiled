#ifndef DEPTH_PARAMETERS_STORAGE_H
#define DEPTH_PARAMETERS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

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

/* stores a depth-buffer value, clamped to the buffer's range (depth_range_apply_parameters and
   frame_apply_parameters). Retail treats the two plane globals as globals whose address is taken: it keeps the
   far plane's store ahead of the mode read and loads both planes ahead of the device's stores in the inlined
   depth-clip call, which this helper's pointer gives. */
static inline void depth_value_store(real *value, real depth)
{
    if (depth < 0.0f) depth = 0.0f;
    else if (depth > 16777215.0f) depth = 16777215.0f;
    *value = depth;
}

#endif
