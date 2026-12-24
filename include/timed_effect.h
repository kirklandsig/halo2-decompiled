/* TIMED_EFFECT.H: the timed effect globals (g_timed_effect_globals; timed_effects.cpp,
   render_filters_and_visibility.cpp) */

#ifndef TIMED_EFFECT_H
#define TIMED_EFFECT_H

#include "base_definitions.h"
#include "real_math_types.h"

/* a timed effect state: each timed value has a start time and an end time
   (in seconds against the global time g_frame_parameters.time) */
struct s_timed_effect_globals
{
	word unknown00;
	word unknown02;
	real single_view_strength;
	byte unknown08[8];
	real primary_fade_strength;
	real secondary_fade_strength;
	point3f tint_color;
	byte unknown24[0x18];
	byte is_depth_blur_active;
	real depth_split_distance;
	real near_blur_strength;
	real far_blur_strength;
	real unknown4c;
	real color_scales[4];
	real scaled_colors[4][3];
	real unknown90;
	real unknown94;
	real unknown98;
	real unknown9c;
	byte is_capture_requested;
	byte unknowna1[3];
	real fade_strength;
	real current_fade_exponent;
	byte is_enabled;
	byte unknownad[3];
	real initial_single_view_strength;
	real target_single_view_strength;
	real single_view_start_time;
	real single_view_end_time;
	real initial_primary_strength;
	real target_primary_strength;
	real initial_secondary_strength;
	real target_secondary_strength;
	real paired_fade_start_time;
	real paired_fade_end_time;
	real requested_focus_distance;
	real initial_near_blur;
	real target_near_blur;
	real near_blur_start_time;
	real near_blur_end_time;
	real initial_far_blur;
	real target_far_blur;
	real far_blur_start_time;
	real far_blur_end_time;
	real initial_color_parameter;
	real unknown100;
	real initial_first_color_scale;
	real target_first_color_scale;
	real initial_second_color_scale;
	real target_second_color_scale;
	real initial_third_color_scale;
	real target_third_color_scale;
	real initial_fourth_color_scale;
	real target_fourth_color_scale;
	real color_transition_start_time;
	real color_transition_end_time;
	real base_colors[4][3];
	byte uses_base_color[4];
	real unknown160;
	real unknown164;
	real unknown168;
	real unknown16c;
	byte fade_start_pending;
	byte unknown171[3];
	real fade_exponent;
	real fade_start_time;
	real fade_end_time;
	real channel_scales[4];
	real near_clip_distance;
	real far_clip_distance;
	byte unknown198[0x1ac - 0x198];
	byte bitmap_enabled;
	byte unknown1ad[3];
	dword bitmap_tag_index;
	byte unknown1b4[0x1f8 - 0x1b4];
	real values[32][2];	/* the timed values (020560) */
	real times[32][2];	/* their start and end times */
	real screen_gamma;
};

/* the per-frame parameter block frame_apply_parameters copies in one piece (0x485898..0x4858b0) */
struct s_render_frame_parameters
{
    long mode;
    dword identifier;
    double time;
    dword unknown10, unknown14;
};

typedef char assert_frame_parameters_size[(sizeof(s_render_frame_parameters) == 0x18) ? 1 : -1];

extern s_render_frame_parameters g_frame_parameters;

extern s_timed_effect_globals *g_timed_effect_globals;
extern long g_render_player_view_count;

#endif
