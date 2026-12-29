/* s_timed_effect_globals holds the screen effects that scripts and cutscenes change: fades, depth blur, colors,
   a bitmap, clip distances and gamma. Only some of them reach the screen. The renderer uses the depth blur, the
   fade from a saved picture of the screen, the clip distances and gamma.
   Scripts also set the channel scales, the blend, the bitmap and the two custom colors, but nothing reads these.
   The 32 script values are read only to start their next change.
   No code gives settings to the single view fade, the paired fades or the color transition. timed_effect_update
   still works them out, and nothing else reads the results.
   s_render_frame_parameters describes the frame that is being drawn. Its
   mode (e_frame_mode) says what kind of frame it is, and its time is the clock that decides how much of each
   effect shows. */

#ifndef TIMED_EFFECT_H
#define TIMED_EFFECT_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum { k_timed_effect_value_count = 32 };

/* The two ends of a change to one of these values, in values and times of s_timed_effect_globals. */
enum
{
	_timed_effect_value_start = 0,
	_timed_effect_value_end = 1
};

/* What a frame shows. The game sets only modes 1 through 3. Modes 4 through 7 disable stippling,
   which uses patterns of pixels to represent opacity. They also disable visibility test reads.
   Modes 5 through 7 also skip depth blur and scenario screen effects. */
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

/* The game state keeps current values first, then the settings from is_enabled on.
   All start and end times are seconds on the frame clock. The scripts use s_timed_effect_view
   in hs_game_evaluators.cpp to clear the current values together and access switches as bools. */
struct s_timed_effect_globals
{
	enum
	{
		k_timed_effect_color_count = 4,
		k_rgb_component_count = 3,
		k_timed_effect_channel_count = 4,
		k_timed_effect_endpoint_count = 2
	};

	/* Both words clear when the single view fades out or the screen splits.
	   What they control is unknown. */
	word unknown_single_view_word_0;
	word unknown_single_view_word_1;
	real single_view_strength;
	byte unknown08[8];
	real primary_fade_strength;
	real secondary_fade_strength;
	point3f tint_color; /* timed_effect_update replaces black with green */
	byte unknown24[0x18];
	byte is_depth_blur_active;
	real depth_split_distance; /* distance from the camera separating near and far blur */
	real near_blur_strength;
	real far_blur_strength;
	real color_parameter;
	real color_scales[k_timed_effect_color_count];
	real scaled_colors[k_timed_effect_color_count][k_rgb_component_count];
	/* Each update copies first_unblended_value through fourth_unblended_value here in order. */
	real current_first_unblended_value;
	real current_second_unblended_value;
	real current_third_unblended_value;
	real current_fourth_unblended_value;

	byte is_capture_requested; /* set on the first active frame of a saved-screen fade */
	byte unknowna1[3];
	real fade_strength; /* fraction of the fade time remaining, from 1 to 0 */
	real current_fade_exponent; /* The renderer raises a positive fraction to this power for opacity.
	                                 It uses zero for a negative exponent. A zero fraction gives zero opacity. */

	byte is_enabled;
	bool is_initialized; /* hs_effect_begin clears the current values on first use or on request */
	byte unknownae[2];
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

	real requested_focus_distance; /* clamped to zero or above */
	real initial_near_blur;
	real target_near_blur;
	real near_blur_start_time;
	real near_blur_end_time;
	real initial_far_blur;
	real target_far_blur;
	real far_blur_start_time;
	real far_blur_end_time;

	/* A zero-length color transition keeps the initial parameter and all four initial scales. */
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
	real base_colors[k_timed_effect_color_count][k_rgb_component_count];
	byte uses_base_color[k_timed_effect_color_count]; /* otherwise all three components equal the scale */
	/* These four settings bypass the color transition. Their purpose is unknown. Nothing sets them, and
	   timed_effect_update only copies them. */
	real first_unblended_value;
	real second_unblended_value;
	real third_unblended_value;
	real fourth_unblended_value;

	byte fade_start_pending; /* a script requested a fade. The first update with positive fade strength
	                           clears this flag and sets is_capture_requested for the renderer. */
	byte unknown171[3];
	real fade_exponent;
	real fade_start_time;
	real fade_end_time;
	real channel_scales[k_timed_effect_channel_count]; /* script multipliers, initially 1 */
	/* Only positive distances override the camera limits. */
	real near_clip_distance;
	real far_clip_distance;

	bool blend_requested;
	byte unknown199[3];
	real initial_blend_value;
	real target_blend_value;
	real blend_start_time;
	real blend_end_time;
	byte bitmap_enabled;
	byte unknown1ad[3];
	dword bitmap_tag_index;
	bool custom_colors_enabled; /* disabling the colors leaves both stored */
	byte unknown1b5[3];
	color4f first_color;
	color4f second_color;
	byte unknown1d8[0x1f8 - 0x1d8];

	/* For each script index, timed_effect_get_value interpolates between the two values over the
	   interval in times and clamps the result to the range 0 to 1. */
	real values[k_timed_effect_value_count][k_timed_effect_endpoint_count];
	real times[k_timed_effect_value_count][k_timed_effect_endpoint_count];
	real screen_gamma; /* scripts clamp to 0 through 5. After fog adjustment, gamma below 0.1 becomes 1. */
};

CHECK_OFFSET(s_timed_effect_globals, is_initialized, 0xad);
CHECK_OFFSET(s_timed_effect_globals, blend_requested, 0x198);
CHECK_OFFSET(s_timed_effect_globals, bitmap_enabled, 0x1ac);
CHECK_OFFSET(s_timed_effect_globals, custom_colors_enabled, 0x1b4);
CHECK_OFFSET(s_timed_effect_globals, first_color, 0x1b8);
CHECK_OFFSET(s_timed_effect_globals, second_color, 0x1c8);
CHECK_OFFSET(s_timed_effect_globals, screen_gamma, 0x3f8);
CHECK_SIZE(s_timed_effect_globals, 0x3fc);

/* frame_apply_parameters copies these for the renderer. Only game views supply the render time. */
struct s_render_frame_parameters
{
	long mode;  /* e_frame_mode */
	dword identifier;
	double time; /* seconds */
	dword unknown10;
	dword unknown14;
};

CHECK_SIZE(s_render_frame_parameters, 0x18);

extern s_render_frame_parameters g_frame_parameters;
extern s_timed_effect_globals *g_timed_effect_globals;
extern long g_render_player_view_count;

#endif
