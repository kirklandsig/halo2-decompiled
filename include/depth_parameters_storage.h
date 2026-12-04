#ifndef DEPTH_PARAMETERS_STORAGE_H
#define DEPTH_PARAMETERS_STORAGE_H

#include "unknown_11c920.h"

struct s_depth_parameters_13450
{
    long identifier, mode;
    real distance;
};

extern s_depth_parameters_13450 g_depth_parameters_storage;
#define g_4850c4 (g_depth_parameters_storage)
#define g_4850c8 (g_depth_parameters_storage.mode)

typedef char assert_depth_parameters_size[(sizeof(s_depth_parameters_13450) == 12) ? 1 : -1];

/* stores a depth-buffer value, clamped to the buffer's range (0x13450 and 0x12a50). Retail treats the two plane
   globals as globals whose address is taken: it keeps the far plane's store ahead of the mode read and loads both
   planes ahead of the device's stores in the inlined depth-clip call, which this helper's pointer gives. */
static inline void depth_value_store(real *value, real depth)
{
    if (depth < 0.0f) depth = 0.0f;
    else if (depth > 16777215.0f) depth = 16777215.0f;
    *value = depth;
}

#endif
