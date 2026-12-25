// @flags /O2 /Ob1 /Gr /arch:SSE
// The screen effects that scripts and cutscenes start: fades, a blur of the near and far parts of the view,
// color changes and a fade from a saved picture of the screen. Most move from one value to another over time.
#include "base_definitions.h"
#include <string.h>
#include "crc.h"
#include "game_state_memory.h"
#include "globals.h"
#include "real_math_types.h"
#include "timed_effect.h"
#include "render_targets.h"
#include "timed_effects.h"

s_timed_effect_globals *g_timed_effect_globals;
long g_render_player_view_count;
point3f *g_color_rgb_black = (point3f *)&g_color_opaque_black.red;
point3f *g_color_rgb_green = (point3f *)&g_color_opaque_green.red;

// Allocates the timed effect state in the game state, clears it and sets the channel scales and gamma to 1.
// @retail 0x1fbb0
void timed_effect_initialize(void)
{
	long size = sizeof(s_timed_effect_globals);
	byte *result = game_state_globals.base_address + game_state_globals.cpu_allocation_size;
	s_timed_effect_globals *globals;

	game_state_globals.cpu_allocation_size += size;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, sizeof(size));

	globals = (s_timed_effect_globals *)result;
	g_timed_effect_globals = globals;
	if (globals)
	{
		memset(globals, 0, sizeof(s_timed_effect_globals));
		globals->channel_scales[0] = 1.0f;
		globals->channel_scales[1] = 1.0f;
		globals->channel_scales[2] = 1.0f;
		globals->channel_scales[3] = 1.0f;
		globals->screen_gamma = 1.0f;
	}
}

// Starts the depth blur. a is the distance that parts the near layer from the far one, at least 0. The near
// blur goes from b to c in d seconds, the far blur from e to f in g seconds. A negative time leaves that blur
// as it is.
// @retail 0x1fc30
void timed_effect_start_depth_blur(real a, real b, real c, real d, real e, real f, real g)
{
	s_timed_effect_globals *globals = g_timed_effect_globals;

	if (globals)
	{
		globals->requested_focus_distance = (a < 0.0f) ? 0.0f : a;
		if (d >= 0.0f)
		{
			real time = (real)g_frame_parameters.time;

			globals->near_blur_start_time = time;
			globals->initial_near_blur = b;
			globals->target_near_blur = c;
			globals->near_blur_end_time = time + d;
		}
		if (g >= 0.0f)
		{
			real time = (real)g_frame_parameters.time;

			globals->far_blur_start_time = time;
			globals->initial_far_blur = e;
			globals->target_far_blur = f;
			globals->far_blur_end_time = time + g;
		}
	}
}

// Clears all timed effects and lets the screen copy they use (render target 18) be released.
// @retail 0x1fcd0
void timed_effect_reset(void)
{
	if (g_timed_effect_globals)
	{
		memset(g_timed_effect_globals, 0, sizeof(s_timed_effect_globals));
		if (g_render_targets[18].data)
		{
			if (!g_render_targets[18].is_pending_release)
				g_render_targets[18].is_pending_release = 1;
		}
	}
}

// Clears the request to copy the screen for a fade, once the copy is made.
// @retail 0x1fd00
void timed_effect_finish_screen_capture(void)
{
	if (g_timed_effect_globals)
		g_timed_effect_globals->is_capture_requested = 0;
}

// Sets the bitmap of the effect and turns it on. A tag that is not of type 2 or holds no bitmaps is ignored.
// @retail 0x204b0
void timed_effect_set_bitmap(long tag_index)
{
	if (g_timed_effect_globals && tag_index != NONE)
	{
		byte *tag = (byte *)g_tag_instances[tag_index & 0xffff].data;

		if (*(short *)tag == 2 && *(long *)(tag + 0x44) > 0)
		{
			g_timed_effect_globals->bitmap_enabled = 1;
			g_timed_effect_globals->bitmap_tag_index = tag_index;
		}
	}
}

#ifndef PIN
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#endif

PRIVATE inline void timed_effect_interpolate(real a, real b, real t, real *result)
{
    *result = (1.0f - t) * a + b * t;
}

PRIVATE inline void timed_effect_interpolate_clamped(real a, real b, real t, real *result)
{
    *result = PIN((1.0f - t) * a + t * b, 0.0f, 1.0f);
}

// Replaces black with green.
PRIVATE inline void timed_effect_point_fallback(point3f *point)
{
    if (memcmp(point, g_color_rgb_black, sizeof(point3f)) == 0)
        *point = *g_color_rgb_green;
}

// Updates fades, blur and colors for this frame and returns the state, or the argument if effects are off.
// Multiple player views suppress the single view effect. Blur clears when no initial or target strength
// is positive, or when both transitions have ended with zero targets.
// @retail 0x1fd20
s_timed_effect_globals *timed_effect_update(s_timed_effect_globals *result)
{
    s_timed_effect_globals *globals = g_timed_effect_globals;

    if (globals && globals->is_enabled)
    {
        real fraction0 = globals->single_view_end_time != globals->single_view_start_time
            ? (real)PIN((g_frame_parameters.time - globals->single_view_start_time) / (globals->single_view_end_time - globals->single_view_start_time), 0.0, 1.0)
            : 1.0f;
        real fraction1 = globals->paired_fade_end_time != globals->paired_fade_start_time
            ? (real)PIN((g_frame_parameters.time - globals->paired_fade_start_time) / (globals->paired_fade_end_time - globals->paired_fade_start_time), 0.0, 1.0)
            : 1.0f;

        real &output_04 = globals->single_view_strength;
        timed_effect_interpolate(globals->initial_single_view_strength, globals->target_single_view_strength, fraction0, &output_04);
        real &output_10 = globals->primary_fade_strength;
        timed_effect_interpolate_clamped(globals->initial_primary_strength, globals->target_primary_strength, fraction1, &output_10);
        real &output_14 = globals->secondary_fade_strength;
        timed_effect_interpolate_clamped(globals->initial_secondary_strength, globals->target_secondary_strength, fraction1, &output_14);

        timed_effect_point_fallback(&globals->tint_color);

        bool faded = globals->single_view_strength <= 0.0001f;
        if (g_render_player_view_count > 1 || faded)
        {
            globals->single_view_strength = 0.0f;
            globals->unknown02 = 0;
            globals->unknown00 = 0;
        }

        if (globals->primary_fade_strength <= 0.0001f && globals->secondary_fade_strength <= 0.0001f && fraction1 >= 1.0f)
        {
            globals->primary_fade_strength = 0.0f;
            globals->secondary_fade_strength = 0.0f;
        }

        bool finished = false;
        if (globals->initial_near_blur > 0.0f || globals->target_near_blur > 0.0f || globals->initial_far_blur > 0.0f || globals->target_far_blur > 0.0f)
        {
            real fraction2 = 1.0f;
            real fraction3 = 1.0f;
            if (globals->near_blur_end_time != globals->near_blur_start_time)
                fraction2 = (real)PIN((g_frame_parameters.time - globals->near_blur_start_time) / (globals->near_blur_end_time - globals->near_blur_start_time), 0.0, 1.0);
            if (globals->far_blur_end_time != globals->far_blur_start_time)
                fraction3 = (real)PIN((g_frame_parameters.time - globals->far_blur_start_time) / (globals->far_blur_end_time - globals->far_blur_start_time), 0.0, 1.0);

            real near_blur = (1.0f - fraction2) * globals->initial_near_blur + globals->target_near_blur * fraction2;
            real far_blur = (1.0f - fraction3) * globals->initial_far_blur + globals->target_far_blur * fraction3;
            if (near_blur > 0.0f || far_blur > 0.0f)
            {
                globals->is_depth_blur_active = 1;
                globals->depth_split_distance = globals->requested_focus_distance;
                globals->near_blur_strength = near_blur;
                globals->far_blur_strength = far_blur;
            }
        }
        else
        {
            finished = true;
        }

        if ((globals->target_near_blur == 0.0f && globals->target_far_blur == 0.0f && globals->near_blur_end_time <= g_frame_parameters.time && globals->far_blur_end_time <= g_frame_parameters.time) || finished)
        {
            globals->is_depth_blur_active = 0;
            globals->depth_split_distance = 0.0f;
            globals->near_blur_strength = 0.0f;
            globals->far_blur_strength = 0.0f;
            globals->requested_focus_distance = 0.0f;
            globals->initial_near_blur = 0.0f;
            globals->target_near_blur = 0.0f;
            globals->near_blur_start_time = 0.0f;
            globals->near_blur_end_time = 0.0f;
            globals->initial_far_blur = 0.0f;
            globals->target_far_blur = 0.0f;
            globals->far_blur_start_time = 0.0f;
            globals->far_blur_end_time = 0.0f;
        }

        // A zero-length color transition keeps the initial values.
        real fraction4 = 0.0f;
        if (globals->color_transition_end_time != globals->color_transition_start_time)
            fraction4 = (real)PIN((g_frame_parameters.time - globals->color_transition_start_time) / (globals->color_transition_end_time - globals->color_transition_start_time), 0.0, 1.0);
        real &output_4c = globals->color_parameter;
        timed_effect_interpolate(globals->initial_color_parameter, globals->target_color_parameter, fraction4, &output_4c);
        real &output_50_0 = globals->color_scales[0];
        timed_effect_interpolate(globals->initial_first_color_scale, globals->target_first_color_scale, fraction4, &output_50_0);
        real &output_50_1 = globals->color_scales[1];
        timed_effect_interpolate(globals->initial_second_color_scale, globals->target_second_color_scale, fraction4, &output_50_1);
        real &output_50_2 = globals->color_scales[2];
        timed_effect_interpolate(globals->initial_third_color_scale, globals->target_third_color_scale, fraction4, &output_50_2);
        real &output_50_3 = globals->color_scales[3];
        timed_effect_interpolate(globals->initial_fourth_color_scale, globals->target_fourth_color_scale, fraction4, &output_50_3);

        for (long i = 0; i < 4; i++)
        {
            real value = globals->color_scales[i];
            if (globals->uses_base_color[i])
            {
                globals->scaled_colors[i][0] = globals->base_colors[i][0] * value;
                globals->scaled_colors[i][1] = globals->base_colors[i][1] * value;
                globals->scaled_colors[i][2] = globals->base_colors[i][2] * value;
            }
            else
            {
                globals->scaled_colors[i][0] = value;
                globals->scaled_colors[i][1] = value;
                globals->scaled_colors[i][2] = value;
            }
        }

        globals->unknown90 = globals->unknown160;
        globals->unknown94 = globals->unknown164;
        globals->unknown98 = globals->unknown168;
        globals->unknown9c = globals->unknown16c;

        real fraction5 = 0.0f;
        if (globals->fade_end_time != globals->fade_start_time)
        {
            real elapsed = (real)PIN((g_frame_parameters.time - globals->fade_start_time) / (globals->fade_end_time - globals->fade_start_time), 0.0, 1.0);
            fraction5 = PIN(1.0f - elapsed, 0.0f, 1.0f);
            if (fraction5 > 0.0f && globals->fade_start_pending)
            {
                globals->is_capture_requested = 1;
                globals->fade_start_pending = 0;
            }
        }
        globals->fade_strength = fraction5;
        globals->current_fade_exponent = globals->fade_exponent;
        result = globals;
    }
    return result;
}
