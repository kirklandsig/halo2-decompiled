// @flags /O2 /Oi /arch:SSE /Gr
/* Maps each gamepad's button hold times, trigger pressures and stick positions to player actions.
   Start with input_apply_layouts. Each local player can choose a layout and invert vertical aim
   for all play or just for flight. */

#include "angles.h"
#include "base_definitions.h"
#include "globals.h"
#include <math.h>
#include <stddef.h>
#include "input_gamepad_mapping.h"
#include "input_gamepad_preferences.h"
#include "gamepad_preferences.h"
#include "player_input_lifecycle.h"

/* The bits of a stick's quadrant in g_input_stick_diagonal_angle_table. */
enum
{
	k_quadrant_negative_x_flag = 1 << 0,
	k_quadrant_negative_y_flag = 1 << 1
};

/* The preferences of each pad, its mapped state and whether it has one. */
#define GAMEPAD_STORAGE ((s_player_gamepad_storage *)g_input_gamepad_globals)

#define k_three_quarter_pi 2.3561945f

/* How the two mixed layouts, _stick_layout_look_sideways_on_left and _stick_layout_look_sideways_on_right,
   weaken the lesser axis of a stick. That axis fades with distance from the diagonal. The left stick
   reaches zero at 35 degrees. The right uses the same slope but cuts off at 10 degrees.
   The angles below are in radians. */
#define k_left_stick_diagonal_angle 0.61086524f
#define k_right_stick_diagonal_angle 0.17453292f
#define k_diagonal_slope 1.6370223f

/* The pressure of a trigger goes from 0 to 255. */
#define k_trigger_step 0.003921569f

/* The signs of x and y select a quadrant's diagonal angle in radians. */
PRIVATE real const g_input_stick_diagonal_angle_table[4] =
{
	k_quarter_pi, k_three_quarter_pi,
	-k_quarter_pi, -k_three_quarter_pi
};

/* Each stick axis spans -1 to 1. */
PRIVATE real const k_stick_limit = 1.0f;

/* The part of an axis that one count of the stick is worth, after dead zone correction
   and before the direction adjustment for diagonal travel. The original has it in memory
   as a finished number, so it is not const: a const value would go into the code. */
PRIVATE real g_input_stick_step = 1.0f / 32767.0f;

PRIVATE __forceinline real input_clamp_stick_axis(real value)
{
	return value < -k_stick_limit ? -k_stick_limit : (value > k_stick_limit ? k_stick_limit : value);
}

/* Turns the buttons and sticks of each connected pad into actions, using the layout for its slot.
   While input is suppressed, all connected pads use the same blank sample. */
// @retail 0x217c40 standard
void input_apply_layouts(void)
{
	long pad_index = 0;
	while (pad_index != NONE)
	{
		s_input_controller_sample *sample = NULL;
		if (g_input_globals.gamepads[(short)pad_index])
			sample = g_input_globals.suppressed ? &g_input_globals.suppressed_gamepad_state :
				&g_input_globals.gamepad_states[(short)pad_index];
		if (sample)
		{
			point2f left_axes;
			point2f right_axes;
			s_player_control_gamepad_state *mapped = &GAMEPAD_STORAGE->mapped[pad_index];
			s_gamepad_preferences *settings = &GAMEPAD_STORAGE->preferences[pad_index];

			/* Dividing by the larger absolute direction component maps the circle of full
			   stick travel to a square. A diagonal can then reach full strength on both axes. */
			real left_angle = (real)atan2((real)sample->thumbsticks[_thumbstick_left_y],
				(real)sample->thumbsticks[_thumbstick_left_x]);
			real left_abs_sin = (real)fabs(sin(left_angle));
			real left_abs_cos = (real)fabs(cos(left_angle));
			real axis_scale = k_stick_limit / (left_abs_sin > left_abs_cos ? left_abs_sin : left_abs_cos);
			left_axes.x =
				input_clamp_stick_axis(((real)sample->thumbsticks[_thumbstick_left_x] * axis_scale) * g_input_stick_step);
			left_axes.y =
				input_clamp_stick_axis(((real)sample->thumbsticks[_thumbstick_left_y] * axis_scale) * g_input_stick_step);
			real right_angle = (real)atan2((real)sample->thumbsticks[_thumbstick_right_y],
				(real)sample->thumbsticks[_thumbstick_right_x]);
			real right_abs_sin = (real)fabs(sin(right_angle));
			real right_abs_cos = (real)fabs(cos(right_angle));
			axis_scale = k_stick_limit / (right_abs_sin > right_abs_cos ? right_abs_sin : right_abs_cos);
			right_axes.x =
				input_clamp_stick_axis(((real)sample->thumbsticks[_thumbstick_right_x] * axis_scale) * g_input_stick_step);
			right_axes.y =
				input_clamp_stick_axis(((real)sample->thumbsticks[_thumbstick_right_y] * axis_scale) * g_input_stick_step);

			/* The sample puts the eight analog buttons first, then the eight digital buttons, for the frame counts
			   as for the hold times. The hold times are two arrays in a row, so their byte offset takes one
			   button index across both. */
			for (long action_index = 0; action_index < k_gamepad_action_count; action_index++)
			{
				long button_index = (byte)settings->button_map[action_index];
				mapped->button_frame_count[action_index] = sample->all_button_frames_down[button_index];
				mapped->button_hold_time[action_index] =
					*(word *)((byte *)sample + button_index * (long)sizeof(word) +
					(long)offsetof(s_input_controller_sample, analog_button_msec_down));
			}
			mapped->left_trigger_pressure = sample->analog_buttons[_gamepad_button_left_trigger] * k_trigger_step;
			mapped->right_trigger_pressure = sample->analog_buttons[_gamepad_button_right_trigger] * k_trigger_step;

			/* The trigger opposite the main weapon fires the offhand weapon. Save the first
			   action mapped to that trigger and the first mapped to B. Both indices select actions. */
			mapped->are_triggers_swapped = false;
			long dual_fire_trigger = _gamepad_button_left_trigger;
			if (settings->button_map[_gamepad_action_fire] == _gamepad_button_left_trigger)
			{
				dual_fire_trigger = _gamepad_button_right_trigger;
				mapped->are_triggers_swapped = true;
			}
			mapped->dual_fire_action_index = _gamepad_action_throw_grenade;
			for (long trigger_action = 0; trigger_action < k_gamepad_action_count; trigger_action++)
			{
				if ((byte)settings->button_map[trigger_action] == dual_fire_trigger)
				{
					mapped->dual_fire_action_index = (byte)trigger_action;
					break;
				}
			}
			mapped->b_button_action_index = _gamepad_action_melee;
			for (long b_action = 0; b_action < k_gamepad_action_count; b_action++)
			{
				if (settings->button_map[b_action] == _gamepad_button_b)
				{
					mapped->b_button_action_index = (byte)b_action;
					break;
				}
			}

			/* The mixed layouts suppress the weaker axis of a stick away from the diagonals, so that aim and
			   movement do not disturb each other. Both sticks use the same slope. The stronger axis takes the
			   full length of the stick's vector, limited to 1. */
			short layout = settings->stick_layout;
			if (layout == _stick_layout_look_sideways_on_left || layout == _stick_layout_look_sideways_on_right)
			{
				short left_quadrant = (left_axes.x < 0.0f ? k_quadrant_negative_x_flag : 0) |
					(left_axes.y < 0.0f ? k_quadrant_negative_y_flag : 0);
				short right_quadrant = (right_axes.x < 0.0f ? k_quadrant_negative_x_flag : 0) |
					(right_axes.y < 0.0f ? k_quadrant_negative_y_flag : 0);
				real left_diagonal_offset = left_angle - g_input_stick_diagonal_angle_table[left_quadrant];
				real right_diagonal_offset = right_angle - g_input_stick_diagonal_angle_table[right_quadrant];
				real left_stick_length = (real)sqrt(left_axes.y * left_axes.y + left_axes.x * left_axes.x);
				real right_stick_length = (real)sqrt(right_axes.y * right_axes.y + right_axes.x * right_axes.x);
				// The left stick fades the weaker axis over 35 degrees.
				if ((real)fabs(left_diagonal_offset) < k_left_stick_diagonal_angle)
				{
					real left_absolute_angle = (real)fabs(left_angle);
					if (left_absolute_angle < k_quarter_pi || left_absolute_angle > k_three_quarter_pi)
					{
						left_axes.x = (left_axes.x < 0.0f ? -1 : 1) * left_stick_length;
						left_axes.y = (k_stick_limit - (real)fabs(left_diagonal_offset) * k_diagonal_slope) *
							(left_axes.y < 0.0f ? -1 : 1) * left_stick_length;
					}
					else
					{
						left_axes.y = (left_axes.y < 0.0f ? -1 : 1) * left_stick_length;
						left_axes.x = (k_stick_limit - (real)fabs(left_diagonal_offset) * k_diagonal_slope) *
							(left_axes.x < 0.0f ? -1 : 1) * left_stick_length;
					}
				}
				else if (fabs(left_axes.x) > fabs(left_axes.y))
				{
					left_axes.x = (left_axes.x < 0.0f ? -1 : 1) * left_stick_length;
					left_axes.y = 0.0f;
				}
				else
				{
					left_axes.y = (left_axes.y < 0.0f ? -1 : 1) * left_stick_length;
					left_axes.x = 0.0f;
				}
				left_axes.x = input_clamp_stick_axis(left_axes.x);
				left_axes.y = input_clamp_stick_axis(left_axes.y);
				// The right stick cuts that fade short at 10 degrees.
				if ((real)fabs(right_diagonal_offset) < k_right_stick_diagonal_angle)
				{
					real right_absolute_angle = (real)fabs(right_angle);
					if (right_absolute_angle < k_quarter_pi || right_absolute_angle > k_three_quarter_pi)
					{
						right_axes.x = (right_axes.x < 0.0f ? -1 : 1) * right_stick_length;
						right_axes.y = (k_stick_limit - (real)fabs(right_diagonal_offset) * k_diagonal_slope) *
							(right_axes.y < 0.0f ? -1 : 1) * right_stick_length;
					}
					else
					{
						right_axes.y = (right_axes.y < 0.0f ? -1 : 1) * right_stick_length;
						right_axes.x = (k_stick_limit - (real)fabs(right_diagonal_offset) * k_diagonal_slope) *
							(right_axes.x < 0.0f ? -1 : 1) * right_stick_length;
					}
				}
				else if (fabs(right_axes.x) > fabs(right_axes.y))
				{
					right_axes.x = (right_axes.x < 0.0f ? -1 : 1) * right_stick_length;
					right_axes.y = 0.0f;
				}
				else
				{
					right_axes.y = (right_axes.y < 0.0f ? -1 : 1) * right_stick_length;
					right_axes.x = 0.0f;
				}
				right_axes.x = input_clamp_stick_axis(right_axes.x);
				right_axes.y = input_clamp_stick_axis(right_axes.y);
			}

			/* Flight inversion can add inversion for a pilot. It never cancels general inversion. */
			bool invert_pitch = settings->is_look_inverted;
			if (!invert_pitch && settings->is_flight_look_inverted)
				invert_pitch = input_is_using_flight_controls(pad_index);
			switch (layout)
			{
			case _stick_layout_default:
				mapped->move_left = 0.0f - left_axes.x;
				mapped->move_forward = left_axes.y;
				mapped->look_yaw = 0.0f - right_axes.x;
				mapped->uninverted_pitch = right_axes.y;
				mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * right_axes.y;
				break;
			case _stick_layout_swapped:
				mapped->look_yaw = 0.0f - left_axes.x;
				mapped->uninverted_pitch = left_axes.y;
				mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * left_axes.y;
				mapped->move_left = 0.0f - right_axes.x;
				mapped->move_forward = right_axes.y;
				break;
			case _stick_layout_look_sideways_on_left:
				mapped->look_yaw = 0.0f - left_axes.x;
				mapped->move_forward = left_axes.y;
				mapped->move_left = 0.0f - right_axes.x;
				mapped->uninverted_pitch = right_axes.y;
				mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * right_axes.y;
				break;
			case _stick_layout_look_sideways_on_right:
				mapped->move_left = 0.0f - left_axes.x;
				mapped->uninverted_pitch = left_axes.y;
				mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * left_axes.y;
				mapped->look_yaw = 0.0f - right_axes.x;
				mapped->move_forward = right_axes.y;
				break;
			default:
				mapped->move_left = 0.0f - left_axes.x;
				mapped->move_forward = left_axes.y;
				mapped->look_yaw = 0.0f - right_axes.x;
				mapped->uninverted_pitch = right_axes.y;
				mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * right_axes.y;
				break;
			}
			// A blank sample still counts when input is suppressed.
			if (!GAMEPAD_STORAGE->has_mapped_state[pad_index])
				GAMEPAD_STORAGE->has_mapped_state[pad_index] = true;
		}
		else
			GAMEPAD_STORAGE->has_mapped_state[pad_index] = false;
		long next = NONE;
		if (pad_index >= 0 && pad_index < k_maximum_gamepads - 1)
			next = pad_index + 1;
		pad_index = next;
	}
}
