// @flags /O2 /Ob1 /arch:SSE /Gr
/* Builds one local player's action for the simulation each frame.
   Start at player_control_build_action. It reads the gamepad and updates the view, weapon,
   grenade and zoom choices. The action carries these choices and the stick, trigger and
   button inputs to the simulation. The port adds mouse movement to the gamepad turn. */

#include "object_kinds.h"
#include "camera_modes.h"
#include "base_definitions.h"
#include "globals.h"
#include "player_action.h"
#include "mouse_aim.h"
#include <math.h>
#include <string.h>
#include "player_control_action_builder.h"
#include "cutscene_state.h"
#include "player_control_gamepad_input.h"
#include "player_interaction.h"
#include "window_manager.h"
#include "main_requests.h"
#include "unit_object_type.h"
#include "player_control_view.h"
#include "player_lifecycle.h"
#include "quaternion_and_segment_math.h"
#include "unit_record.h"
#include "player_datum.h"
#include "player_profile_storage.h"
#include "player_slots.h"
#include "port_differences.h"

enum
{
	k_zoom_restore_after_frames = 15,
	k_maximum_hold_frames = 0x7f,
	k_online_session_type_plus_one = 3,  // one plus _network_session_type_online
	k_raise_weapon_on_melee_or_fire = (1 << _input_melee_bit) | (1 << _input_fire_bit),
	// Both bits cancel the lowered weapon pose. Bit 9 has no known action name.
	// Bit 22 is secondary fire for the offhand weapon. The gamepad sets neither bit here.
	k_raise_weapon_bits_9_and_22 = (1 << 9) | (1 << _unit_input_offhand_secondary_bit),
	k_other_raise_weapon_buttons = k_raise_weapon_bits_9_and_22 |
		(1 << _input_primary_fire_held_bit) | (1 << _input_secondary_fire_held_bit) |
		(1 << _input_offhand_primary_fire_bit) |
		(1 << _input_throw_grenade_bit),
	_biped_copy_aim_to_view_bit = 5,
	k_biped_copy_aim_to_view = 1 << _biped_copy_aim_to_view_bit
};

#define k_recenter_movement_threshold 0.5f
#define k_recenter_pitch_threshold 0.0001f
// Three half turns. Added before fmod, with a half turn taken off afterward, it wraps pitch to -pi through pi.
#define k_pitch_wrap_bias 9.424778f
// A full turn, as a double for fmod.
#define k_angle_wrap_period 6.2831854820251465

CHECK_OFFSET(s_player_slot_head, settings,
	offsetof(s_player_slot_view, profile) + offsetof(s_player_profile, controller_flags));
CHECK_OFFSET(s_current_game, network_session_type_plus_one, 0xd);
CHECK_OFFSET(s_player_control_globals_view, entries, 0x14);
CHECK_SIZE(s_player_control_view, sizeof(s_player_control_action_state));

/* Initializes the action with no equipment selections or targets.
   The inner call stays out of line to match the original's code. */
#pragma inline_depth(0)
static __forceinline void player_control_action_set_defaults(s_player_action *action)
{
	player_action_initialize(action);
}
#pragma inline_depth(8)

// Reads the gamepad of a local player, updates its view and equipment choices and fills its action.
// frame_seconds measures real time. elapsed_seconds follows the game speed.
// @retail 0x186ab0
void __stdcall player_control_build_action(long acting_player_index, real frame_seconds, real elapsed_seconds,
	s_player_action *action)
{
	// The gamepad supplies one sample per frame, even while a menu has control.
	// The low word of the player handle selects the slot. The caller supplies a current handle
	// so this lookup skips the identifier check.
	s_player_datum *player_record = (s_player_datum *)g_player_records->data + (acting_player_index & k_player_slot_mask);
	// Casting before indexing keeps the control table load in order.
	s_player_control_action_state *control_state =
		(s_player_control_action_state *)g_player_control_globals->entries + player_record->user_index;
	s_player_control_input_context input_context;
	s_player_input_sample input_sample;
	s_tag_header_globals *globals = g_globals_tag;
	input_context.control_settings = globals->player_control_settings;
	input_context.gamepad = NULL;
	player_control_read_gamepad(player_record->controller_index, player_record->user_index, frame_seconds, elapsed_seconds,
		&input_context, &input_sample);
	PORT_ONLY(port_mouse_look(acting_player_index, &input_sample.yaw_delta, &input_sample.pitch_delta);) // adds the mouse's turn

	// A new confirm press can still request a cutscene revert while input is blocked.
	byte input_blocked = window_manager_is_input_captured(player_record->controller_index) | main_has_pending_request() |
		g_camera_modes.entries[player_record->user_index].blocks_input;
	if (input_blocked)
	{
		bool confirm_pressed = (input_sample.interaction_flags >> (long)_interaction_confirm_bit) & 1;
		memset(&input_sample, 0, sizeof(input_sample));
		input_sample.aim_target.primary_score = 0.0f;
		input_sample.aim_target.secondary_score = 0.0f;
		input_sample.aim_target.object_index = NONE;
		input_sample.aim_target.marker_index = NONE;
		input_sample.aim_target.player_index = NONE;
		input_sample.aim_target.flags = 0;
		if (confirm_pressed)
			input_sample.interaction_flags |= (long)k_interaction_confirm;
		else
			input_sample.interaction_flags &= ~(long)k_interaction_confirm;
	}
	if (control_state->unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(control_state->unit_index);

		// When the unit changes the selection, take its version and both requested slots together. They are
		// copied as one long, the bits of an s_unit_weapon_set. The cast stands to match the original's code.
		if (control_state->weapon_set_identifier != unit->weapon_selection_version)
			*(long *)&control_state->weapon_set_identifier = unit->desired_weapon_set;
		byte request_flags = input_sample.request_flags_low;

		// A second weapon blocks cycling. The search starts at the requested slot, or at the unit's current
		// slot if none is requested. Cycling searches forward (direction one). With neither slot set and
		// no cycling, direction zero prefers the most recently readied weapon.
		// In either search, a weapon that cannot be put away takes priority.
		bool cycle_weapon = (request_flags & (long)k_input_switch_weapon) != 0;
		char search_slot = control_state->main_hand_slot;
		if (unit->secondary_weapon_slot != NONE)
			cycle_weapon = false;
		if (search_slot == NONE)
			search_slot = unit->primary_weapon_slot;
		if (cycle_weapon || search_slot == NONE)
			control_state->main_hand_slot = (char)unit_find_next_weapon_slot(control_state->unit_index, NONE,
				search_slot, cycle_weapon);

		// Switching to an unstowable weapon also clears the requested offhand slot.
		short unstowable_slot = unit_find_unstowable_weapon_slot(control_state->unit_index);
		if (unstowable_slot != NONE && unit->primary_weapon_slot != unstowable_slot)
		{
			control_state->main_hand_slot = (char)unstowable_slot;
			control_state->offhand_slot = NONE;
		}
		if (control_state->main_hand_slot == control_state->offhand_slot && control_state->main_hand_slot != NONE)
			control_state->offhand_slot = NONE;

		// Fall back to the unit's selection if ours ran out. When cycling, remember the
		// starting type as a fallback while looking for another type with grenades left.
		if (!unit_grenades_left_of_type(control_state->unit_index, control_state->next_grenade_index))
			control_state->next_grenade_index = unit->next_grenade_index;
		if ((request_flags & (long)k_input_switch_grenade) || control_state->next_grenade_index == NONE ||
			!unit_grenades_left_of_type(control_state->unit_index, control_state->next_grenade_index))
		{
			s_unit_record const *inventory = UNIT_RECORD_AT(control_state->unit_index);
			short start = control_state->next_grenade_index;
			short available_type = NONE;
			if (start == NONE)
				start = 0;
			short type = start;
			do
			{
				long index = type;
				if (inventory->grenade_counts[index] > 0)
				{
					available_type = type;
					if (type != start)
						break;
				}
				type = type == (long)k_unit_grenade_type_count - 1 ? 0 : (short)(index + 1);
			}
			while (type != start);
			control_state->next_grenade_index = available_type;
		}

		// Zoom requires a first-person view with its transition finished. A tap keeps the new
		// magnification. Release after a long hold restores the previous one unless the press zoomed out completely.
		if (!cutscene_is_playing() && !(g_player_control_globals->look_restrictions & k_restrict_look) &&
			(!g_game_time_globals->active || !g_game_time_globals->is_paused) &&
			!camera_get_view_type(player_record->user_index) &&
			control_state->unit_index != NONE && unit_can_zoom(control_state->unit_index))
		{
			if (request_flags & (long)k_input_zoom_press)
			{
				control_state->previous_zoom_level = control_state->desired_zoom_level;
				control_state->desired_zoom_level = unit_cycle_magnification(control_state->unit_index,
					control_state->desired_zoom_level);
				if (control_state->desired_zoom_level != NONE)
				{
					control_state->is_zoom_held = true;
					control_state->zoom_hold_frame_count = 0;
				}
			}
			else if (request_flags & (long)k_input_zoom_hold)
			{
				if (control_state->is_zoom_held && control_state->zoom_hold_frame_count < k_maximum_hold_frames)
					control_state->zoom_hold_frame_count++;
			}
			else
			{
				if (control_state->is_zoom_held && control_state->zoom_hold_frame_count > k_zoom_restore_after_frames)
					control_state->desired_zoom_level = control_state->previous_zoom_level;
				control_state->is_zoom_held = false;
			}
		}
		else
		{
			control_state->desired_zoom_level = NONE;
			control_state->is_zoom_held = false;
		}

		if (!g_camera_modes.entries[player_record->user_index].blocks_look)
			player_control_apply_look_delta(player_record->user_index, input_sample.yaw_delta, input_sample.pitch_delta);
		if (unit->parent_index == NONE)
		{
			// If the profile asks for it, a player on foot gets can_recenter_pitch after enough frames
			// of forward or backward input above half strength, with no aim assist and a pitch delta below
			// 0.0001 radians. player_control_apply_look_delta can then pull the view back to level.
			// Recentering uses the previous frame's movement. Any negative pitch delta passes the test.
			bool is_recentering_enabled = false;
			if ((bool)g_player_slots[player_record->controller_index].signed_in)
				is_recentering_enabled = (bool)g_player_slots[player_record->controller_index].settings.recenter_pitch;
			if (is_recentering_enabled &&
				(real)fabs((double)control_state->movement.i) > k_recenter_movement_threshold &&
				input_sample.pitch_delta < k_recenter_pitch_threshold && !control_state->has_aim_assist)
			{
				long next_frame_count = control_state->recenter_frame_count + 1;
				if (next_frame_count < 0)
					next_frame_count = 0;
				else if (next_frame_count > k_maximum_hold_frames)
					next_frame_count = k_maximum_hold_frames;
				control_state->recenter_frame_count = (char)next_frame_count;
				control_state->can_recenter_pitch =
					(short)(char)next_frame_count > input_context.control_settings->recenter_delay_frames;
			}
			else
			{
				control_state->recenter_frame_count = 0;
				control_state->can_recenter_pitch = false;
			}
		}
		else
			control_state->can_recenter_pitch = false;

		// The first test is always true; it stays here to match the original's code.
		// Online play blocks the lower-weapon toggle.
		if ((byte *)g_current_game + offsetof(s_current_game, game_mode) &&
			g_current_game->network_session_type_plus_one != k_online_session_type_plus_one)
		{
			// Toggle the lowered pose on a new press. Attacks clear the toggle.
			bool toggle = false;
			if (request_flags & (long)k_input_lower_weapon)
			{
				if (!control_state->is_lower_button_held)
				{
					toggle = true;
					control_state->is_lower_button_held = true;
				}
			}
			else
				control_state->is_lower_button_held = false;
			if (toggle)
				control_state->wants_weapon_lowered = !control_state->wants_weapon_lowered;
			if ((input_sample.action_buttons & k_raise_weapon_on_melee_or_fire) ||
				(input_sample.action_buttons & k_other_raise_weapon_buttons))
				control_state->wants_weapon_lowered = false;
			if (control_state->wants_weapon_lowered && unit->parent_index == NONE)
				input_sample.action_buttons |= k_biped_lower_weapon;
		}
	}

	// The control state saves the current targets and inputs for the next frame.
	player_find_interaction_target(acting_player_index, &control_state->interaction_targets);
	memcpy(&control_state->aim_target, &input_sample.aim_target, sizeof(control_state->aim_target));
	control_state->action_buttons = input_sample.action_buttons;
	control_state->interaction_flags = input_sample.interaction_flags;
	control_state->movement = input_sample.movement;
	control_state->main_fire_pressure = input_sample.main_fire_pressure;
	control_state->offhand_fire_pressure = input_sample.offhand_fire_pressure;
	if (control_state->unit_index != NONE)
	{
		s_object_header_datum *header =
			(s_object_header_datum *)g_object_headers->data + (control_state->unit_index & k_object_pool_index_mask);
		if ((1 << header->type) & k_object_biped_flag)
		{
			s_biped_record *biped = (s_biped_record *)header->object;

			// A biped can ask the view to follow its aim for one frame. The cast lets the helper write
			// yaw and pitch together.
			if ((bool)((biped->biped_flags >> (long)_biped_copy_aim_to_view_bit) & 1))
			{
				vector3f_get_yaw_and_pitch((vector2f *)&control_state->facing, &biped->aim_direction);
				control_state->facing_yaw = (real)fmod((double)(control_state->facing_yaw + k_unit_full_turn),
					k_angle_wrap_period);
				control_state->facing_pitch = (real)fmod((double)(control_state->facing_pitch + k_pitch_wrap_bias),
					k_angle_wrap_period) - k_unit_half_turn;
				biped->biped_flags &= ~(long)k_biped_copy_aim_to_view;
			}
		}
	}

	// The simulation receives the same selection and targets. Again one long carries the version and both slots.
	player_control_action_set_defaults(action);
	action->facing_yaw = control_state->facing_yaw;
	action->facing_pitch = control_state->facing_pitch;
	action->flags = control_state->interaction_flags;
	action->buttons = control_state->action_buttons;
	action->desired_weapons.bits = *(long *)&control_state->weapon_set_identifier;
	action->next_grenade_index = control_state->next_grenade_index;
	action->desired_zoom_level = control_state->desired_zoom_level;
	action->throttle_i = control_state->movement.i;
	action->throttle_j = control_state->movement.j;
	action->main_weapon_pressure = control_state->main_fire_pressure;
	action->offhand_weapon_pressure = control_state->offhand_fire_pressure;
	action->target = control_state->interaction_targets;

	// s_aim_target has the same layout as the action from target_object_index to the end of targeting_weights.
	memcpy(&action->target_object_index, &control_state->aim_target, sizeof(control_state->aim_target));
}
