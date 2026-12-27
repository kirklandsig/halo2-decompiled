// @flags /O2 /arch:SSE /Gr
/* Machines in a synchronous game exchange tick updates with player actions and changes to the lists of
   machines and players. This code packs and checks the updates and compares actions at the precision
   used to send them. Start with simulation_update_encode and simulation_update_decode at the end. */

#include "data_array.h"
#include "simulation_update_encoding.h"
#include "bitstream.h"
#include "globals.h"
#include "network_message_types.h"
#include "network_session_codecs.h"
#include "network_session_messages.h"
#include "player_datum.h"
#include "player_interaction.h"
#include "player_lifecycle.h"
#include "simulation_position_encoding.h"
#include "simulation_view_records.h"
#include "unit_object_type.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

// The sizes of the fields in the stream.
enum
{
	k_tick_player_change_bits = 3,
	k_tick_player_update_count_bits = 5,
	k_action_flag_bits = 9,
	k_yaw_bits = 13,
	k_pitch_bits = 12,
	k_throttle_bits = 5,
	k_pressure_bits = 5,
	k_weapon_set_bits = 5,
	k_weapon_index_bits = 3,
	k_grenade_index_bits = 2,
	k_zoom_level_bits = 2,
	k_interaction_kind_bits = 4,
	k_interaction_seat_bits = 5,
	k_interaction_pickup_bits = 4,
	k_target_score_bits = 4,
	k_target_flag_bits = 2,
	k_target_marker_bits = 5,
	k_range_message_capacity = k_stream_message_capacity
};

// The largest code of each quantized value. The two movement axes (throttle) stop one code short of what their bits
// can hold, so that zero lies exactly in the middle.
enum
{
	k_yaw_max_code = 8191,
	k_pitch_max_code = 4095,
	k_throttle_max_code = 30,
	k_pressure_max_code = 31,
	k_target_score_max_code = 15
};

#define k_yaw_step 0.0007670841f
#define k_pitch_step 0.0015343555f
#define k_throttle_step 0.06666667f
#define k_pressure_step 0.032258064f
#define k_target_score_step 0.06666667f
#define k_yaw_codes_per_radian 1303.6381f
#define k_pitch_codes_per_radian 651.7395f
#define k_throttle_scale 15.0f
#define k_pressure_scale 31.0f
#define k_target_score_scale 15.0f

// Copies the angles, movement, trigger pressures and targeting scores from new_action to action and
// returns true if every difference is less than one step of its encoding (see player_action_encode).
// Otherwise it returns false and leaves action unchanged. The yaw comparison allows for a full turn.
// The comparison and copy ignore other fields, including the buttons.
// @retail 0x87830
bool player_action_copy_if_close(s_player_action *new_action, s_player_action *action)
{
	s_player_action *state = action;
	s_player_action const *update = new_action;
	bool result;
	real yaw_difference = (real)fabs(state->facing_yaw - update->facing_yaw);
	if ((k_yaw_step > yaw_difference || k_yaw_step > (real)fabs(yaw_difference - k_unit_full_turn)) &&
		k_pitch_step > (real)fabs(state->facing_pitch - update->facing_pitch) &&
		k_throttle_step > (real)fabs(state->throttle_i - update->throttle_i) &&
		k_throttle_step > (real)fabs(state->throttle_j - update->throttle_j) &&
		k_pressure_step > (real)fabs(state->main_weapon_pressure - update->main_weapon_pressure) &&
		k_pressure_step > (real)fabs(state->offhand_weapon_pressure - update->offhand_weapon_pressure) &&
		k_target_score_step > (real)fabs(state->targeting_weights.primary_score - update->targeting_weights.primary_score) &&
		k_target_score_step > (real)fabs(state->targeting_weights.secondary_score - update->targeting_weights.secondary_score))
	{
		result = true;
		state->facing_yaw = update->facing_yaw;
		state->facing_pitch = update->facing_pitch;
		state->throttle_i = update->throttle_i;
		state->throttle_j = update->throttle_j;
		state->main_weapon_pressure = update->main_weapon_pressure;
		state->offhand_weapon_pressure = update->offhand_weapon_pressure;
		state->targeting_weights.primary_score = update->targeting_weights.primary_score;
		state->targeting_weights.secondary_score = update->targeting_weights.secondary_score;
	}
	else
	{
		result = false;
	}
	return result;
}

// Writes a player update to a bit stream. Adding or reconfiguring a player includes the configuration.
// Adding a player still in the game also includes the machine, user slot and gamepad.
// A swap identifies both slots, with a zero key for an empty slot.
// @retail 0x87930
void simulation_player_update_encode(s_bitstream *stream, const s_simulation_player_update *update)
{
	stream_write_checked(stream, update->player_index, k_session_index_bits);
	bitstream_write_buffer(stream, update->key, k_user_id_bits);
	stream_write_checked(stream, update->type, k_tick_player_change_bits);
	if (update->type == _player_change_add)
	{
		stream_write_bit(stream, update->has_left_game);
		if (!update->has_left_game)
		{
			bitstream_write_buffer(stream, &update->machine, k_machine_address_bits);
			stream_write_checked(stream, update->user_index, k_machine_player_slot_bits);
			stream_write_checked(stream, update->controller_index, k_controller_index_bits);
		}
	}
	if (update->type == _player_change_add || update->type == _player_change_configuration)
		player_properties_encode(stream, update->configuration);
	if (update->type == _player_change_swap)
	{
		stream_write_checked(stream, update->other_player_index, k_session_index_bits);
		bitstream_write_buffer(stream, update->other_key, k_user_id_bits);
	}
}

// Reads a player update and returns true if its values pass the range and configuration checks
// and a swap uses two different slots. The caller must check for stream overflow.
// @retail 0x87ac0
bool simulation_player_update_decode(s_bitstream *stream, s_simulation_player_update *update)
{
	bool result = true;
	update->player_index = bitstream_read_number(stream, k_session_index_bits);
	bitstream_read_buffer(stream, update->key, k_user_id_bits);
	update->type = bitstream_read_number(stream, k_tick_player_change_bits);
	if (update->player_index < 0 || update->player_index >= k_variant_player_limit ||
		update->type < 0 || update->type >= k_player_change_type_count)
		goto failed;
	if (update->type == _player_change_add)
	{
		update->has_left_game = bitstream_read_flag(stream);
		if (!update->has_left_game)
		{
			bitstream_read_buffer(stream, &update->machine, k_machine_address_bits);
			update->user_index = bitstream_read_number(stream, k_machine_player_slot_bits);
			update->controller_index = bitstream_read_number(stream, k_controller_index_bits);
			result = update->user_index >= 0 && update->user_index < k_local_player_limit &&
				update->controller_index >= 0 && update->controller_index < k_local_player_limit;
		}
		else
		{
			memset(&update->machine, 0, sizeof(update->machine));
			update->user_index = NONE;
			update->controller_index = NONE;
		}
	}
	if (update->type == _player_change_add || update->type == _player_change_configuration)
		result = result && player_properties_decode(stream, update->configuration);
	if (update->type == _player_change_swap)
	{
		update->other_player_index = bitstream_read_number(stream, k_session_index_bits);
		bitstream_read_buffer(stream, update->other_key, k_user_id_bits);
		if (!result || update->other_player_index < 0 || update->other_player_index >= k_variant_player_limit ||
			update->other_player_index == update->player_index)
			goto failed;
		result = true;
	}
	goto done;
failed:
	result = false;
done:
	return result;
}

/* Turns a code from the stream back into the value it stands for. Codes from 0 to maximum_code are spaced evenly
   from low to high. Larger codes also decode to high. */
static __forceinline real action_decode_real(long code, long maximum_code, real low, real high)
{
	real result;
	if (code == 0)
		result = low;
	else if (code >= maximum_code)
		result = high;
	else
		result = ((real)(maximum_code - code) * low + (real)code * high) * (1.0f / (real)maximum_code);
	return result;
}

// Gives every field of the action its default value. The separate function and the pragmas match the original's code.
#pragma inline_depth(0)
static __forceinline void player_action_clear_before_decode(s_player_action *action)
{
	player_action_initialize(action);
}
#pragma inline_depth(8)

#if GAME_BUILD
/* Tells whether the table of objects has a place for this index, or whether it is NONE. All 32 bits come from another machine,
   and the game looks an object up by the low 16 without a test. */
static bool action_object_has_place(long object_index)
{
	return object_index == NONE ||
		(g_object_headers && (object_index & k_record_pool_index_mask) < g_object_headers->maximum_count);
}
#endif

// Reads a player action and returns whether its values are valid. The caller must check for stream overflow.
// The sender supplies the slot of the player under the aim. The local player record supplies
// the salt, the identifier that forms the high half of the player index.
// @retail 0x874c0
byte player_action_decode(s_bitstream *stream, s_player_action *action)
{
	s_player_action *result = action;
	player_action_clear_before_decode(action);

	// Angles, movement and trigger pressures are evenly spaced codes.
	result->buttons = bitstream_read_number(stream, k_long_bits);
	result->flags = (word)bitstream_read_number(stream, k_action_flag_bits);
	result->facing_yaw = action_decode_real(bitstream_read_number(stream, k_yaw_bits),
		k_yaw_max_code, 0.0f, k_unit_full_turn);
	result->facing_pitch = action_decode_real(bitstream_read_number(stream, k_pitch_bits),
		k_pitch_max_code, -k_unit_half_turn, k_unit_half_turn);
	result->throttle_i = action_decode_real(bitstream_read_number(stream, k_throttle_bits),
		k_throttle_max_code, -1.0f, 1.0f);
	result->throttle_j = action_decode_real(bitstream_read_number(stream, k_throttle_bits),
		k_throttle_max_code, -1.0f, 1.0f);
	result->main_weapon_pressure = action_decode_real(bitstream_read_number(stream, k_pressure_bits),
		k_pressure_max_code, 0.0f, 1.0f);
	result->offhand_weapon_pressure = action_decode_real(bitstream_read_number(stream, k_pressure_bits),
		k_pressure_max_code, 0.0f, 1.0f);

	// Zero decodes to NONE. All other codes are one above the requested value.
	result->weapon_set_identifier = (short)(bitstream_read_number(stream, k_weapon_set_bits) - 1);
	result->weapon_index = (signed char)(bitstream_read_number(stream, k_weapon_index_bits) - 1);
	result->secondary_weapon_index = (signed char)(bitstream_read_number(stream, k_weapon_index_bits) - 1);
	result->next_grenade_index = (short)(bitstream_read_number(stream, k_grenade_index_bits) - 1);
	result->desired_zoom_level = (short)(bitstream_read_number(stream, k_zoom_level_bits) - 1);

	// Seats carry a slot number. Weapon pickups carry a separate set of hand flags.
	result->target.reference.kind = (short)bitstream_read_number(stream, k_interaction_kind_bits);
	if (result->target.reference.kind)
	{
		result->target.reference.index = bitstream_read_number(stream, k_long_bits);
		switch (result->target.reference.kind)
		{
		case _interaction_friendly_occupied_seat:
		case _interaction_available_seat:
		case _interaction_boarding_seat:
			result->target.reference.vehicle_seat_index = (short)bitstream_read_number(stream, k_interaction_seat_bits);
			break;
		case _interaction_weapon:
		case _interaction_objective_weapon:
			result->target.reference.weapon_flags = (byte)bitstream_read_number(stream, k_interaction_pickup_bits);
			break;
		}
	}
	else
		result->target.reference.index = NONE;
	if (bitstream_read_flag(stream))
		result->target.melee_target_index = bitstream_read_number(stream, k_long_bits);
	else
		result->target.melee_target_index = NONE;

	// Absent targeting fields retain the defaults from player_action_initialize.
	if (bitstream_read_flag(stream))
	{
		result->targeting_weights.primary_score = action_decode_real(bitstream_read_number(stream, k_target_score_bits),
			k_target_score_max_code, 0.0f, 1.0f);
		result->targeting_weights.secondary_score = action_decode_real(bitstream_read_number(stream, k_target_score_bits),
			k_target_score_max_code, 0.0f, 1.0f);
		result->targeting_weights.signed_flags = (short)bitstream_read_number(stream, k_target_flag_bits);
		result->target_object_index = bitstream_read_number(stream, k_long_bits);
		if (result->target_object_index != NONE && bitstream_read_flag(stream))
			result->target_marker_index = bitstream_read_number(stream, k_target_marker_bits);
	}

	// Only the slot crosses the network. The local identifier supplies the high half of the index.
	// The identifier is read as a short to match the original's code. A direct field read widens the load.
	if (bitstream_read_flag(stream))
	{
		long player_slot = bitstream_read_number(stream, k_session_index_bits);
		long player_index = NONE;
#if GAME_BUILD
		// The network can run before the game has made its table of players.
		if (!g_player_records)
			return false;
#endif
		if (player_slot != NONE)
			player_index = (*(short *)(g_player_records->data + g_player_records->size * player_slot +
				(long)offsetof(s_player_datum, identifier))
				<< k_record_pool_salt_shift) | player_slot;
		result->aimed_player_index = player_index;
	}
#if GAME_BUILD
	if (!action_object_has_place(result->target.reference.index) || !action_object_has_place(result->target.melee_target_index) ||
		!action_object_has_place(result->target_object_index))
		return false;
#endif
	return player_action_input_has_valid_values(action) != false;
}

// Rounds to a whole number in the current rounding mode of the x87.
static __forceinline long action_round(real value)
{
	long result;
	__asm { fld value }
	__asm { fistp result }
	return result;
}

/* Writes a value in this many bits. An oversized value loses its high bits, and the warning about it is discarded.
   This separate copy of stream_write_checked matches the original's code. */
static __forceinline void stream_write_range_checked(s_bitstream *stream, dword value, long bits)
{
	if (bits < k_long_bits && value >= (dword)(1 << bits))
	{
		char message[k_range_message_capacity];
		message[0] = 0;
		csprintf_256(message, "%u exceeds max value of %u", value, 1 << bits);
	}
	bitstream_write_number(stream, value, bits);
}

// Writes a player action to a bit stream. The yaw (0 to a full turn) takes 13 bits, the pitch (-pi to pi) 12,
// each movement axis (-1 to 1) and each trigger pressure (0 to 1) 5, and each targeting score (0 to 1) 4.
// @retail 0x86f90
void player_action_encode(s_bitstream *stream, s_player_action *action)
{
	s_player_action *input = action;
	bitstream_write_number(stream, input->buttons, k_long_bits);
	stream_write_checked(stream, input->flags, k_action_flag_bits);
	bitstream_write_number(stream, action_round(input->facing_yaw * k_yaw_codes_per_radian), k_yaw_bits);
	bitstream_write_number(stream, action_round((input->facing_pitch - -k_unit_half_turn) * k_pitch_codes_per_radian), k_pitch_bits);
	bitstream_write_number(stream, action_round((input->throttle_i - -1.0f) * k_throttle_scale), k_throttle_bits);
	bitstream_write_number(stream, action_round((input->throttle_j - -1.0f) * k_throttle_scale), k_throttle_bits);
	bitstream_write_number(stream, action_round(input->main_weapon_pressure * k_pressure_scale), k_pressure_bits);
	bitstream_write_number(stream, action_round(input->offhand_weapon_pressure * k_pressure_scale), k_pressure_bits);

	// Reserve zero for NONE in each weapon, grenade and zoom selection.
	stream_write_checked(stream, input->weapon_set_identifier + 1, k_weapon_set_bits);
	stream_write_checked(stream, input->weapon_index + 1, k_weapon_index_bits);
	stream_write_checked(stream, input->secondary_weapon_index + 1, k_weapon_index_bits);
	stream_write_checked(stream, input->next_grenade_index + 1, k_grenade_index_bits);
	stream_write_checked(stream, input->desired_zoom_level + 1, k_zoom_level_bits);

	// The interaction kind determines which extra bits follow its object index.
	stream_write_range_checked(stream, input->target.reference.kind, k_interaction_kind_bits);
	if (input->target.reference.kind)
	{
		bitstream_write_number(stream, input->target.reference.index, k_long_bits);
		switch (input->target.reference.kind)
		{
		case _interaction_friendly_occupied_seat:
		case _interaction_available_seat:
		case _interaction_boarding_seat:
			stream_write_range_checked(stream, input->target.reference.vehicle_seat_index, k_interaction_seat_bits);
			break;
		case _interaction_weapon:
		case _interaction_objective_weapon:
			stream_write_range_checked(stream, input->target.reference.weapon_flags, k_interaction_pickup_bits);
			break;
		}
	}

	// Melee and aim targets are optional and independent.
	stream_write_bit(stream, input->target.melee_target_index != NONE);
	if (input->target.melee_target_index != NONE)
		bitstream_write_number(stream, input->target.melee_target_index, k_long_bits);
	if (input->targeting_weights.primary_score > 0.0f || input->targeting_weights.secondary_score > 0.0f ||
		(input->targeting_weights.signed_flags & k_aim_requires_target) || input->target_object_index != NONE)
	{
		stream_write_bit(stream, true);
		real primary_score = input->targeting_weights.primary_score > 0.0f ? input->targeting_weights.primary_score : 0.0f;
		real secondary_score = input->targeting_weights.secondary_score > 0.0f ? input->targeting_weights.secondary_score : 0.0f;
		bitstream_write_number(stream, action_round(primary_score * k_target_score_scale), k_target_score_bits);
		bitstream_write_number(stream, action_round(secondary_score * k_target_score_scale), k_target_score_bits);
		stream_write_checked(stream, input->targeting_weights.signed_flags, k_target_flag_bits);
		bitstream_write_number(stream, input->target_object_index, k_long_bits);
		if (input->target_object_index != NONE)
		{
			stream_write_bit(stream, input->target_marker_index != NONE);
			if (input->target_marker_index != NONE)
				stream_write_checked(stream, input->target_marker_index, k_target_marker_bits);
		}
	}
	else
		stream_write_bit(stream, false);

	// The receiving machine supplies its own player identifier.
	stream_write_bit(stream, input->aimed_player_index != NONE);
	if (input->aimed_player_index != NONE)
		stream_write_checked(stream, input->aimed_player_index & k_player_slot_mask, k_session_index_bits);
}

// Writes a tick update to a bit stream. Sends only the actions selected by the player mask and includes the machine
// list only on change.
// The player update count takes five bits despite space for 64 entries. The running flag and actor
// controls stay local. See s_simulation_block_data for the tick layout.
// @retail 0x87d00
void simulation_update_encode(s_bitstream *stream, void *message)
{
	s_simulation_block_data *block = (s_simulation_block_data *)message;
	stream_write_checked(stream, block->tick_sequence_bits, k_long_bits);
	stream_write_checked(stream, block->player_mask, k_session_mask_bits);
	for (long player_slot = 0; player_slot < k_variant_player_limit; player_slot++)
		if (block->player_mask & (1 << player_slot))
			player_action_encode(stream, &block->actions[player_slot]);
	stream_write_bit(stream, block->has_machine_changes);
	if (block->has_machine_changes)
		simulation_write_machines(stream, &block->machine_list);
	stream_write_checked(stream, block->player_update_count_bits, k_tick_player_update_count_bits);
	for (long update_index = 0; update_index < block->player_update_count; update_index++)
		simulation_player_update_encode(stream, &block->player_updates[update_index]);
	stream_write_bit(stream, block->run_save_callbacks);
	stream_write_checked(stream, block->game_time_bits, k_long_bits);
	stream_write_checked(stream, block->random_seed, k_long_bits);
}

// Reads a tick update from a bit stream and returns false if the update is invalid or incomplete.
// After an action, machine list or player update fails to decode, skips the remaining decoder calls
// but still reads the individual flags, counts and final tick fields.
// @retail 0x87e90
bool simulation_update_decode(s_bitstream *stream, void *message)
{
	s_simulation_block_data *block = (s_simulation_block_data *)message;
	bool result = true;
	block->tick_sequence_bits = bitstream_read_number(stream, k_long_bits);
	block->player_mask = bitstream_read_number(stream, k_session_mask_bits);
	for (long player_slot = 0; player_slot < k_variant_player_limit; player_slot++)
	{
		if (block->player_mask & (1 << player_slot))
		{
			if (result && player_action_decode(stream, &block->actions[player_slot]))
				result = true;
			else
				result = false;
		}
	}

	block->has_machine_changes = stream_read_bit(stream);
	if (block->has_machine_changes)
	{
		if (result && simulation_read_machines(stream, &block->machine_list))
			result = true;
		else
			result = false;
	}

	block->player_update_count = bitstream_read_number(stream, k_tick_player_update_count_bits);
	if (block->player_update_count >= 0 && block->player_update_count <= k_tick_player_update_capacity)
	{
		for (long update_index = 0; update_index < block->player_update_count; update_index++)
		{
			if (result && simulation_player_update_decode(stream, &block->player_updates[update_index]))
				result = true;
			else
				result = false;
		}
	}
	else
		result = false;

	block->run_save_callbacks = stream_read_bit(stream);
	block->game_time_bits = bitstream_read_number(stream, k_long_bits);
	block->random_seed = bitstream_read_number(stream, k_long_bits);
	result = result && !stream_overflowed(stream) && block->game_time >= 0 && block->tick_sequence >= 0;
	return result;
}
