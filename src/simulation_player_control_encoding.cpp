// @flags /O2 /arch:SSE /Gr
/* Network messages pack player controls, aim targets and motion into a bit stream. Object definitions
   travel as indices into the scenario's list. The steering code adjusts an object's velocities to bring
   it closer to the reported position and orientation. */

#include "base_definitions.h"
#include "globals.h"
#include "bitstream.h"
#include "simulation_player_control_encoding.h"
#include "simulation_position_encoding.h"
#include "simulation_entity_identifier.h"
#include "real_math_validity.h"
#include "object_transforms.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "vector_basis_and_quaternion.h"

typedef long (__stdcall *t_bsearch_compare_function)(const void *, const void *, const void *);
long binary_search_elements(const void *key, const void *base, long count, long element_size, t_bsearch_compare_function compare, const void *context);
/* The search compares definitions by their numeric indices. */
long __stdcall cache_tag_group_compare(void const *a, void const *b, void const *context);

/* The scenario's sorted list of the definitions that messages can name. */
struct s_object_name_scenario_view
{
	byte unknown000[0x3d8];
	long object_name_count;
	long *object_names;
};

// Writes the definition's index in the scenario's sorted list plus one in 9 bits.
// Zero means the definition is absent or missing from the list.
// @retail 0xaa8e0
void scenario_object_name_encode(long object_name, s_bitstream *stream)
{
	long index = NONE;
	if (object_name != NONE)
	{
		long key = object_name;
		s_object_name_scenario_view *scenario = (s_object_name_scenario_view *)g_scenario;
		index = NONE;
		if (scenario && scenario->object_name_count > 0)
			index = binary_search_elements(&key, scenario->object_names, scenario->object_name_count, sizeof(long), cache_tag_group_compare, 0);
	}
	stream_write_checked(stream, index + 1, 9);
}

#include "bitstream_vectors.h"
/* The motion of a player's object. */
struct s_player_motion_state
{
 long identifier;
 vector3f position;
 vector3f forward;
 vector3f up;
 vector3f linear_velocity;
 vector3f angular_velocity;
};

__declspec(noinline) bool motion_state_is_valid(s_player_motion_state const *state);

// Reads the position, axes and velocities of a player's object from a bit stream; false if they are not
// valid. The identifier is that of its simulation entity, 10 bits of index and 4 bits of salt.
// @retail 0xab960
bool simulation_read_player_motion(s_bitstream *stream, s_player_motion_state *state)
{
 long index = bitstream_read_number(stream, 10);
 byte salt = (byte)bitstream_read_number(stream, 4);
 state->identifier = index | ((dword)salt << 28);
 simulation_read_position(stream, (real *)&state->position, 16);
 bitstream_read_forward_and_up(stream, &state->forward, &state->up);
 bitstream_read_direction_and_length(stream, &state->linear_velocity, 0.03f, 350.0f, 10);
 bitstream_read_direction_and_length(stream, &state->angular_velocity, 0.03f, 30.0f, 8);
 bool result;
 if (motion_state_is_valid(state)) result = true;
 else result = false;
 return result;
}

#include <string.h>
/* What a player aims at: the aim strengths of the first and second weapon, the simulation entity of the
   target and the target's marker, NONE for none. */
#include "simulation_aim_target.h"

/* Reads a fraction from 0 to 1 in 4 bits. */
PRIVATE inline real z_read_blend_fraction(s_bitstream *stream)
{
 long value = bitstream_read_number(stream, 4);
 real result;
 if (value == 0) result = 0.0f;
 else if (value >= 15) result = 1.0f;
 else result = ((15 - value) * 0.0f + value * 1.0f) * (1.0f / 15.0f);
 return result;
}

// An absent target leaves both strengths at zero and the entity and marker at NONE.
// For a present target the reader checks only for NONE. The 10 index bits and 4 salt bits
// cannot form that all-ones value.
// @retail 0xab700
bool simulation_read_aim_target(s_bitstream *stream, s_aim_target_result *state)
{
 memset(state, 0, sizeof(*state));
 bool result = true;
 state->entity_identifier = NONE;
 state->marker_index = NONE;
 if (bitstream_read_flag(stream))
 {
  state->primary_strength = z_read_blend_fraction(stream);
  state->secondary_strength = z_read_blend_fraction(stream);
  long index = bitstream_read_number(stream, 10);
  byte salt = (byte)bitstream_read_number(stream, 4);
  state->entity_identifier = index | ((dword)salt << 28);
  result = state->entity_identifier != NONE;
  if (bitstream_read_flag(stream))
   state->marker_index = bitstream_read_number(stream, 5);
 }
 return result;
}

PRIVATE inline void z_write_blend_fraction(s_bitstream *stream, real value)
{
 real scaled = value * 15.0f;
 long quantized;
 __asm
 {
  fld scaled
  fistp quantized
 }
 bitstream_write_number(stream, quantized, 4);
}

// Writes what a player aims at to a bit stream. Without a target or any aim strength it is a single bit, 0.
// @retail 0xab5e0
void simulation_write_aim_target(s_aim_target_result const *state, s_bitstream *stream)
{
#if GAME_BUILD
 // A target with two zero weights means tracking only. Omit gamepad
 // weights that round to two zeros, which the receiver used to ignore.
 bool tracking = state->primary_strength == 0.0f && state->secondary_strength == 0.0f;
 if (state->entity_identifier != NONE && (tracking ||
     PORT_ROUNDED(state->primary_strength * 15.0f) > 0.5f || PORT_ROUNDED(state->secondary_strength * 15.0f) > 0.5f))
#else
 if ((state->primary_strength > 0.0f || state->secondary_strength > 0.0f) && state->entity_identifier != NONE)
#endif
 {
  stream_write_bit(stream, true);
  real first = state->primary_strength > 0.0f ? state->primary_strength : 0.0f;
  real second = state->secondary_strength > 0.0f ? state->secondary_strength : 0.0f;
  z_write_blend_fraction(stream, first);
  z_write_blend_fraction(stream, second);
  simulation_write_entity_identifier(state->entity_identifier, stream);
  bitstream_write_flag(stream, state->marker_index != NONE);
  if (state->marker_index != NONE)
   stream_write_checked(stream, state->marker_index, 5);
 }
 else
  stream_write_bit(stream, false);
}

/* Shortens a vector that is longer than maximum. */
PRIVATE __forceinline void transform_angular_cap(vector3f *vector, real maximum)
{
 real squared = length_sq3f(vector);
 if (squared > maximum * maximum)
 {
  double scale = maximum / sqrt(squared);
  vector->i = (real)(scale * vector->i);
  vector->j = (real)(scale * vector->j);
  vector->k = (real)(scale * vector->k);
 }
}

// Writes the position, axes and velocities of a player's object to a bit stream. The velocities are
// shortened to the longest that the encoding holds, 350 for the linear and 30 for the angular one.
// @retail 0xab7f0
void simulation_write_player_motion(s_bitstream *stream, s_player_motion_state const *state)
{
 simulation_write_entity_identifier(state->identifier, stream);
 simulation_write_position(stream, (real const *)&state->position, 16, false);
 bitstream_write_forward_and_up(stream, &state->forward, &state->up);
 vector3f velocity = state->linear_velocity;
 {
  real first_squared = velocity.i * velocity.i;
  real second_squared = velocity.j * velocity.j;
  real length_squared = (first_squared + second_squared) + velocity.k * velocity.k;
  if (length_squared > 122500.0f)
  {
   real inverse = 350.0f / (real)sqrt(length_squared);
   velocity.i *= inverse;
   velocity.j *= inverse;
   velocity.k *= inverse;
  }
 }
 bitstream_write_direction_and_length(stream, &velocity, 0.03f, 350.0f, 10);
 velocity = state->angular_velocity;
 transform_angular_cap(&velocity, 30.0f);
 bitstream_write_direction_and_length(stream, &velocity, 0.03f, 30.0f, 8);
}

/* Facing angles span 0 to 2 pi horizontally and -pi to pi vertically. Each throttle axis spans -1 to 1.
   The stream carries four flag bits and encodes the two bytes of weapon_set_identifier as one 5-bit value.
   The weapon set, both hand slots and the grenade choice use zero on the stream for -1 in memory. */
struct s_player_input_state
{
 real angles[2];
 real movement[2];
 word flags;
 byte weapon_set_identifier[2];
 char primary_weapon_slot;
 char secondary_weapon_slot;
 short grenade_index;
};

/* The input of a player with the triggers and the aim target. The last of the trigger_and_aim_flags tells
   whether an aim target follows. */
struct s_z_input_packet
{
 s_player_input_state input;
 bool trigger_and_aim_flags[5];
 s_aim_target_result blend;
 bool dry_fire_and_motion[3];
};

/* Reads a number of the given bits and spreads it over lo to hi. maximum is the number that stands for hi.
   The movement uses only 0 to 30 of its 5 bits, so that 15 is exactly 0. */
PRIVATE inline real z_read_input_real(s_bitstream *stream, long bits, long maximum, real lo, real hi)
{
 long value = bitstream_read_number(stream, bits);
 real result;
 if (value == 0) result = lo;
 else if (value >= maximum) result = hi;
 else result = ((maximum - value) * lo + value * hi) * (1.0f / maximum);
 return result;
}

// Reads the controls and optional aim target. The input check rejects invalid facing, movement,
// flags or slot choices, including the same weapon slot selected for both hands.
// @retail 0xab2f0
bool simulation_read_player_control(s_bitstream *stream, s_z_input_packet *state)
{
 memset(state, 0, sizeof(*state));
 bool result = true;
 state->blend.primary_strength = 0.0f;
 state->blend.secondary_strength = 0.0f;
 state->blend.entity_identifier = NONE;
 state->blend.marker_index = NONE;
 state->input.angles[0] = z_read_input_real(stream, 13, 8191, 0.0f, 6.2831854820251465f);
 state->input.angles[1] = z_read_input_real(stream, 12, 4095, -3.1415927410125732f, 3.1415927410125732f);
 state->input.movement[0] = z_read_input_real(stream, 5, 30, -1.0f, 1.0f);
 state->input.movement[1] = z_read_input_real(stream, 5, 30, -1.0f, 1.0f);
 if (bitstream_read_flag(stream)) state->input.flags = (word)bitstream_read_number(stream, 4);
 *(short *)state->input.weapon_set_identifier = (short)(bitstream_read_number(stream, 5) - 1);
 state->input.primary_weapon_slot = (char)(bitstream_read_number(stream, 3) - 1);
 state->input.secondary_weapon_slot = (char)(bitstream_read_number(stream, 3) - 1);
 state->input.grenade_index = (short)(bitstream_read_number(stream, 2) - 1);
 state->trigger_and_aim_flags[0] = bitstream_read_flag(stream);
 state->trigger_and_aim_flags[1] = bitstream_read_flag(stream);
 state->trigger_and_aim_flags[2] = bitstream_read_flag(stream);
 state->trigger_and_aim_flags[3] = bitstream_read_flag(stream);
 state->trigger_and_aim_flags[4] = bitstream_read_flag(stream);
 if (state->trigger_and_aim_flags[4]) result = simulation_read_aim_target(stream, &state->blend) != false;
 state->dry_fire_and_motion[0] = bitstream_read_flag(stream);
 state->dry_fire_and_motion[1] = bitstream_read_flag(stream);
 state->dry_fire_and_motion[2] = bitstream_read_flag(stream);
 if (result && player_input_state_is_valid(&state->input)) return true;
 return false;
}

/* Writes a value as the number of steps above lo; multiplier is the number of steps for 1. */
PRIVATE inline void z_write_input_real(s_bitstream *stream, real value, real lo, real multiplier, long bits)
{
 real scaled = (value - lo) * multiplier;
 long quantized;
 __asm
 {
  fld scaled
  fistp quantized
 }
 bitstream_write_number(stream, quantized, bits);
}

// Writes a player's facing, movement, buttons, weapon choices and aim target to a bit stream, in the order in
// which simulation_read_player_control reads them.
// @retail 0xaaef0
void simulation_write_player_control(s_bitstream *stream, s_z_input_packet const *state)
{
 z_write_input_real(stream, state->input.angles[0], 0.0f, 1303.6380615234375f, 13);
 z_write_input_real(stream, state->input.angles[1], -3.1415927410125732f, 651.739501953125f, 12);
 z_write_input_real(stream, state->input.movement[0], -1.0f, 15.0f, 5);
 z_write_input_real(stream, state->input.movement[1], -1.0f, 15.0f, 5);
 stream_write_bit(stream, state->input.flags != 0);
 if (state->input.flags) stream_write_checked(stream, state->input.flags, 4);
 stream_write_checked(stream, *(short const *)state->input.weapon_set_identifier + 1, 5);
 stream_write_checked(stream, state->input.primary_weapon_slot + 1, 3);
 stream_write_checked(stream, state->input.secondary_weapon_slot + 1, 3);
 stream_write_checked(stream, state->input.grenade_index + 1, 2);
 stream_write_bit(stream, state->trigger_and_aim_flags[0]);
 stream_write_bit(stream, state->trigger_and_aim_flags[1]);
 stream_write_bit(stream, state->trigger_and_aim_flags[2]);
 stream_write_bit(stream, state->trigger_and_aim_flags[3]);
 stream_write_bit(stream, state->trigger_and_aim_flags[4]);
 if (state->trigger_and_aim_flags[4]) simulation_write_aim_target(&state->blend, stream);
 stream_write_bit(stream, state->dry_fire_and_motion[0]);
 stream_write_bit(stream, state->dry_fire_and_motion[1]);
 stream_write_bit(stream, state->dry_fire_and_motion[2]);
}

#include <math.h>
#include "vector_products.h"

/* Shortens a vector that is longer than maximum. */
PRIVATE inline void z_limit_correction(vector3f *value, real maximum)
{
 real squared = value->k * value->k + value->j * value->j + value->i * value->i;
 if (squared > maximum * maximum)
 {
  scale_vector_by_double(value, maximum / sqrt(squared), value);
 }
}

// Adds velocity corrections from the transform that takes the current placement to the desired one.
// The linear correction is 0.9 times its translation, capped at 0.05. The angular correction is
// 5 times its rotation angle along the rotation axis, capped at length 1.
// @retail 0xaaca0
void object_steer_towards_placement(long index, point3f const *position, vector3f const *forward, vector3f const *up,
 vector3f const *linear_velocity, vector3f const *angular_velocity,
 vector3f *linear_result, vector3f *angular_result)
{
 transform4x3f current, desired, inverse, difference;
 quaternionf rotation;
 vector3f correction;
 real angle;
 object_compute_world_transform(index, &current);
 matrix4x3_from_position_and_axes(&desired, position, forward, up);
 matrix4x3_invert(&current, &inverse);
 matrix4x3_concatenate(&desired, &inverse, &difference);
 quaternion_from_matrix3x3(&difference.rotation, &rotation);
 quaternion_get_angle_and_axis(&rotation, &angle, &correction);
 real angular_scale = angle * 5.0f;
 correction.i *= angular_scale;
 correction.j *= angular_scale;
 correction.k *= angular_scale;
 z_limit_correction(&correction, 1.0f);
 vector3f angular;
 angular.i = correction.i;
 angular.j = correction.j;
 angular.k = correction.k;
 vector3f translation;
 translation.i = difference.position.x * 0.9f;
 translation.j = difference.position.y * 0.9f;
 translation.k = difference.position.z * 0.9f;
 z_limit_correction(&translation, 0.05f);
 linear_result->i = linear_velocity->i + translation.i;
 linear_result->j = linear_velocity->j + translation.j;
 linear_result->k = linear_velocity->k + translation.k;
 angular_result->i = angular_velocity->i + angular.i;
 angular_result->j = angular_velocity->j + angular.j;
 angular_result->k = angular_velocity->k + angular.k;
}
