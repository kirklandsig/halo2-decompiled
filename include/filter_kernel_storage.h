/* The settings of the full screen passes that draw the layered fog. layered_fog_update fills them in each
   frame and the passes in fullscreen_passes.cpp read them. */

#ifndef FILTER_KERNEL_STORAGE_H
#define FILTER_KERNEL_STORAGE_H
#include <stddef.h>
#include "base_definitions.h"

/* Rows 1 to 4 are the four fog sheets: the bitmap's index (as a long), a fraction, four weights and eight
   texture coordinates. The fog leaves row 0 alone. scale is the size of the target relative to the screen,
   aspect stretches the sheets, and multiplier scales their weights. */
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
