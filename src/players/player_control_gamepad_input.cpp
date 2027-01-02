// @flags /O2 /Ob1 /arch:SSE /Gr
/* Reads one local player's gamepad each frame and turns it into movement, view changes and action requests.
   All of it happens in player_control_read_gamepad: first the turn of the view, from the sticks or a touch drag, the zoom,
   aim assist and the carrier (the object that the player's biped stands on), then the button presses and
   holds. It ends with player_control_update_action_flags (player_control_view.cpp), which records the
   requests for level scripts and applies the restrictions that they have set. */

#include "angles.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "physlib_components.h"
#include "quaternion_and_segment_math.h"
#include "slot_handler.h"
#include "unit_weapon_views.h"
#include "normalize3d.h"
#include "object_tag_definitions.h"
#include "units.h"
#include <math.h>
#include <string.h>
#include "player_control_gamepad_input.h"
#include "cutscene_state.h"
#include "vector_magnitudes.h"
#include "player_control_view.h"
#include "unit_view_scaling.h"
#include "physlib_component_main_body.h"
#include "biped_airborne.h"
#include "weapons.h"
#include "aim_assist.h"
#include "player_input_lifecycle.h"
#include "game_loop.h"
#include "value_limits.h"
#include "mouse_aim.h"

enum
{
	_turn_yaw = 0,
	_turn_pitch = 1,
	k_turn_axis_count = 2,
	k_zoom_trigger_limit = 0x7f,
	_lower_weapon_button = _gamepad_button_pad_down - k_gamepad_analog_button_count
};

#define k_diagonal_stick_threshold 0.1f
#define k_aim_input_threshold 0.0001f
#define k_maximum_tracking_yaw 3.1415927f
#define k_crouch_stick_limit_squared 0.25f
#define k_zoom_stick_limit_squared 0.64000005f
#define k_input_milliseconds_per_second 1000.0f

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

// Returns the common part of a live object. Unit and biped records begin with this part.
__forceinline s_object_common_datum *player_control_lookup_object_record(long object_index)
{
	return OBJECT_DATUM_AT(object_index);
}

// Tests the type in the object header pool. NONE has no header.
__forceinline bool player_control_is_biped(long object_index)
{
	return object_index != NONE &&
		((1 << ((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask].type) & k_object_biped_flag);
}

// Clears the aim scores and drops the target and its marker.
__forceinline void player_control_reset_aim_target(s_aim_target *target)
{
	target->primary_score = 0.0f;
	target->secondary_score = 0.0f;
	target->object_index = NONE;
	target->marker_index = NONE;
	target->player_index = NONE;
	target->flags = 0;
}

/* Once the stick rates have been applied, the same pairs hold the carrier's current and previous angles.
   Turn rates and carrier angles share storage to match the original's code. */
union s_player_control_angle_pair
{
	real turn_rates[k_turn_axis_count];
	vector2f angles;
};

/* Scales the turn rate for one stick axis and updates its hold timer.
   Holding the axis at or beyond the threshold speeds up the turn. Moving it below the
   threshold resets the timer. The two ramp values give the time in seconds to reach
   full speed and the final speed multiplier. */
static __forceinline void player_control_ramp_turn_rate(real *turn, real *hold_time, real stick,
	real const *threshold, s_player_turn_ramp const *ramp, real frame_seconds)
{
	if (fabs(stick) >= *threshold)
	{
		real fraction = PIN(*hold_time / ramp->seconds, 0.0f, 1.0f);
		real scale = (ramp->multiplier - 1.0f) * fraction + 1.0f;
		*turn *= scale;
		*hold_time += frame_seconds;
	}
	else
		*hold_time = 0.0f;
}

// Samples the gamepad for player_control_build_action. The seat, vehicle speed, zoom, stun, aim assist
// and carrier rotation affect the view. frame_seconds measures real time and elapsed_seconds measures
// game time. Without a gamepad the sample starts clear and still passes through the action filters.
// @retail 0x185be0
void __stdcall player_control_read_gamepad(long controller_index, long user_index, real frame_seconds, real elapsed_seconds,
	s_player_control_input_context *input_context, s_player_input_sample *input_sample)
{
	s_player_look_settings *control_settings = g_globals_tag->player_control_settings;
	// The full entry includes the unit, carrier and blocked actions alongside the view angles.
	s_player_control_action_state *control_state =
		(s_player_control_action_state *)g_player_control_globals->entries + user_index;
	s_player_control_gamepad_state mapped_input;

	// Disconnected players still pass through the script filters with a neutral sample.
	memset(&mapped_input, 0, sizeof(mapped_input));
	memset(input_sample, 0, sizeof(*input_sample));
	s_aim_target *aim = &input_sample->aim_target;
	player_control_reset_aim_target(aim);
	if (controller_index != NONE && g_input_globals.gamepads[(short)controller_index])
	{
		s_input_controller_sample *gamepad = g_input_globals.suppressed ? &g_input_globals.suppressed_gamepad_state :
			&g_input_globals.gamepad_states[(short)controller_index];
		input_context->gamepad = gamepad;
		byte button_frames[k_gamepad_action_count];
		word button_hold_ms[k_gamepad_action_count];
		memset(button_frames, 0, sizeof(button_frames));
		memset(button_hold_ms, 0, sizeof(button_hold_ms));
		// The gamepad byte array holds both mapped actions and controller preferences.
		s_player_control_gamepad_state const *state =
			&((s_player_gamepad_storage *)g_input_gamepad_globals)->mapped[controller_index];
		mapped_input = *state;

		/* The player's preferences give the base turn rates in radians per second.
		   A seat can override either rate before the response curve and hold ramp apply. */
		s_player_control_angle_pair base_rates_or_carrier_angles;
		base_rates_or_carrier_angles.turn_rates[_turn_yaw] =
			((s_player_gamepad_storage *)g_input_gamepad_globals)->preferences[controller_index].look_sensitivity_horizontal *
			k_radians_per_degree;
		base_rates_or_carrier_angles.turn_rates[_turn_pitch] =
			((s_player_gamepad_storage *)g_input_gamepad_globals)->preferences[controller_index].look_sensitivity_vertical *
			k_radians_per_degree;
		long controlled_unit_index = control_state->unit_index;
		if (controlled_unit_index != NONE)
		{
			s_unit_record *unit = (s_unit_record *)player_control_lookup_object_record(controlled_unit_index);
			long parent_index = unit->parent_index;
			if (parent_index != NONE)
			{
				if (unit->parent_seat_index != NONE)
				{
					s_object_common_datum *vehicle = player_control_lookup_object_record(parent_index);

					// The seat can replace the player's turn rates. It gives a rate for low and for high vehicle speed
					// on each axis and blends between them. Without a positive rate the player's own rate stays.
					// The vehicle tag starts with a unit definition. Its seats block stores an untyped address.
					s_unit_seat_definition *seat_definition = (s_unit_seat_definition *)((s_unit_definition *)
						g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes)->unit.seats.address + unit->parent_seat_index;
					real minimum_speed = seat_definition->blend_speed_lower;
					real speed_span = seat_definition->blend_speed_upper - minimum_speed;
					real speed_blend = 0.0f;
					if (speed_span > 0.0f)
					{
						speed_blend = (magnitude3d(&vehicle->linear_velocity) - minimum_speed) / speed_span;
						speed_blend = PIN(speed_blend, 0.0f, 1.0f);
					}
					if (seat_definition->blend_power != 0.0f)
						speed_blend = (real)pow(speed_blend, seat_definition->blend_power);
					if (seat_definition->blend_yaw_lower > 0.0f || seat_definition->blend_yaw_upper > 0.0f)
						base_rates_or_carrier_angles.turn_rates[_turn_yaw] =
							((seat_definition->blend_yaw_upper - seat_definition->blend_yaw_lower) * speed_blend +
							seat_definition->blend_yaw_lower) * k_radians_per_degree;
					if (seat_definition->blend_pitch_lower > 0.0f || seat_definition->blend_pitch_upper > 0.0f)
						base_rates_or_carrier_angles.turn_rates[_turn_pitch] =
							((seat_definition->blend_pitch_upper - seat_definition->blend_pitch_lower) * speed_blend +
							seat_definition->blend_pitch_lower) * k_radians_per_degree;
				}
			}
		}
		input_sample->movement.i = mapped_input.move_forward;
		input_sample->movement.j = mapped_input.move_left;
		if (!(g_player_control_globals->look_restrictions & k_restrict_look) &&
			(!g_game_time_globals->active || !g_game_time_globals->is_paused))
		{
			/* Scale diagonal input so a full diagonal reaches full deflection on both axes.
			   The response curve gives a multiplier for each axis's base turn rate.
			   The hold timer then determines how much to increase that rate. */
			real pitch_magnitude = (real)fabs(mapped_input.look_pitch);
			real yaw_magnitude = (real)fabs(mapped_input.look_yaw);
			real diagonal_scale;
			if (pitch_magnitude > k_diagonal_stick_threshold && yaw_magnitude > k_diagonal_stick_threshold)
			{
				if (pitch_magnitude > yaw_magnitude)
				{
					yaw_magnitude /= pitch_magnitude;
					pitch_magnitude = 1.0f;
				}
				else
				{
					pitch_magnitude /= yaw_magnitude;
					yaw_magnitude = 1.0f;
				}
				diagonal_scale = (real)sqrt(yaw_magnitude * yaw_magnitude + pitch_magnitude * pitch_magnitude);
			}
			else
				diagonal_scale = 1.0f;
			real stick_yaw = PIN(diagonal_scale * mapped_input.look_yaw, -1.0f, 1.0f);
			real stick_pitch = PIN(diagonal_scale * mapped_input.look_pitch, -1.0f, 1.0f);
			s_player_control_angle_pair stick_rates_or_previous_angles;
			stick_rates_or_previous_angles.turn_rates[_turn_yaw] = player_control_sample_response_curve(
				control_settings->response_curve_count, control_settings->response_curve, stick_yaw) *
				base_rates_or_carrier_angles.turn_rates[_turn_yaw];
			stick_rates_or_previous_angles.turn_rates[_turn_pitch] = player_control_sample_response_curve(
				control_settings->response_curve_count, control_settings->response_curve, stick_pitch) *
				base_rates_or_carrier_angles.turn_rates[_turn_pitch];
			player_control_ramp_turn_rate(&stick_rates_or_previous_angles.turn_rates[_turn_yaw],
				&control_state->yaw_hold_time, stick_yaw, &control_settings->ramp_threshold,
				&control_settings->yaw_ramp, frame_seconds);
			player_control_ramp_turn_rate(&stick_rates_or_previous_angles.turn_rates[_turn_pitch],
				&control_state->pitch_hold_time, stick_pitch, &control_settings->ramp_threshold,
				&control_settings->pitch_ramp, frame_seconds);

#if GAME_BUILD
			port_touch_look(controller_index, frame_seconds, stick_rates_or_previous_angles.turn_rates, &mapped_input.uninverted_pitch);
#endif
			// Zoom reduces both turn rates by the same magnification.
			if (control_state->unit_index != NONE && control_state->desired_zoom_level != NONE)
			{
				real zoom_scale = 1.0f / unit_zoom_level_scale(control_state->unit_index, control_state->desired_zoom_level);
				stick_rates_or_previous_angles.turn_rates[_turn_yaw] *= zoom_scale;
				stick_rates_or_previous_angles.turn_rates[_turn_pitch] *= zoom_scale;
			}

			/* Stun slows the turn independently of zoom. */
			if (control_state->unit_index != NONE)
			{
				real stun_scale = 1.0f -
					((s_unit_record *)player_control_lookup_object_record(control_state->unit_index))->stun_strength *
					g_globals_tag->player_settings->turn_and_jump_stun_penalty;
				stick_rates_or_previous_angles.turn_rates[_turn_yaw] *= stun_scale;
				stick_rates_or_previous_angles.turn_rates[_turn_pitch] *= stun_scale;
			}

			/* Aim assistance supplies relative yaw and pitch rates in i and j and strength in k. */
			vector3f aim_rates_or_carrier_forward;
			player_find_aim_target(user_index, aim, &aim_rates_or_carrier_forward);
			control_state->has_aim_assist = aim_rates_or_carrier_forward.k > 0.0f;
			/* While either stick is active, aim assistance slows the player's turn and adds a share
			   of the target's motion at the current game speed. */
			real yaw_rate;
			real pitch_rate;
			if (control_state->has_aim_assist && frame_seconds > 0.0f &&
				(fabs(stick_rates_or_previous_angles.turn_rates[_turn_yaw]) > k_aim_input_threshold ||
				fabs(stick_rates_or_previous_angles.turn_rates[_turn_pitch]) > k_aim_input_threshold ||
				fabs(input_sample->movement.i) > k_aim_input_threshold || fabs(input_sample->movement.j) > k_aim_input_threshold))
			{
				real game_speed = elapsed_seconds / frame_seconds;
				real stick_weight = 1.0f - PIN(control_settings->aim_slowdown, 0.0f, 1.0f) *
					aim_rates_or_carrier_forward.k;
				real tracking_weight = PIN(control_settings->aim_tracking, 0.0f, 1.0f) *
					aim_rates_or_carrier_forward.k;
				vector3f aim_turn_rates;
				vector3f_scale(&aim_rates_or_carrier_forward, game_speed, &aim_turn_rates);
				real aim_yaw_rate = aim_turn_rates.i;
				real aim_pitch_rate = aim_turn_rates.j;
				aim_yaw_rate = PIN(aim_yaw_rate, -k_maximum_tracking_yaw, k_maximum_tracking_yaw);
				aim_pitch_rate = PIN(aim_pitch_rate, -k_half_pi, k_half_pi);
				yaw_rate = aim_yaw_rate * tracking_weight +
					stick_weight * stick_rates_or_previous_angles.turn_rates[_turn_yaw];
				pitch_rate = aim_pitch_rate * tracking_weight +
					stick_weight * stick_rates_or_previous_angles.turn_rates[_turn_pitch];
			}
			else
			{
				pitch_rate = stick_rates_or_previous_angles.turn_rates[_turn_pitch];
				yaw_rate = stick_rates_or_previous_angles.turn_rates[_turn_yaw];
			}
			input_sample->yaw_delta = yaw_rate * frame_seconds;
			input_sample->pitch_delta = pitch_rate * frame_seconds;
			input_sample->uninverted_pitch = mapped_input.uninverted_pitch;
			if (control_state->unit_index != NONE)
			{
				s_object_header_view *header = object_header_get(control_state->unit_index);
				/* A biped turns with its carrier's main body. */
				if ((1 << header->type) & k_object_biped_flag)
				{
					long carrier_index = ((s_biped_record *)header->object)->carrier_object_index;
					if (carrier_index != NONE)
					{
						s_object_common_datum *const &carrier = player_control_lookup_object_record(carrier_index);
						long physlib_component_index = carrier->physlib_component_index;
						if (physlib_component_index != NONE)
						{
							s_physlib_component *component = physlib_component_get(physlib_component_index);
							long main_body_index = physlib_component_main_body_index(component);
							if (main_body_index != NONE)
							{
								transform4x3f carrier_transform;
								component->rigid_body_matrix_get(main_body_index, &carrier_transform);
								aim_rates_or_carrier_forward = carrier_transform.forward;

								// On the first frame aboard, only remember the carrier direction.
								if (carrier_index == control_state->carrier_object_index)
								{
									vector3f_get_yaw_and_pitch(&base_rates_or_carrier_angles.angles,
										&aim_rates_or_carrier_forward);
									vector3f_get_yaw_and_pitch(&stick_rates_or_previous_angles.angles,
										&control_state->carrier_forward);
									input_sample->yaw_delta += base_rates_or_carrier_angles.angles.i -
										stick_rates_or_previous_angles.angles.i;
									input_sample->pitch_delta += base_rates_or_carrier_angles.angles.j -
										stick_rates_or_previous_angles.angles.j;
								}
							}
						}
						/* Without a valid body, the aim data remains in aim_rates_or_carrier_forward. */
						control_state->carrier_forward = aim_rates_or_carrier_forward;
					}
					control_state->carrier_object_index = carrier_index;
				}
			}
		}
		else
		{
			input_sample->yaw_delta = 0.0f;
			input_sample->pitch_delta = 0.0f;
			input_sample->uninverted_pitch = 0.0f;
		}

		/* Several actions can share a button. The masks block them separately.
		   A blocked action keeps its frame count and hold time at zero.
		   The game only clears these masks. No code sets a bit in them. */
		word actions_awaiting_release = control_state->blocked_until_release & control_state->blocked_buttons;
		if (actions_awaiting_release)
		{
			for (long action_index = 0; action_index < (long)k_gamepad_action_count; ++action_index)
			{
				if ((actions_awaiting_release & (1 << action_index)) && !mapped_input.button_frame_count[action_index])
				{
					control_state->blocked_buttons &= ~(1 << action_index);
					control_state->blocked_until_release &= ~(1 << action_index);
				}
			}
		}
		for (long action_index = 0; action_index < (long)k_gamepad_action_count; action_index++)
		{
			if (!(control_state->blocked_buttons & (1 << action_index)))
			{
				button_frames[action_index] = mapped_input.button_frame_count[action_index];
				button_hold_ms[action_index] = mapped_input.button_hold_time[action_index];
			}
		}

		/* On the ground a crouch can start only with the combined movement input below half strength. */
		bool is_airborne = player_control_is_biped(control_state->unit_index) && biped_is_airborne(control_state->unit_index);
		if (button_frames[_gamepad_action_crouch] == k_first_button_frame)
		{
			if (is_airborne || input_sample->movement.j * input_sample->movement.j +
				input_sample->movement.i * input_sample->movement.i < k_crouch_stick_limit_squared)
				control_state->is_crouch_held = 1;
		}
		else if (!button_frames[_gamepad_action_crouch])
			control_state->is_crouch_held = 0;
		SET_FLAG(input_sample->action_buttons, _input_crouch_bit, control_state->is_crouch_held != 0);

		/* A trigger past halfway blocks the first zoom level, as does combined look input above 80 percent
		   with a weapon that cannot zoom. */
		bool zoom_requested = button_frames[_gamepad_action_zoom] == k_first_button_frame;
		if (zoom_requested && control_state->desired_zoom_level == NONE && input_context->gamepad)
		{
			long weapon_index;
			if (control_state->unit_index != NONE)
				weapon_index = unit_get_current_weapon(control_state->unit_index);
			else
				weapon_index = NONE;
			if (input_context->gamepad->analog_buttons[_gamepad_button_left_trigger] > k_zoom_trigger_limit ||
				input_context->gamepad->analog_buttons[_gamepad_button_right_trigger] > k_zoom_trigger_limit)
				zoom_requested = false;
			if (weapon_index != NONE && !weapon_can_zoom(weapon_index) &&
				(mapped_input.look_pitch * mapped_input.look_pitch) + mapped_input.look_yaw * mapped_input.look_yaw >
				k_zoom_stick_limit_squared)
				zoom_requested = false;
		}
		SET_FLAG(input_sample->request_flags, _input_zoom_press_bit, zoom_requested);
		SET_FLAG(input_sample->request_flags, _input_zoom_hold_bit, button_frames[_gamepad_action_zoom] != 0);
		if (mapped_input.are_triggers_swapped)
		{
			input_sample->main_fire_pressure = mapped_input.left_trigger_pressure;
			input_sample->offhand_fire_pressure = mapped_input.right_trigger_pressure;
		}
		else
		{
			input_sample->main_fire_pressure = mapped_input.right_trigger_pressure;
			input_sample->offhand_fire_pressure = mapped_input.left_trigger_pressure;
		}

		/* With two weapons, keep the offhand trigger's frame count for firing and clear it
		   for the action normally mapped to that trigger. If either weapon goes away while
		   the trigger is down, clear both frame counts until release or dual wielding resumes.
		   The trigger pressure and button hold time stay unchanged. */
		long offhand_fire_frames = button_frames[mapped_input.dual_fire_action_index];
		byte *trigger_button_frames = &button_frames[mapped_input.dual_fire_action_index];
		if (control_state->unit_index != NONE &&
			((s_unit_record *)player_control_lookup_object_record(control_state->unit_index))->primary_weapon_slot != NONE &&
			((s_unit_record *)player_control_lookup_object_record(control_state->unit_index))->secondary_weapon_slot != NONE)
		{
			*trigger_button_frames = 0;
			control_state->is_dual_fire_held = offhand_fire_frames > 0;
		}
		else if (control_state->is_dual_fire_held)
		{
			if (offhand_fire_frames > 0)
			{
				offhand_fire_frames = 0;
				*trigger_button_frames = 0;
			}
			else
				control_state->is_dual_fire_held = 0;
		}

		// The offhand trigger also sets the boost bit and bit 14. On a biped, bit 14 requests a lowered weapon.
		// The training hint _hint_vehicle_1_offhand_trigger tests it too.
		SET_FLAG(input_sample->action_buttons, _input_primary_fire_held_bit, button_frames[_gamepad_action_fire] != 0);
		SET_FLAG(input_sample->action_buttons, _input_offhand_primary_fire_bit, offhand_fire_frames != 0);
		SET_FLAG(input_sample->action_buttons, _input_secondary_fire_held_bit, offhand_fire_frames != 0);
		if (g_current_game->game_mode != _game_mode_multiplayer)
			SET_FLAG(input_sample->action_buttons, _input_non_multiplayer_b_button_bit,
				button_frames[mapped_input.b_button_action_index] != 0);
		SET_FLAG(input_sample->action_buttons, _input_boost_bit, offhand_fire_frames != 0);
		SET_FLAG(input_sample->action_buttons, _input_offhand_trigger_14_bit, offhand_fire_frames != 0);
		SET_FLAG(input_sample->action_buttons, _input_throw_grenade_bit,
			button_frames[_gamepad_action_throw_grenade] != 0);
		SET_FLAG(input_sample->action_buttons, _input_lean_left_bit, button_frames[_gamepad_action_lean_left] != 0);
		SET_FLAG(input_sample->action_buttons, _input_lean_right_bit, button_frames[_gamepad_action_lean_right] != 0);
		SET_FLAG(input_sample->action_buttons, _input_light_bit, button_frames[_gamepad_action_flashlight] != 0);
		SET_FLAG(input_sample->action_buttons, _input_main_switch_bit, button_frames[_gamepad_action_flashlight] != 0);
		SET_FLAG(input_sample->action_buttons, _input_offhand_switch_bit, button_frames[_gamepad_action_flashlight] != 0);

		// A jump held during a cutscene stays blocked until release.
		control_state->is_jump_blocked = (button_frames[_gamepad_action_jump] &&
			((g_cutscene_globals && g_cutscene_globals->is_playing) ||
			control_state->is_jump_blocked)) ? 1 : 0;
		SET_FLAG(input_sample->action_buttons, _input_jump_bit,
			button_frames[_gamepad_action_jump] && !control_state->is_jump_blocked);
		SET_FLAG(input_sample->action_buttons, _input_equipment_bit, button_frames[_gamepad_action_melee] != 0);
		SET_FLAG(input_sample->action_buttons, _input_melee_bit, button_frames[_gamepad_action_melee] != 0);
		SET_FLAG(input_sample->action_buttons, _input_fire_bit, button_frames[_gamepad_action_fire] != 0);
		SET_FLAG(input_sample->request_flags, _input_switch_grenade_bit,
			button_frames[_gamepad_action_switch_grenade] == k_first_button_frame);
		SET_FLAG(input_sample->request_flags, _input_confirm_bit, button_frames[_gamepad_action_accept] != 0);
		SET_FLAG(input_sample->request_flags, _input_cancel_bit, button_frames[_gamepad_action_cancel] != 0);
		SET_FLAG(input_sample->interaction_flags, (long)_interaction_confirm_bit,
			button_frames[_gamepad_action_accept] == k_first_button_frame);

		// Lowering uses the physical D-pad even if the player remaps other buttons.
		s_input_controller_sample *pad_sample = NULL;
		if (g_input_globals.gamepads[(short)controller_index])
			pad_sample = g_input_globals.suppressed ? &g_input_globals.suppressed_gamepad_state :
				&g_input_globals.gamepad_states[(short)controller_index];
		if (pad_sample && pad_sample->button_frames_down[_lower_weapon_button])
			input_sample->request_flags |= k_input_lower_weapon;

		// Report whether each button is down and whether it has reached the hold threshold.
		// player_action_update_latches derives presses and releases on the simulation tick.
		long hold_threshold_milliseconds = real_truncate(
			g_globals_tag->player_control_settings->interaction_hold_seconds *
			k_input_milliseconds_per_second);
		SET_FLAG(input_sample->interaction_flags, (long)_interaction_use_down_bit,
			button_frames[_gamepad_action_use_or_reload] > 0);
		SET_FLAG(input_sample->interaction_flags, (long)_interaction_use_held_bit,
			button_hold_ms[_gamepad_action_use_or_reload] >= hold_threshold_milliseconds);
		SET_FLAG(input_sample->interaction_flags, (long)_interaction_switch_down_bit,
			button_frames[_gamepad_action_switch_weapon] > 0);
		SET_FLAG(input_sample->interaction_flags, (long)_interaction_switch_held_bit,
			button_hold_ms[_gamepad_action_switch_weapon] >= hold_threshold_milliseconds);

		/* Release requests a weapon switch unless a change of weapon selection consumed the hold.
		   Taking a second weapon is one such change. */
		if (button_frames[_gamepad_action_switch_weapon] > 0)
			control_state->is_weapon_switch_held = 1;
		else
		{
			if (control_state->is_weapon_switch_held && !control_state->is_switch_blocked)
				input_sample->request_flags |= k_input_switch_weapon;
			control_state->is_weapon_switch_held = 0;
			control_state->is_switch_blocked = 0;
		}
	}

	// The filter reads both records through the shorter views in player_control_view.cpp.
	player_control_update_action_flags((s_player_input_sample_view *)input_sample, (s_player_menu_buttons *)&mapped_input);
}
