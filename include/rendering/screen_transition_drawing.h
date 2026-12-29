/* A screen transition blends the new picture with a blurred, zoomed copy of earlier frames. */

#ifndef SCREEN_TRANSITION_DRAWING_H
#define SCREEN_TRANSITION_DRAWING_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

/* screen_transition_render sets up each pass. The primary target holds the transition, the alternate
   holds distortion or a copy for the blur, and the output is the destination of the current pass.
   The passes skip drawing when both blur and distortion are off. */
struct s_screen_transition_drawing_state
{
	byte is_blur_enabled;
	byte is_distortion_enabled;
	byte pad_02[2];
	color3f color; /* Tints the frame buffer as it is added to the primary target. */
	union
	{
		struct
		{
			real blend_red;
			real blend_green;
			real blend_blue;
		};
		color3f blend; /* Fraction of each color channel retained from the primary target. */
	};
	real zoom_step_x;
	real zoom_step_y;
	real distortion_scale_x;
	real distortion_scale_y;
	/* The renderer clamps one minus each fade to [0, 1] before setting the shader constants.
	   Only the moving rings show the effect of these fades.
	   The result for final_fade dims the rings near the end. The result for initial_fade adds blue,
	   strongest halfway through the transition. */
	real final_fade;
	real initial_fade;
	union
	{
		long primary_target_index;
		short primary_target;
	};
	union
	{
		long alternate_target_index;
		short alternate_target;
	};
	real zoom_strength;  /* multiplies both zoom steps, 0 for no zoom */
	byte is_blur_pass;  /* Set only for the last draw back into the primary target. */
	byte uses_warp_coordinates;
	byte pad_42[2];
	union
	{
		long output_target_index;
		short output_target;
	};
	real progress;  /* smoothed transition fraction from 0 to 1 */
};

CHECK_SIZE(s_screen_transition_drawing_state, 0x4c);
CHECK_OFFSET(s_screen_transition_drawing_state, is_blur_enabled, 0x0);
CHECK_OFFSET(s_screen_transition_drawing_state, is_distortion_enabled, 0x1);
CHECK_OFFSET(s_screen_transition_drawing_state, color, 0x4);
CHECK_OFFSET(s_screen_transition_drawing_state, blend, 0x10);
CHECK_OFFSET(s_screen_transition_drawing_state, blend_red, 0x10);
CHECK_OFFSET(s_screen_transition_drawing_state, blend_green, 0x14);
CHECK_OFFSET(s_screen_transition_drawing_state, blend_blue, 0x18);
CHECK_OFFSET(s_screen_transition_drawing_state, zoom_step_x, 0x1c);
CHECK_OFFSET(s_screen_transition_drawing_state, zoom_step_y, 0x20);
CHECK_OFFSET(s_screen_transition_drawing_state, distortion_scale_x, 0x24);
CHECK_OFFSET(s_screen_transition_drawing_state, distortion_scale_y, 0x28);
CHECK_OFFSET(s_screen_transition_drawing_state, final_fade, 0x2c);
CHECK_OFFSET(s_screen_transition_drawing_state, initial_fade, 0x30);
CHECK_OFFSET(s_screen_transition_drawing_state, primary_target, 0x34);
CHECK_OFFSET(s_screen_transition_drawing_state, primary_target_index, 0x34);
CHECK_OFFSET(s_screen_transition_drawing_state, alternate_target, 0x38);
CHECK_OFFSET(s_screen_transition_drawing_state, alternate_target_index, 0x38);
CHECK_OFFSET(s_screen_transition_drawing_state, zoom_strength, 0x3c);
CHECK_OFFSET(s_screen_transition_drawing_state, is_blur_pass, 0x40);
CHECK_OFFSET(s_screen_transition_drawing_state, uses_warp_coordinates, 0x41);
CHECK_OFFSET(s_screen_transition_drawing_state, output_target, 0x44);
CHECK_OFFSET(s_screen_transition_drawing_state, output_target_index, 0x44);
CHECK_OFFSET(s_screen_transition_drawing_state, progress, 0x48);

/* The renderer clears the whole buffer through data when it resets the screen filters. */
struct s_screen_transition_drawing
{
	union
	{
		byte data[sizeof(s_screen_transition_drawing_state)];
		s_screen_transition_drawing_state state;
	};
};

CHECK_OFFSET(s_screen_transition_drawing, data, 0x0);
CHECK_OFFSET(s_screen_transition_drawing, state, 0x0);
CHECK_SIZE(s_screen_transition_drawing, 0x4c);

extern s_screen_transition_drawing g_screen_transition_drawing;

#endif
