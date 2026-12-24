// @flags /O2 /arch:SSE /Gr
/* How the update of a tick and its parts travel between the machines of a synchronous network game: the
   actions of the players and the changes to the list of players are packed into as few bits as they need,
   read back and checked. Two actions can also be compared at the precision they are sent with. */

#include "base_definitions.h"
#include <math.h>
#include "network_message_types.h"

/* the values of a player action that are sent with less precision, and so are compared here */
struct s_simulation_quantized_state
{
	long unknown00;
	real facing_yaw;
	real facing_pitch;
	real move_forward;
	real move_left;
	real main_fire_pressure;
	real offhand_fire_pressure;
	byte unknown1c[0x50 - 0x1c];
	real primary_score;
	real secondary_score;
};

// Compares the angles, movement, trigger pressures and targeting scores of two actions. If each differs by
// less than one step of its encoding (see player_action_encode), action takes the values of new_action. The
// yaw is also compared across the full turn. Other fields, such as the buttons, are not looked at.
// @retail 0x87830
bool player_action_copy_if_close(s_player_action *new_action, s_player_action *action)
{
	s_simulation_quantized_state *state = (s_simulation_quantized_state *)action;
	s_simulation_quantized_state const *update = (s_simulation_quantized_state const *)new_action;
	bool result;
	real difference = (real)fabs(state->facing_yaw - update->facing_yaw);
	if ((0.00076708407f > difference || 0.00076708407f > (real)fabs(difference - 6.2831855f)) &&
		0.0015343555f > (real)fabs(state->facing_pitch - update->facing_pitch) &&
		0.06666667f > (real)fabs(state->move_forward - update->move_forward) &&
		0.06666667f > (real)fabs(state->move_left - update->move_left) &&
		0.032258064f > (real)fabs(state->main_fire_pressure - update->main_fire_pressure) &&
		0.032258064f > (real)fabs(state->offhand_fire_pressure - update->offhand_fire_pressure) &&
		0.06666667f > (real)fabs(state->primary_score - update->primary_score) &&
		0.06666667f > (real)fabs(state->secondary_score - update->secondary_score))
	{
		result = true;
		state->facing_yaw = update->facing_yaw;
		state->facing_pitch = update->facing_pitch;
		state->move_forward = update->move_forward;
		state->move_left = update->move_left;
		state->main_fire_pressure = update->main_fire_pressure;
		state->offhand_fire_pressure = update->offhand_fire_pressure;
		state->primary_score = update->primary_score;
		state->secondary_score = update->secondary_score;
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

byte player_properties_decode(s_bitstream *stream, void *destination);
void player_properties_encode(s_bitstream *stream, const void *source);

// Writes a player update to a bit stream: slot, key, type and what the type needs. Types 3 (updated) and 4
// carry the player's properties, type 1 (two players swap slots) the other player.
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

/* A player action (s_player_action), as it is packed. first and second are the trigger pressures of the two
   weapons. index is the number of the weapon choice, weapon and grenade are the weapon slots for the two
   hands, slot is the next grenade type and seat the zoom level; -1 means no change in all five. target_type
   is the kind of thing that the player aims at, 0 for none, and target its index; some kinds also have a
   slot or a byte. The aim fields are the object and marker that the targeting scores are for. */
struct s_action_codec_view
{
 dword control;
 real yaw, pitch;
 real forward, strafe, first, second;
 word flags;
 short index;
 signed char weapon, grenade;
 short slot, seat;
 byte unknown26[2];
 short target_type;
 union { short target_slot; byte target_byte; };
 long target;
 long melee_target_index;
 long aim_target_index;
 long aim_marker_index;
 long player;
 byte unknown40[12];
 short aim_target_flags;
 byte unknown4e[2];
 real primary_aim_strength;
 real secondary_aim_strength;
 byte unknown58[4];
};
void player_action_initialize(s_player_action *action);
bool player_action_input_has_valid_values(const s_player_action *action);

/* the real that a quantized value stands for; 0 to maximum are spread evenly from low to high */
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
 s_action_codec_view *result = (s_action_codec_view *)action;
 player_action_clear_before_decode(action);
 result->control = bitstream_read_number(stream, 32);
 result->flags = (word)bitstream_read_number(stream, 9);
 result->yaw = action_decode_real(bitstream_read_number(stream, 13), 8191, 0.0f, 6.2831855f);
 result->pitch = action_decode_real(bitstream_read_number(stream, 12), 4095, -3.1415927f, 3.1415927f);
 result->forward = action_decode_real(bitstream_read_number(stream, 5), 30, -1.0f, 1.0f);
 result->strafe = action_decode_real(bitstream_read_number(stream, 5), 30, -1.0f, 1.0f);
 result->first = action_decode_real(bitstream_read_number(stream, 5), 31, 0.0f, 1.0f);
 result->second = action_decode_real(bitstream_read_number(stream, 5), 31, 0.0f, 1.0f);
 result->index = (short)(bitstream_read_number(stream, 5) - 1);
 result->weapon = (signed char)(bitstream_read_number(stream, 3) - 1);
 result->grenade = (signed char)(bitstream_read_number(stream, 3) - 1);
 result->slot = (short)(bitstream_read_number(stream, 2) - 1);
 result->seat = (short)(bitstream_read_number(stream, 2) - 1);
 result->target_type = (short)bitstream_read_number(stream, 4);
 if (result->target_type)
 {
  result->target = bitstream_read_number(stream, 32);
  switch (result->target_type)
  {
  case 4:
  case 5:
  case 6: result->target_slot = (short)bitstream_read_number(stream, 5); break;
  case 1:
  case 7: result->target_byte = (byte)bitstream_read_number(stream, 4); break;
  }
 }
 else
  result->target = NONE;
 if (bitstream_read_flag(stream))
  result->melee_target_index = bitstream_read_number(stream, 32);
 else
  result->melee_target_index = NONE;
 if (bitstream_read_flag(stream))
 {
  result->primary_aim_strength = action_decode_real(bitstream_read_number(stream, 4), 15, 0.0f, 1.0f);
  result->secondary_aim_strength = action_decode_real(bitstream_read_number(stream, 4), 15, 0.0f, 1.0f);
  result->aim_target_flags = (short)bitstream_read_number(stream, 2);
  result->aim_target_index = bitstream_read_number(stream, 32);
  if (result->aim_target_index != NONE && bitstream_read_flag(stream))
   result->aim_marker_index = bitstream_read_number(stream, 5);
 }
 if (bitstream_read_flag(stream))
 {
  long index = bitstream_read_number(stream, 4);
  long player = NONE;
  if (index != NONE)
   player = (*(short *)(g_player_records->data + g_player_records->size * index) << 16) | index;
  result->player = player;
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

/* the same as stream_write_checked; a separate function matches the original's code */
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
 s_action_codec_view *input = (s_action_codec_view *)action;
 bitstream_write_number(stream, input->control, 32);
 stream_write_checked(stream, input->flags, 9);
 bitstream_write_number(stream, action_round(input->yaw * 1303.6380615234375f), 13);
 bitstream_write_number(stream, action_round((input->pitch - -3.1415927f) * 651.739501953125f), 12);
 bitstream_write_number(stream, action_round((input->forward - -1.0f) * 15.0f), 5);
 bitstream_write_number(stream, action_round((input->strafe - -1.0f) * 15.0f), 5);
 bitstream_write_number(stream, action_round(input->first * 31.0f), 5);
 bitstream_write_number(stream, action_round(input->second * 31.0f), 5);
 stream_write_checked(stream, input->index + 1, 5);
 stream_write_checked(stream, input->weapon + 1, 3);
 stream_write_checked(stream, input->grenade + 1, 3);
 stream_write_checked(stream, input->slot + 1, 2);
 stream_write_checked(stream, input->seat + 1, 2);
 stream_write_range_checked(stream, input->target_type, 4);
 if (input->target_type)
 {
  bitstream_write_number(stream, input->target, 32);
  switch (input->target_type)
  {
  case 4:
  case 5:
  case 6: stream_write_range_checked(stream, input->target_slot, 5); break;
  case 1:
  case 7: stream_write_range_checked(stream, input->target_byte, 4); break;
  }
 }
 stream_write_bit(stream, input->melee_target_index != NONE);
 if (input->melee_target_index != NONE)
  bitstream_write_number(stream, input->melee_target_index, 32);
 if (input->primary_aim_strength > 0.0f || input->secondary_aim_strength > 0.0f || (input->aim_target_flags & 1) || input->aim_target_index != NONE)
 {
  stream_write_bit(stream, true);
  real first = input->primary_aim_strength > 0.0f ? input->primary_aim_strength : 0.0f;
  real second = input->secondary_aim_strength > 0.0f ? input->secondary_aim_strength : 0.0f;
  bitstream_write_number(stream, action_round(first * 15.0f), 4);
  bitstream_write_number(stream, action_round(second * 15.0f), 4);
  stream_write_checked(stream, input->aim_target_flags, 2);
  bitstream_write_number(stream, input->aim_target_index, 32);
  if (input->aim_target_index != NONE)
  {
   stream_write_bit(stream, input->aim_marker_index != NONE);
   if (input->aim_marker_index != NONE)
    stream_write_checked(stream, input->aim_marker_index, 5);
  }
 }
 else
  stream_write_bit(stream, false);
 stream_write_bit(stream, input->player != NONE);
 if (input->player != NONE)
  stream_write_checked(stream, input->player & 0xffff, 4);
}


/* the machines in the game: a bit for each, and their addresses */
struct s_simulation_machine_list
{
 dword mask;
 byte addresses[16][6];
};
void simulation_write_machines(s_bitstream *stream, const s_simulation_machine_list *machines);
bool simulation_read_machines(s_bitstream *stream, s_simulation_machine_list *machines);

// Writes the update of a tick (0x4048 bytes) to a bit stream. The offsets of its parts are:
//   0       its number
//   8       a mask of the players with an action, then the 16 actions
//   0xdd0   whether the machines changed, then the machines
//   0xe38   the number of player updates, sent in 5 bits, then the updates
//   0x403c  whether clients are to run the callbacks of a save
//   0x4040  the game time, then the random seed
// The control states of the actors, between the actions and the machines, are not sent.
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
