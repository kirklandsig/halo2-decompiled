/* The state of the screen effects that scripts and cutscenes start: fades, depth blur, color changes, a
   bitmap, depth limits and gamma. Also holds the parameters of the frame being drawn, whose time drives the
   effects. */

#ifndef TIMED_EFFECT_H
#define TIMED_EFFECT_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum { k_timed_effect_value_count = 32 };

/* The first part holds the present values, which timed_effect_update works out for each frame. From
   is_enabled on come the settings: most pairs of an initial and a target value have a start and an end
   time, in seconds on the clock of g_frame_parameters.time. A clip distance of 0 leaves the renderer's
   default in place. */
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
	real color_parameter;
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
	real target_color_parameter;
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
	/* For each script index, timed_effect_get_value interpolates between the two values over the
	   interval in times and clamps the result to the range 0 to 1. */
	real values[k_timed_effect_value_count][2];
	real times[k_timed_effect_value_count][2];
	real screen_gamma;
};

/* What a frame shows. Nothing in the program sets the modes from 4 to 7, for which the renderer draws without
   stippling and reads no visibility tests, and from 5 on without screen effects. */
enum e_frame_mode
{
	_frame_mode_interface = 1,
	_frame_mode_callback = 2,  /* what a function draws, such as the scene of a loading screen */
	_frame_mode_game = 3,
	k_first_unused_frame_mode = 4,
	k_first_frame_mode_without_screen_effects = 5,
	_frame_mode_without_lens_flares = 6,
	_frame_mode_without_bloom = 7,
	k_last_unused_frame_mode = 7,
};

/* The parameters of the frame being drawn; frame_apply_parameters copies them in one piece. time is in
   seconds. */
struct s_render_frame_parameters
{
    long mode;  /* e_frame_mode */
    dword identifier;
    double time;
    dword unknown10, unknown14;
};

CHECK_SIZE(s_render_frame_parameters, 0x18);

extern s_render_frame_parameters g_frame_parameters;

extern s_timed_effect_globals *g_timed_effect_globals;
extern long g_render_player_view_count;

#endif
