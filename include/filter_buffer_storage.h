/* The settings of the full screen passes that draw the screen transition. screen_transition_render fills them
   in each frame and the passes in fullscreen_passes.cpp read them. */

#ifndef FILTER_BUFFER_STORAGE_H
#define FILTER_BUFFER_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* The passes draw nothing while neither blur nor distortion is enabled. The target indices are numbers of
   render targets: the transition is drawn into the primary one, the alternate one takes the distortion and a
   copy for the blur, and output_target_index is the one that the present pass draws to. zoom_strength scales
   zoom_step_x and zoom_step_y; 0 means no zoom. progress goes from 0 to 1. */
struct s_filter_buffer_state
{
    byte is_blur_enabled;
    byte is_distortion_enabled;
    byte pad_02[2];
    color3f color;
    real blend_red;
    real blend_green;
    real blend_blue;
    real zoom_step_x;
    real zoom_step_y;
    real distortion_scale_x;
    real distortion_scale_y;
    real final_fade;
    real initial_fade;
    long primary_target_index;
    long alternate_target_index;
    real zoom_strength;
    byte field_40;
    byte uses_warp_coordinates;
    byte pad_42[2];
    long output_target_index;
    real progress;
};

struct s_filter_buffer_storage
{
    union
    {
        byte data[0x4c];
        s_filter_buffer_state state;
    };
};

extern s_filter_buffer_storage g_filter_buffer_storage;
typedef char assert_filter_buffer_offset_0[(offsetof(s_filter_buffer_storage, data) == 0x0) ? 1 : -1];

typedef char assert_filter_buffer_size[(sizeof(s_filter_buffer_storage) == 0x4c) ? 1 : -1];

#endif
