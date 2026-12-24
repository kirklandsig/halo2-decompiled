// @flags /O2 /arch:SSE /Gr
/* SIMULATION_PLAYER_CONTROL_ENCODING.CPP: the writing of a scenario object name into a simulation
   event as its index in the scenario's sorted block (outside region;
   the event encodings of src/simulation_unit_events.cpp call it, and inline the
   reading back) */

#include "base_definitions.h"
#include "globals.h"
#include "bitstream.h"

typedef long (__stdcall *t_bsearch_compare_function)(const void *, const void *, const void *);
long binary_search_elements(const void *key, const void *base, long count, long element_size, t_bsearch_compare_function compare, const void *context);
/* 0x122cf0, the comparison of two longs (map_tags_and_load_progress.cpp) */
long __stdcall cache_tag_group_compare(void const *a, void const *b, void const *context);

struct s_object_name_scenario_view
{
	byte unknown000[0x3d8];
	long object_name_count;
	long *object_names;
};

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
struct s_z_transform_state
{
 long identifier;
 vector3f position;
 vector3f up;
 vector3f forward;
 vector3f linear_velocity;
 vector3f angular_velocity;
};

__declspec(noinline) bool motion_state_is_valid(s_z_transform_state const *state);
void simulation_read_position(s_bitstream *stream, real *position, long bits);
void bitstream_read_direction_and_length(s_bitstream *stream, vector3f *out, real lo, real hi, long bits);

// Reads the position, axes and velocities of a player's object from a bit stream; false if they are not valid.
// @retail 0xab960
bool simulation_read_player_motion(s_bitstream *stream, s_z_transform_state *state)
{
 long index = bitstream_read_number(stream, 10);
 byte salt = (byte)bitstream_read_number(stream, 4);
 state->identifier = index | ((dword)salt << 28);
 simulation_read_position(stream, (real *)&state->position, 16);
 bitstream_read_forward_and_up(stream, &state->up, &state->forward);
 bitstream_read_direction_and_length(stream, &state->linear_velocity, 0.03f, 350.0f, 10);
 bitstream_read_direction_and_length(stream, &state->angular_velocity, 0.03f, 30.0f, 8);
 bool result;
 if (motion_state_is_valid(state)) result = true;
 else result = false;
 return result;
}

#include <string.h>
struct s_z_blend_state
{
 real first;
 real second;
 long identifier;
 long slot;
};

PRIVATE inline real z_read_blend_fraction(s_bitstream *stream)
{
 long value = bitstream_read_number(stream, 4);
 real result;
 if (value == 0) result = 0.0f;
 else if (value >= 15) result = 1.0f;
 else result = ((15 - value) * 0.0f + value * 1.0f) * (1.0f / 15.0f);
 return result;
}

// Reads the object a player aims at, its part and two aiming strengths from a bit stream.
// @retail 0xab700
bool simulation_read_aim_target(s_bitstream *stream, s_z_blend_state *state)
{
 memset(state, 0, sizeof(*state));
 bool result = true;
 state->identifier = NONE;
 state->slot = NONE;
 if (bitstream_read_flag(stream))
 {
  state->first = z_read_blend_fraction(stream);
  state->second = z_read_blend_fraction(stream);
  long index = bitstream_read_number(stream, 10);
  byte salt = (byte)bitstream_read_number(stream, 4);
  state->identifier = index | ((dword)salt << 28);
  result = state->identifier != NONE;
  if (bitstream_read_flag(stream))
   state->slot = bitstream_read_number(stream, 5);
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

void simulation_write_entity_identifier(long identifier, s_bitstream *stream);
void bitstream_write_flag(s_bitstream *stream, bool value);

// Writes the object a player aims at, its part and two aiming strengths to a bit stream.
// @retail 0xab5e0
void simulation_write_aim_target(s_z_blend_state const *state, s_bitstream *stream)
{
 if ((state->first > 0.0f || state->second > 0.0f) && state->identifier != NONE)
 {
  stream_write_bit(stream, true);
  real first = state->first > 0.0f ? state->first : 0.0f;
  real second = state->second > 0.0f ? state->second : 0.0f;
  z_write_blend_fraction(stream, first);
  z_write_blend_fraction(stream, second);
  simulation_write_entity_identifier(state->identifier, stream);
  bitstream_write_flag(stream, state->slot != NONE);
  if (state->slot != NONE)
   stream_write_checked(stream, state->slot, 5);
 }
 else
  stream_write_bit(stream, false);
}

void simulation_write_position(s_bitstream *stream, real const *position, long bits, bool keep_inside);
void bitstream_write_forward_and_up(s_bitstream *stream, vector3f const *up, vector3f const *forward);
void bitstream_write_direction_and_length(s_bitstream *stream, vector3f const *vector, real lo, real hi, long bits);
bool __stdcall vector3f_limit_length(vector3f *vector, real maximum);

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

// Writes the position, axes and capped velocities of a player's object to a bit stream.
// @retail 0xab7f0
void simulation_write_player_motion(s_bitstream *stream, s_z_transform_state const *state)
{
 simulation_write_entity_identifier(state->identifier, stream);
 simulation_write_position(stream, (real const *)&state->position, 16, false);
 bitstream_write_forward_and_up(stream, &state->up, &state->forward);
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


struct s_z_input_state
{
 real angles[2];
 real movement[2];
 word flags;
 byte weapon_set_identifier[2];
 char first;
 char second;
 short third;
};
struct s_z_input_packet
{
 s_z_input_state input;
 bool trigger_and_aim_flags[5];
 s_z_blend_state blend;
 bool dry_fire_and_motion[3];
};
bool player_input_state_is_valid(s_z_input_state const *state);

PRIVATE inline real z_read_input_real(s_bitstream *stream, long bits, long maximum, real lo, real hi)
{
 long value = bitstream_read_number(stream, bits);
 real result;
 if (value == 0) result = lo;
 else if (value >= maximum) result = hi;
 else result = ((maximum - value) * lo + value * hi) * (1.0f / maximum);
 return result;
}

// Reads a player's facing, movement, buttons, weapon choices and aim target; false if they are not valid.
// @retail 0xab2f0
bool simulation_read_player_control(s_bitstream *stream, s_z_input_packet *state)
{
 memset(state, 0, sizeof(*state));
 bool result = true;
 state->blend.first = 0.0f;
 state->blend.second = 0.0f;
 state->blend.identifier = NONE;
 state->blend.slot = NONE;
 state->input.angles[0] = z_read_input_real(stream, 13, 8191, 0.0f, 6.2831854820251465f);
 state->input.angles[1] = z_read_input_real(stream, 12, 4095, -3.1415927410125732f, 3.1415927410125732f);
 state->input.movement[0] = z_read_input_real(stream, 5, 30, -1.0f, 1.0f);
 state->input.movement[1] = z_read_input_real(stream, 5, 30, -1.0f, 1.0f);
 if (bitstream_read_flag(stream)) state->input.flags = (word)bitstream_read_number(stream, 4);
 *(short *)state->input.weapon_set_identifier = (short)(bitstream_read_number(stream, 5) - 1);
 state->input.first = (char)(bitstream_read_number(stream, 3) - 1);
 state->input.second = (char)(bitstream_read_number(stream, 3) - 1);
 state->input.third = (short)(bitstream_read_number(stream, 2) - 1);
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

// Writes a player's facing, movement, buttons, weapon choices and aim target to a bit stream.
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
 stream_write_checked(stream, state->input.first + 1, 3);
 stream_write_checked(stream, state->input.second + 1, 3);
 stream_write_checked(stream, state->input.third + 1, 2);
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
transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix);
void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
quaternionf *quaternion_from_matrix3x3(matrix3x3 const *matrix, quaternionf *out);
void quaternion_get_angle_and_axis(quaternionf const *q, real *angle, vector3f *axis);

PRIVATE inline void z_limit_correction(vector3f *value, real maximum)
{
 real squared = value->k * value->k + value->j * value->j + value->i * value->i;
 if (squared > maximum * maximum)
 {
  scale_vector_by_double(value, maximum / sqrt(squared), value);
 }
}

// Adds a limited pull towards the wanted position and axes to an object's linear and angular velocity.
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
