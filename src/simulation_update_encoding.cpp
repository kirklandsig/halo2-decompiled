// @flags /O2 /arch:SSE /Gr
/* Machines in a synchronous game exchange tick updates with player actions and changes to the lists of
   machines and players. This code packs and checks the updates and compares actions at the precision
   used to send them. */

#include "base_definitions.h"
#include <math.h>
#include "network_message_types.h"
#include "simulation_update_encoding.h"
#include "network_session_codecs.h"
#include "player_lifecycle.h"
#include "simulation_position_encoding.h"

// Compares the angles, movement, trigger pressures and targeting scores of two actions. If each differs by
// less than one step of its encoding (see player_action_encode), action takes the values of new_action. The
// yaw is also compared across the full turn. Other fields, such as the buttons, are not looked at.
// @retail 0x87830
bool player_action_copy_if_close(s_player_action *new_action, s_player_action *action)
{
	s_player_action *state = action;
	s_player_action const *update = new_action;
	bool result;
	real difference = (real)fabs(state->facing_yaw - update->facing_yaw);
	if ((0.00076708407f > difference || 0.00076708407f > (real)fabs(difference - 6.2831855f)) &&
		0.0015343555f > (real)fabs(state->facing_pitch - update->facing_pitch) &&
		0.06666667f > (real)fabs(state->throttle_i - update->throttle_i) &&
		0.06666667f > (real)fabs(state->throttle_j - update->throttle_j) &&
		0.032258064f > (real)fabs(state->main_weapon_pressure - update->main_weapon_pressure) &&
		0.032258064f > (real)fabs(state->offhand_weapon_pressure - update->offhand_weapon_pressure) &&
		0.06666667f > (real)fabs(state->targeting_weights.primary_score - update->targeting_weights.primary_score) &&
		0.06666667f > (real)fabs(state->targeting_weights.secondary_score - update->targeting_weights.secondary_score))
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

#include "simulation_view_records.h"
#include "bitstream.h"
#include <string.h>

// Every update identifies the player by slot and key. A swap (type 1) identifies both players.
// Types 3 and 4 carry properties. Type 3 also identifies the machine and controllers for a player
// still in the game.
// @retail 0x87930
void simulation_player_update_encode(s_bitstream *stream, const s_simulation_player_update *update)
{
	stream_write_checked(stream, update->player_index, 4);
	bitstream_write_buffer(stream, update->key, 96);
	stream_write_checked(stream, update->type, 3);
	if (update->type == 3)
	{
		stream_write_bit(stream, update->has_left_game);
		if (!update->has_left_game)
		{
			bitstream_write_buffer(stream, &update->machine, 48);
			stream_write_checked(stream, update->controller_index, 2);
			stream_write_checked(stream, update->gamepad_index, 2);
		}
	}
	if (update->type == 3 || update->type == 4)
		player_properties_encode(stream, update->configuration);
	if (update->type == 1)
	{
		stream_write_checked(stream, update->other_player_index, 4);
		bitstream_write_buffer(stream, update->other_key, 96);
	}
}

// Reads a player update from a bit stream. Returns false if a value is out of range or a player would swap
// slots with itself.
// @retail 0x87ac0
bool simulation_player_update_decode(s_bitstream *stream, s_simulation_player_update *update)
{
	bool result = true;
	update->player_index = bitstream_read_number(stream, 4);
	bitstream_read_buffer(stream, update->key, 96);
	update->type = bitstream_read_number(stream, 3);
	if (update->player_index < 0 || update->player_index >= 16 || update->type < 0 || update->type >= 5)
		goto failed;
	if (update->type == 3)
	{
		update->has_left_game = bitstream_read_flag(stream);
		if (!update->has_left_game)
		{
			bitstream_read_buffer(stream, &update->machine, 48);
			update->controller_index = bitstream_read_number(stream, 2);
			update->gamepad_index = bitstream_read_number(stream, 2);
			result = update->controller_index >= 0 && update->controller_index < 4 &&
				update->gamepad_index >= 0 && update->gamepad_index < 4;
		}
		else
		{
			memset(&update->machine, 0, sizeof(update->machine));
			update->controller_index = NONE;
			update->gamepad_index = NONE;
		}
	}
	if (update->type == 3 || update->type == 4)
		result = result && player_properties_decode(stream, update->configuration);
	if (update->type == 1)
	{
		update->other_player_index = bitstream_read_number(stream, 4);
		bitstream_read_buffer(stream, update->other_key, 96);
		if (!result || update->other_player_index < 0 || update->other_player_index >= 16 ||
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

#include "globals.h"

/* Codes from 0 to maximum are spaced evenly from low to high. Larger codes also decode to high. */
static __forceinline real action_decode_real(long value, long maximum, real low, real high)
{
 real result;
 if (value == 0)
  result = low;
 else if (value >= maximum)
  result = high;
 else
  result = ((real)(maximum - value) * low + (real)value * high) * (1.0f / (real)maximum);
 return result;
}

// The separate function and the pragmas match the original's code.
#pragma inline_depth(0)
static __forceinline void player_action_clear_before_decode(s_player_action *action)
{
 player_action_initialize(action);
}
#pragma inline_depth(8)

// Reads a player action from a bit stream and returns whether it is valid. The aimed player is sent as an
// index, and the salt comes from this machine's own player records.
// @retail 0x874c0
byte player_action_decode(s_bitstream *stream, s_player_action *action)
{
 s_player_action *result = action;
 player_action_clear_before_decode(action);
 result->buttons = bitstream_read_number(stream, 32);
 result->flags = (word)bitstream_read_number(stream, 9);
 result->facing_yaw = action_decode_real(bitstream_read_number(stream, 13), 8191, 0.0f, 6.2831855f);
 result->facing_pitch = action_decode_real(bitstream_read_number(stream, 12), 4095, -3.1415927f, 3.1415927f);
 result->throttle_i = action_decode_real(bitstream_read_number(stream, 5), 30, -1.0f, 1.0f);
 result->throttle_j = action_decode_real(bitstream_read_number(stream, 5), 30, -1.0f, 1.0f);
 result->main_weapon_pressure = action_decode_real(bitstream_read_number(stream, 5), 31, 0.0f, 1.0f);
 result->offhand_weapon_pressure = action_decode_real(bitstream_read_number(stream, 5), 31, 0.0f, 1.0f);
 result->weapon_set_identifier = (short)(bitstream_read_number(stream, 5) - 1);
 result->signed_weapon_index = (signed char)(bitstream_read_number(stream, 3) - 1);
 result->signed_offhand_index = (signed char)(bitstream_read_number(stream, 3) - 1);
 result->next_grenade_index = (short)(bitstream_read_number(stream, 2) - 1);
 result->desired_zoom_level = (short)(bitstream_read_number(stream, 2) - 1);
 result->target.reference.kind = (short)bitstream_read_number(stream, 4);
 if (result->target.reference.kind)
 {
  result->target.reference.index = bitstream_read_number(stream, 32);
  switch (result->target.reference.kind)
  {
  case 4:
  case 5:
  case 6: result->target.reference.slot = (short)bitstream_read_number(stream, 5); break;
  case 1:
  case 7: result->target.reference.value = (byte)bitstream_read_number(stream, 4); break;
  }
 }
 else
  result->target.reference.index = NONE;
 if (bitstream_read_flag(stream))
  result->target.melee_target_index = bitstream_read_number(stream, 32);
 else
  result->target.melee_target_index = NONE;
 if (bitstream_read_flag(stream))
 {
  result->targeting_weights.primary_score = action_decode_real(bitstream_read_number(stream, 4), 15, 0.0f, 1.0f);
  result->targeting_weights.secondary_score = action_decode_real(bitstream_read_number(stream, 4), 15, 0.0f, 1.0f);
  result->targeting_weights.signed_flags = (short)bitstream_read_number(stream, 2);
  result->target_object_index = bitstream_read_number(stream, 32);
  if (result->target_object_index != NONE && bitstream_read_flag(stream))
   result->target_marker_index = bitstream_read_number(stream, 5);
 }
 if (bitstream_read_flag(stream))
 {
  long index = bitstream_read_number(stream, 4);
  long player = NONE;
  if (index != NONE)
   player = (*(short *)(g_player_records->data + g_player_records->size * index) << 16) | index;
  result->aimed_player_index = player;
 }
 return player_action_input_has_valid_values(action) != false;
}

static __forceinline long action_round(real value)
{
 long result;
 __asm { fld value }
 __asm { fistp result }
 return result;
}

/* This separate copy of stream_write_checked matches the original's code. */
static __forceinline void stream_write_range_checked(s_bitstream *stream, dword value, long bits)
{
 if (bits < 32 && value >= (dword)(1 << bits))
 {
  char message[256];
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
 bitstream_write_number(stream, input->buttons, 32);
 stream_write_checked(stream, input->flags, 9);
 bitstream_write_number(stream, action_round(input->facing_yaw * 1303.6380615234375f), 13);
 bitstream_write_number(stream, action_round((input->facing_pitch - -3.1415927f) * 651.739501953125f), 12);
 bitstream_write_number(stream, action_round((input->throttle_i - -1.0f) * 15.0f), 5);
 bitstream_write_number(stream, action_round((input->throttle_j - -1.0f) * 15.0f), 5);
 bitstream_write_number(stream, action_round(input->main_weapon_pressure * 31.0f), 5);
 bitstream_write_number(stream, action_round(input->offhand_weapon_pressure * 31.0f), 5);
 stream_write_checked(stream, input->weapon_set_identifier + 1, 5);
 stream_write_checked(stream, input->signed_weapon_index + 1, 3);
 stream_write_checked(stream, input->signed_offhand_index + 1, 3);
 stream_write_checked(stream, input->next_grenade_index + 1, 2);
 stream_write_checked(stream, input->desired_zoom_level + 1, 2);
 stream_write_range_checked(stream, input->target.reference.kind, 4);
 if (input->target.reference.kind)
 {
  bitstream_write_number(stream, input->target.reference.index, 32);
  switch (input->target.reference.kind)
  {
  case 4:
  case 5:
  case 6: stream_write_range_checked(stream, input->target.reference.slot, 5); break;
  case 1:
  case 7: stream_write_range_checked(stream, input->target.reference.value, 4); break;
  }
 }
 stream_write_bit(stream, input->target.melee_target_index != NONE);
 if (input->target.melee_target_index != NONE)
  bitstream_write_number(stream, input->target.melee_target_index, 32);
 if (input->targeting_weights.primary_score > 0.0f || input->targeting_weights.secondary_score > 0.0f || (input->targeting_weights.signed_flags & 1) || input->target_object_index != NONE)
 {
  stream_write_bit(stream, true);
  real first = input->targeting_weights.primary_score > 0.0f ? input->targeting_weights.primary_score : 0.0f;
  real second = input->targeting_weights.secondary_score > 0.0f ? input->targeting_weights.secondary_score : 0.0f;
  bitstream_write_number(stream, action_round(first * 15.0f), 4);
  bitstream_write_number(stream, action_round(second * 15.0f), 4);
  stream_write_checked(stream, input->targeting_weights.signed_flags, 2);
  bitstream_write_number(stream, input->target_object_index, 32);
  if (input->target_object_index != NONE)
  {
   stream_write_bit(stream, input->target_marker_index != NONE);
   if (input->target_marker_index != NONE)
    stream_write_checked(stream, input->target_marker_index, 5);
  }
 }
 else
  stream_write_bit(stream, false);
 stream_write_bit(stream, input->aimed_player_index != NONE);
 if (input->aimed_player_index != NONE)
  stream_write_checked(stream, input->aimed_player_index & 0xffff, 4);
}


/* Each set bit marks a machine whose address belongs in the list. */
struct s_simulation_machine_list
{
 dword mask;
 byte addresses[16][6];
};

/* In the tick buffer, the tick number starts at 0 and the player mask at 8 precedes 16 action slots.
   Machine changes start at 0xdd0 and player updates at 0xe38. The save callback flag at 0x403c tells
   clients to run the callbacks. Game time and the random seed follow at 0x4040 and 0x4044. */

// Sends only the actions selected by the player mask and includes the machine list only on change.
// The player update count takes five bits despite space for 64 entries. The running flag and actor
// controls stay local. See simulation_world_and_updates.cpp for the 0x4048-byte tick layout.
// @retail 0x87d00
void simulation_update_encode(s_bitstream *stream, void *message)
{
 byte *block = (byte *)message;
 stream_write_checked(stream, *(dword *)block, 32);
 stream_write_checked(stream, *(dword *)(block + 8), 16);
 for (long i = 0; i < 16; i++)
  if (*(dword *)(block + 8) & (1 << i))
   player_action_encode(stream, (s_player_action *)(block + 0xc + i * 0x5c));
 stream_write_bit(stream, *(bool *)(block + 0xdd0));
 if (*(bool *)(block + 0xdd0))
  simulation_write_machines(stream, (s_simulation_machine_list *)(block + 0xdd4));
 stream_write_checked(stream, *(dword *)(block + 0xe38), 5);
 for (long j = 0; j < *(long *)(block + 0xe38); j++)
  simulation_player_update_encode(stream, (s_simulation_player_update *)(block + 0xe3c + j * 0xc8));
 stream_write_bit(stream, *(bool *)(block + 0x403c));
 stream_write_checked(stream, *(dword *)(block + 0x4040), 32);
 stream_write_checked(stream, *(dword *)(block + 0x4044), 32);
}

// Reads the update of a tick from a bit stream. Returns false if a part is not valid or the stream ended
// early.
// @retail 0x87e90
bool simulation_update_decode(s_bitstream *stream, void *message)
{
 byte *block = (byte *)message;
 bool result = true;
 *(dword *)block = bitstream_read_number(stream, 32);
 *(dword *)(block + 8) = bitstream_read_number(stream, 16);
 for (long i = 0; i < 16; i++)
  if (*(dword *)(block + 8) & (1 << i))
   if (result && player_action_decode(stream, (s_player_action *)(block + 0xc + i * 0x5c))) result = true; else result = false;
 *(bool *)(block + 0xdd0) = stream_read_bit(stream);
 if (*(bool *)(block + 0xdd0))
  if (result && simulation_read_machines(stream, (s_simulation_machine_list *)(block + 0xdd4))) result = true; else result = false;
 *(long *)(block + 0xe38) = bitstream_read_number(stream, 5);
 if (*(long *)(block + 0xe38) >= 0 && *(long *)(block + 0xe38) <= 64)
 {
  for (long j = 0; j < *(long *)(block + 0xe38); j++)
   if (result && simulation_player_update_decode(stream, (s_simulation_player_update *)(block + 0xe3c + j * 0xc8))) result = true; else result = false;
 }
 else
  result = false;
 *(bool *)(block + 0x403c) = stream_read_bit(stream);
 *(dword *)(block + 0x4040) = bitstream_read_number(stream, 32);
 *(dword *)(block + 0x4044) = bitstream_read_number(stream, 32);
 result = result && !stream_overflowed(stream) && *(long *)(block + 0x4040) >= 0 && *(long *)block >= 0;
 return result;
}
