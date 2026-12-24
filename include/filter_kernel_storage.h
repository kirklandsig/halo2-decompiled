/* The settings of the full screen passes that draw the layered fog. layered_fog_update fills them in each
   frame and the passes in fullscreen_passes.cpp read them. */

#ifndef FILTER_KERNEL_STORAGE_H
#define FILTER_KERNEL_STORAGE_H
#include <stddef.h>
#include "base_definitions.h"

/* Rows 1 to 4 hold one fog sheet each. Row 0 is unused. Each row starts with a bitmap index stored
   as a long, an animation fraction, three blend weights and the sheet's relative depth from 0 to 1.
   The last eight values map screen positions to texture coordinates. scale adjusts for target size,
   aspect stretches the sheets and multiplier scales the blend weights. */
struct s_filter_kernel_storage
{
    real rows[5][14];
    long render_target_index;
    real scale;
    real aspect;
    real multiplier;
    bool cuts_sheets_separately;
};

extern s_filter_kernel_storage g_filter_kernel_storage;
typedef char assert_filter_kernel_offset_118[(offsetof(s_filter_kernel_storage, render_target_index) == 0x118) ? 1 : -1];
typedef char assert_filter_kernel_offset_128[(offsetof(s_filter_kernel_storage, cuts_sheets_separately) == 0x128) ? 1 : -1];
typedef char assert_filter_kernel_size[(sizeof(s_filter_kernel_storage) == 0x12c) ? 1 : -1];
#endif
