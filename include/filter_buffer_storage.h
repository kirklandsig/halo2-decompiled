/* The settings of the full screen passes that draw the screen transition. screen_transition_render fills them
   in each frame and the passes in fullscreen_passes.cpp read them. */

#ifndef FILTER_BUFFER_STORAGE_H
#define FILTER_BUFFER_STORAGE_H

#include "layout_checks.h"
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
    union
    {
        struct { real blend_red, blend_green, blend_blue; };
        color3f blend;
    };
    real zoom_step_x;
    real zoom_step_y;
    real distortion_scale_x;
    real distortion_scale_y;
    real final_fade;
    real initial_fade;
    union { long primary_target_index; short primary_target; };
    union { long alternate_target_index; short alternate_target; };
    real zoom_strength;
    byte field_40;
    byte uses_warp_coordinates;
    byte pad_42[2];
    union { long output_target_index; short output_target; };
    real progress;
};

CHECK_SIZE(s_filter_buffer_state, 0x4c);
CHECK_OFFSET(s_filter_buffer_state, is_blur_enabled, 0x0);
CHECK_OFFSET(s_filter_buffer_state, is_distortion_enabled, 0x1);
CHECK_OFFSET(s_filter_buffer_state, color, 0x4);
CHECK_OFFSET(s_filter_buffer_state, blend, 0x10);
CHECK_OFFSET(s_filter_buffer_state, blend_red, 0x10);
CHECK_OFFSET(s_filter_buffer_state, blend_green, 0x14);
CHECK_OFFSET(s_filter_buffer_state, blend_blue, 0x18);
CHECK_OFFSET(s_filter_buffer_state, zoom_step_x, 0x1c);
CHECK_OFFSET(s_filter_buffer_state, zoom_step_y, 0x20);
CHECK_OFFSET(s_filter_buffer_state, distortion_scale_x, 0x24);
CHECK_OFFSET(s_filter_buffer_state, distortion_scale_y, 0x28);
CHECK_OFFSET(s_filter_buffer_state, final_fade, 0x2c);
CHECK_OFFSET(s_filter_buffer_state, initial_fade, 0x30);
CHECK_OFFSET(s_filter_buffer_state, primary_target, 0x34);
CHECK_OFFSET(s_filter_buffer_state, primary_target_index, 0x34);
CHECK_OFFSET(s_filter_buffer_state, alternate_target, 0x38);
CHECK_OFFSET(s_filter_buffer_state, alternate_target_index, 0x38);
CHECK_OFFSET(s_filter_buffer_state, zoom_strength, 0x3c);
CHECK_OFFSET(s_filter_buffer_state, field_40, 0x40);
CHECK_OFFSET(s_filter_buffer_state, uses_warp_coordinates, 0x41);
CHECK_OFFSET(s_filter_buffer_state, output_target, 0x44);
CHECK_OFFSET(s_filter_buffer_state, output_target_index, 0x44);
CHECK_OFFSET(s_filter_buffer_state, progress, 0x48);

struct s_filter_buffer_storage
{
    union
    {
        byte data[0x4c];
        s_filter_buffer_state state;
    };
};

extern s_filter_buffer_storage g_filter_buffer_storage;
CHECK_OFFSET(s_filter_buffer_storage, data, 0x0);
CHECK_OFFSET(s_filter_buffer_storage, state, 0x0);

CHECK_SIZE(s_filter_buffer_storage, 0x4c);

#endif
