// @flags /O2 /Oi /arch:SSE /Gr
/* Maps each gamepad's button hold times, trigger pressures and stick positions to player actions.
   Each local player can choose a layout and invert vertical aim for all play or just for flight. */

#include "angles.h"
#include "base_definitions.h"
#include "globals.h"
#include <math.h>
#include "input_gamepad_mapping.h"
#include "input_gamepad_preferences.h"
#include "gamepad_preferences.h"

/* The order of s_input_controller_sample::thumbsticks. */
enum
{
	_thumbstick_left_x = 0,
	_thumbstick_left_y,
	_thumbstick_right_x,
	_thumbstick_right_y
};

/* The bits of a stick's quadrant in g_input_stick_diagonal_angle_table. */
enum
{
	k_quadrant_negative_x_flag = 1 << 0,
	k_quadrant_negative_y_flag = 1 << 1
};

/* The parts of g_input_gamepad_globals: the preferences of each pad, its mapped state and whether it has one. */
enum
{
	k_mapped_states_offset = 0x70,
	k_has_mapped_state_offset = 0x1b4
};

#define k_three_quarter_pi 2.356194496154785f

/* The mixed layouts fade the weaker axis with distance from the diagonal. The left stick
   reaches zero at 35 degrees. The right uses the same slope but cuts off at 10 degrees.
   The angles below are in radians. */
#define k_left_stick_diagonal_angle 0.6108652353286743f
#define k_right_stick_diagonal_angle 0.1745329201221466f
#define k_diagonal_slope 1.6370222568511963f

/* The pressure of a trigger goes from 0 to 255. */
#define k_trigger_step 0.003921568859368563f

/* What a pad does for its player: how long the button of each action is down, and what the sticks ask for. */
struct s_mapped_gamepad_state
{
	byte button_frames_down[k_gamepad_action_count];
	word button_msec_down[k_gamepad_action_count];
	real left_trigger;
	real right_trigger;
	real move_forward;
	real move_left;
	real look_yaw;
	real look_pitch;
	real uninverted_look_pitch;
	byte dual_fire_button_index;
	byte b_button_action_index;
	bool are_triggers_swapped;
	byte unknown4f;
};

/* The signs of x and y select a quadrant's diagonal angle in radians. */
PRIVATE real const g_input_stick_diagonal_angle_table[4] =
{
	k_quarter_pi, k_three_quarter_pi,
	-k_quarter_pi, -k_three_quarter_pi
};

/* Each stick axis spans -1 to 1. The step is 1/32767 per count after dead zone correction,
   before the direction adjustment for diagonal travel. */
PRIVATE real const k_stick_limit = 1.0f;

/* The PC version uses a literal numerator so the step can be computed at compile time. */
#if GAME_BUILD
PRIVATE real const k_stick_step = 1.0f / 32767.0f;
#else
PRIVATE real const k_stick_step = k_stick_limit / 32767.0f;
#endif

PRIVATE __forceinline real input_clamp_stick_axis(real value)
{
	return value < -k_stick_limit ? -k_stick_limit : (value > k_stick_limit ? k_stick_limit : value);
}

/* Each connected pad maps its buttons and sticks to actions using the layout for its slot.
   While input is suppressed, all connected pads use the same blank sample. */
// @retail 0x217c40 standard
void input_apply_layouts(void)
{
	long pad_index = 0;
	while (pad_index != NONE)
	{
		s_input_state *sample = NULL;
		if (g_input_globals.gamepads[(short)pad_index])
			sample = g_input_globals.suppressed ? &g_input_globals.suppressed_gamepad_state :
				&g_input_globals.gamepad_states[(short)pad_index];
		if (sample)
		{
			point2f first_axes;
			point2f second_axes;
			s_mapped_gamepad_state *mapped =
				&((s_mapped_gamepad_state *)(g_input_gamepad_globals + k_mapped_states_offset))[pad_index];
			s_gamepad_preferences *settings = &((s_gamepad_preferences *)g_input_gamepad_globals)[pad_index];

			/* Dividing by the larger absolute direction component maps the circle of full
			   stick travel to a square. A diagonal can then reach full strength on both axes. */
			real first_angle = (real)atan2((real)sample->thumbsticks[_thumbstick_left_y],
				(real)sample->thumbsticks[_thumbstick_left_x]);
			real left_abs_sin = (real)fabs(sin(first_angle));
			real left_abs_cos = (real)fabs(cos(first_angle));
			real axis_scale = k_stick_limit / (left_abs_sin > left_abs_cos ? left_abs_sin : left_abs_cos);
			first_axes.x =
				input_clamp_stick_axis(((real)sample->thumbsticks[_thumbstick_left_x] * axis_scale) * k_stick_step);
			first_axes.y =
				input_clamp_stick_axis(((real)sample->thumbsticks[_thumbstick_left_y] * axis_scale) * k_stick_step);
			real second_angle = (real)atan2((real)sample->thumbsticks[_thumbstick_right_y],
				(real)sample->thumbsticks[_thumbstick_right_x]);
			real right_abs_sin = (real)fabs(sin(second_angle));
			real right_abs_cos = (real)fabs(cos(second_angle));
			axis_scale = k_stick_limit / (right_abs_sin > right_abs_cos ? right_abs_sin : right_abs_cos);
			second_axes.x =
				input_clamp_stick_axis(((real)sample->thumbsticks[_thumbstick_right_x] * axis_scale) * k_stick_step);
			second_axes.y =
				input_clamp_stick_axis(((real)sample->thumbsticks[_thumbstick_right_y] * axis_scale) * k_stick_step);

			/* Both sets of hold times put the eight analog buttons first, then the eight digital
			   buttons. A single button index works across each pair of arrays. */
			for (long action_index = 0; action_index < k_gamepad_action_count; action_index++)
			{
				long button_index = (byte)settings->button_map[action_index];
				mapped->button_frames_down[action_index] = sample->values[button_index];
				mapped->button_msec_down[action_index] =
					*(word *)((byte *)sample + button_index * 2 + (long)offsetof(s_input_state,
					analog_button_msec_down));
			}
			mapped->left_trigger = sample->analog_buttons[_gamepad_button_left_trigger] * k_trigger_step;
			mapped->right_trigger = sample->analog_buttons[_gamepad_button_right_trigger] * k_trigger_step;

			/* The trigger opposite the main weapon fires the offhand weapon. Save the first
			   action mapped to that trigger and the first mapped to B. Both indices select actions. */
			mapped->are_triggers_swapped = false;
			long dual_fire_trigger = _gamepad_button_left_trigger;
			if (settings->button_map[_gamepad_action_fire] == _gamepad_button_left_trigger)
			{
				dual_fire_trigger = _gamepad_button_right_trigger;
				mapped->are_triggers_swapped = true;
			}
			mapped->dual_fire_button_index = _gamepad_action_throw_grenade;
			for (long trigger_action = 0; trigger_action < k_gamepad_action_count; trigger_action++)
			{
				if ((byte)settings->button_map[trigger_action] == dual_fire_trigger)
				{
					mapped->dual_fire_button_index = (byte)trigger_action;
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
			   movement do not disturb each other. Both sticks use the same slope. */
			short layout = settings->stick_layout;
			if (layout == _stick_layout_look_sideways_on_left || layout == _stick_layout_look_sideways_on_right)
			{
				short first_quadrant = (first_axes.x < 0.0f ? k_quadrant_negative_x_flag : 0) | (first_axes.y < 0.0f ?
					k_quadrant_negative_y_flag : 0);
				short second_quadrant = (second_axes.x < 0.0f ? k_quadrant_negative_x_flag :
					0) | (second_axes.y < 0.0f ? k_quadrant_negative_y_flag : 0);
				real first_offset = first_angle - g_input_stick_diagonal_angle_table[first_quadrant];
				real second_offset = second_angle - g_input_stick_diagonal_angle_table[second_quadrant];
				real first_magnitude = (real)sqrt(first_axes.y * first_axes.y + first_axes.x * first_axes.x);
				real second_magnitude = (real)sqrt(second_axes.y * second_axes.y + second_axes.x * second_axes.x);
				if ((real)fabs(first_offset) < k_left_stick_diagonal_angle)
				{
					real first_absolute_angle = (real)fabs(first_angle);
					if (first_absolute_angle < k_quarter_pi || first_absolute_angle > k_three_quarter_pi)
					{
						first_axes.x = (first_axes.x < 0.0f ? -1 : 1) * first_magnitude;
						first_axes.y =
							(k_stick_limit - (real)fabs(first_offset) * k_diagonal_slope) * (first_axes.y < 0.0f ? -1 :
							1) * first_magnitude;
					}
					else
					{
						first_axes.y = (first_axes.y < 0.0f ? -1 : 1) * first_magnitude;
						first_axes.x =
							(k_stick_limit - (real)fabs(first_offset) * k_diagonal_slope) * (first_axes.x < 0.0f ? -1 :
							1) * first_magnitude;
					}
				}
				else if (fabs(first_axes.x) > fabs(first_axes.y))
				{
					first_axes.x = (first_axes.x < 0.0f ? -1 : 1) * first_magnitude;
					first_axes.y = 0.0f;
				}
				else
				{
					first_axes.y = (first_axes.y < 0.0f ? -1 : 1) * first_magnitude;
					first_axes.x = 0.0f;
				}
				first_axes.x = input_clamp_stick_axis(first_axes.x);
				first_axes.y = input_clamp_stick_axis(first_axes.y);
				if ((real)fabs(second_offset) < k_right_stick_diagonal_angle)
				{
					real second_absolute_angle = (real)fabs(second_angle);
					if (second_absolute_angle < k_quarter_pi || second_absolute_angle > k_three_quarter_pi)
					{
						second_axes.x = (second_axes.x < 0.0f ? -1 : 1) * second_magnitude;
						second_axes.y =
							(k_stick_limit - (real)fabs(second_offset) * k_diagonal_slope) * (second_axes.y < 0.0f ?
							-1 : 1) * second_magnitude;
					}
					else
					{
						second_axes.y = (second_axes.y < 0.0f ? -1 : 1) * second_magnitude;
						second_axes.x =
							(k_stick_limit - (real)fabs(second_offset) * k_diagonal_slope) * (second_axes.x < 0.0f ?
							-1 : 1) * second_magnitude;
					}
				}
				else if (fabs(second_axes.x) > fabs(second_axes.y))
				{
					second_axes.x = (second_axes.x < 0.0f ? -1 : 1) * second_magnitude;
					second_axes.y = 0.0f;
				}
				else
				{
					second_axes.y = (second_axes.y < 0.0f ? -1 : 1) * second_magnitude;
					second_axes.x = 0.0f;
				}
				second_axes.x = input_clamp_stick_axis(second_axes.x);
				second_axes.y = input_clamp_stick_axis(second_axes.y);
			}

			/* Flight inversion can add inversion for a pilot. It never cancels general inversion. */
			bool invert_pitch = settings->is_look_inverted;
			if (!invert_pitch && settings->is_flight_look_inverted)
				invert_pitch = input_is_using_flight_controls(pad_index);
			switch (layout)
			{
			case _stick_layout_default:
				mapped->move_left = 0.0f - first_axes.x;
				mapped->move_forward = first_axes.y;
				mapped->look_yaw = 0.0f - second_axes.x;
				mapped->uninverted_look_pitch = second_axes.y;
				mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * second_axes.y;
				break;
			case _stick_layout_swapped:
				mapped->look_yaw = 0.0f - first_axes.x;
				mapped->uninverted_look_pitch = first_axes.y;
				mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * first_axes.y;
				mapped->move_left = 0.0f - second_axes.x;
				mapped->move_forward = second_axes.y;
				break;
			case _stick_layout_look_sideways_on_left:
				mapped->look_yaw = 0.0f - first_axes.x;
				mapped->move_forward = first_axes.y;
				mapped->move_left = 0.0f - second_axes.x;
				mapped->uninverted_look_pitch = second_axes.y;
				mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * second_axes.y;
				break;
			case _stick_layout_look_sideways_on_right:
				mapped->move_left = 0.0f - first_axes.x;
				mapped->uninverted_look_pitch = first_axes.y;
				mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * first_axes.y;
				mapped->look_yaw = 0.0f - second_axes.x;
				mapped->move_forward = second_axes.y;
				break;
			default:
				mapped->move_left = 0.0f - first_axes.x;
				mapped->move_forward = first_axes.y;
				mapped->look_yaw = 0.0f - second_axes.x;
				mapped->uninverted_look_pitch = second_axes.y;
				mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * second_axes.y;
				break;
			}
			if (!(g_input_gamepad_globals + k_has_mapped_state_offset)[pad_index])
				(g_input_gamepad_globals + k_has_mapped_state_offset)[pad_index] = true;
		}
		else
			(g_input_gamepad_globals + k_has_mapped_state_offset)[pad_index] = false;
		long next = NONE;
		if (pad_index >= 0 && pad_index < k_maximum_gamepads - 1)
			next = pad_index + 1;
		pad_index = next;
	}
}
