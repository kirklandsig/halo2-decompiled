// @flags /O2 /arch:SSE /Gr
// Reads and writes one tick of the controls of a player or actor with the target they aim at
// (simulation_write_player_control) and, separately, the motion of a player's unit or vehicle
// (simulation_write_player_motion). Most numbers travel as codes of a few bits that divide a known range evenly.
// Two helpers for other files are here too. scenario_definition_index_encode sends an object definition as its index in
// the scenario's list. object_steer_towards_placement adjusts velocities to bring an object closer to its reported position
// and orientation.
// An entity identifier pairs a slot number in the low 10 bits with a salt in the high 4 bits.
// The salt distinguishes successive occupants of the slot.

#include "base_definitions.h"
#include "globals.h"
#include "bitstream.h"
#include "bitstream_vectors.h"
#include "simulation_control.h"
#include "simulation_objects.h"
#include "vector_products.h"
#include <math.h>
#include <string.h>
#include "simulation_player_control_encoding.h"
#include "simulation_position_encoding.h"
#include "simulation_entity_identifier.h"
#include "real_math_validity.h"
#include "object_transforms.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "vector_basis_and_quaternion.h"
#include "port_differences.h"
#include "mouse_aim.h"

enum
{
	k_aim_strength_bits = 4,
	k_aim_strength_maximum = 15,
	k_aim_marker_bits = 5,
	k_control_yaw_bits = 13,
	k_control_yaw_maximum = 8191,
	k_control_pitch_bits = 12,
	k_control_pitch_maximum = 4095,
	k_throttle_bits = 5,
	k_throttle_maximum = 30,
	k_control_button_bits = 4,
	k_control_zoom_bits = 2
};

// The ranges and scales of the codes. Angles are in radians.
#define k_motion_maximum_speed_squared 122500.0f
#define k_aim_strength_scale 15.0f
#define k_control_yaw_limit 6.2831855f
#define k_control_pitch_limit 3.1415927f
#define k_control_yaw_scale 1303.6381f
#define k_control_pitch_scale 651.7395f
#define k_throttle_scale 15.0f
// Steering uses the rotation and translation of the transform that takes the current placement to the desired one.
// It scales and limits each correction separately before adding it to the corresponding velocity.
#define k_angular_correction_gain 5.0f
#define k_angular_correction_limit 1.0f
#define k_linear_correction_gain 0.9f
#define k_linear_correction_limit 0.05f

typedef long (__stdcall *t_bsearch_compare_function)(const void *, const void *, const void *);
long binary_search_elements(const void *key, const void *base, long count, long element_size,
	t_bsearch_compare_function compare, const void *context);
/* Returns the first long of the left argument minus the first long of the right argument.
   The definition search passes two numeric indices where the tag group search passes two records
   that start with a group tag. */
long __stdcall cache_tag_group_compare(void const *left, void const *right, void const *context);

// Writes the definition's index in the scenario's sorted list plus one in 9 bits.
// Zero means the definition is absent or missing from the list.
// @retail 0xaa8e0
void scenario_definition_index_encode(long definition_index, s_bitstream *stream)
{
	long list_index = NONE;
	if (definition_index != NONE)
	{
		long key = definition_index;
		s_scenario_definition_list *scenario = (s_scenario_definition_list *)g_scenario;
		list_index = NONE;
		if (scenario && scenario->definition_count > 0)
			list_index = binary_search_elements(&key, scenario->definition_indices, scenario->definition_count,
				sizeof(long), cache_tag_group_compare, 0);
	}
	stream_write_checked(stream, list_index + 1, k_scenario_definition_index_bits);
}

// Returns true if the motion has an identifier, finite position and velocities, and perpendicular unit axes.
// The validator reads the position as a vector of the same three coordinates.
struct s_player_motion_state;
__declspec(noinline) bool motion_state_is_valid(s_player_motion_state const *state);

// Reads a player's object motion and returns true if the entity identifier, position, axes and velocities
// pass motion_state_is_valid. Neither this function nor its caller checks stream overflow separately.
// @retail 0xab960
bool simulation_read_player_motion(s_bitstream *stream, s_player_object_motion *state)
{
	long index = bitstream_read_number(stream, k_entity_index_bits);
	byte salt = (byte)bitstream_read_number(stream, k_entity_salt_bits);
	state->entity_identifier = index | ((dword)salt << k_entity_salt_shift);
	simulation_read_position(stream, state->position.n, k_motion_position_bits);
	bitstream_read_forward_and_up(stream, &state->forward, &state->up);
	bitstream_read_direction_and_length(stream, &state->linear_velocity,
		k_motion_minimum_speed, k_motion_maximum_speed, k_linear_speed_bits);
	bitstream_read_direction_and_length(stream, &state->angular_velocity,
		k_motion_minimum_speed, k_motion_maximum_angular_speed, k_angular_speed_bits);
	bool result;
	if (motion_state_is_valid((s_player_motion_state const *)state))
		result = true;
	else
		result = false;
	return result;
}

// Reads the strength of an aim target, from 0 to 1 in four bits.
PRIVATE inline real read_aim_strength(s_bitstream *stream)
{
	long code = bitstream_read_number(stream, k_aim_strength_bits);
	real result;
	if (code == 0)
		result = 0.0f;
	else if (code >= k_aim_strength_maximum)
		result = 1.0f;
	else
		result = ((k_aim_strength_maximum - code) * 0.0f + code * 1.0f) * (1.0f / k_aim_strength_scale);
	return result;
}

// Reads the optional aim target and returns true if it is absent or its identifier differs from NONE.
// An absent target leaves both strengths at zero and the entity and marker at NONE.
// A present target supplies two strengths, an entity and an optional marker. The reader does not look up the entity.
// The 10 index bits and 4 salt bits cannot form the all-ones value NONE.
// @retail 0xab700
bool simulation_read_aim_target(s_bitstream *stream, s_entity_aim_target *state)
{
	memset(state, 0, sizeof(*state));
	bool result = true;
	state->entity_identifier = NONE;
	state->marker_index = NONE;
	if (bitstream_read_flag(stream))
	{
		state->primary_strength = read_aim_strength(stream);
		state->secondary_strength = read_aim_strength(stream);
		long index = bitstream_read_number(stream, k_entity_index_bits);
		byte salt = (byte)bitstream_read_number(stream, k_entity_salt_bits);
		state->entity_identifier = index | ((dword)salt << k_entity_salt_shift);
		result = state->entity_identifier != NONE;
		if (bitstream_read_flag(stream))
			state->marker_index = bitstream_read_number(stream, k_aim_marker_bits);
	}
	return result;
}

// Writes the strength of an aim target, from 0 to 1 in four bits.
PRIVATE inline void write_aim_strength(s_bitstream *stream, real strength)
{
	real scaled = strength * k_aim_strength_scale;
	long quantized;
	// Round the stored float with the current x87 rounding mode.
	__asm
	{
		fld scaled
		fistp quantized
	}
	bitstream_write_number(stream, quantized, k_aim_strength_bits);
}

// Writes a bit for whether an aim target follows, then its two strengths, its entity and its optional marker.
// A target without an entity is not sent. The console also needs a positive strength. The PC also sends a target with
// two zero strengths, which serves only shots that track it. It leaves out other targets unless a strength exceeds
// half a step of its code.
// @retail 0xab5e0
void simulation_write_aim_target(s_entity_aim_target const *state, s_bitstream *stream)
{
	if (PORT_OR_CONSOLE(aim_target_is_sent(state, k_aim_strength_scale),
		(state->primary_strength > 0.0f || state->secondary_strength > 0.0f) && state->entity_identifier != NONE))
	{
		stream_write_bit(stream, true);
		real primary = state->primary_strength > 0.0f ? state->primary_strength : 0.0f;
		real secondary = state->secondary_strength > 0.0f ? state->secondary_strength : 0.0f;
		write_aim_strength(stream, primary);
		write_aim_strength(stream, secondary);
		simulation_write_entity_identifier(state->entity_identifier, stream);
		bitstream_write_flag(stream, state->marker_index != NONE);
		if (state->marker_index != NONE)
			stream_write_checked(stream, state->marker_index, k_aim_marker_bits);
	}
	else
		stream_write_bit(stream, false);
}

// Shortens an angular velocity to maximum if it is longer.
PRIVATE __forceinline void limit_angular_velocity(vector3f *velocity, real maximum)
{
	real squared = length_sq3f(velocity);
	if (squared > maximum * maximum)
	{
		double scale = maximum / sqrt(squared);
		velocity->i = (real)(scale * velocity->i);
		velocity->j = (real)(scale * velocity->j);
		velocity->k = (real)(scale * velocity->k);
	}
}

// Writes the position, axes and velocities of a player's object to a bit stream. The velocities are
// shortened to the longest that the encoding holds, 350 for the linear and 30 for the angular one.
// @retail 0xab7f0
void simulation_write_player_motion(s_bitstream *stream, s_player_object_motion const *state)
{
	simulation_write_entity_identifier(state->entity_identifier, stream);
	simulation_write_position(stream, state->position.n, k_motion_position_bits, false);
	bitstream_write_forward_and_up(stream, &state->forward, &state->up);

	// The linear scale rounds to real before multiplication. The angular scale stays double.
	vector3f velocity = state->linear_velocity;
	{
		real first_squared = velocity.i * velocity.i;
		real second_squared = velocity.j * velocity.j;
		real length_squared = (first_squared + second_squared) + velocity.k * velocity.k;
		if (length_squared > k_motion_maximum_speed_squared)
		{
			real scale = k_motion_maximum_speed / (real)sqrt(length_squared);
			velocity.i *= scale;
			velocity.j *= scale;
			velocity.k *= scale;
		}
	}
	bitstream_write_direction_and_length(stream, &velocity,
		k_motion_minimum_speed, k_motion_maximum_speed, k_linear_speed_bits);
	velocity = state->angular_velocity;
	limit_angular_velocity(&velocity, k_motion_maximum_angular_speed);
	bitstream_write_direction_and_length(stream, &velocity,
		k_motion_minimum_speed, k_motion_maximum_angular_speed, k_angular_speed_bits);
}

// Reads an angle or a throttle axis. The codes from 0 to maximum divide the range from lo to hi evenly, and a higher code
// also gives hi. Throttle uses code 15 for neutral. Both 30 and the spare code 31 read back as full positive throttle.
PRIVATE inline real read_control_axis(s_bitstream *stream, long bits, long maximum, real lo, real hi)
{
	long code = bitstream_read_number(stream, bits);
	real result;
	if (code == 0)
		result = lo;
	else if (code >= maximum)
		result = hi;
	else
		result = ((maximum - code) * lo + code * hi) * (1.0f / maximum);
	return result;
}

// Reads the controls and returns true if the input and any aim report pass their checks.
// The input check rejects an invalid facing, movement, buttons, weapon slot or zoom level, and the same weapon slot
// selected for both hands. It does not notice a stream that ran out.
// @retail 0xab2f0
bool simulation_read_player_control(s_bitstream *stream, s_simulation_control_packet *state)
{
	memset(state, 0, sizeof(*state));
	bool result = true;
	state->aim_target.primary_strength = 0.0f;
	state->aim_target.secondary_strength = 0.0f;
	state->aim_target.entity_identifier = NONE;
	state->aim_target.marker_index = NONE;

	state->facing_yaw = read_control_axis(stream, k_control_yaw_bits, k_control_yaw_maximum, 0.0f, k_control_yaw_limit);
	// Pitch is encoded over a half turn in either direction. The input check allows only a quarter turn.
	state->facing_pitch = read_control_axis(stream, k_control_pitch_bits, k_control_pitch_maximum,
		-k_control_pitch_limit, k_control_pitch_limit);
	state->throttle_i = read_control_axis(stream, k_throttle_bits, k_throttle_maximum, -1.0f, 1.0f);
	state->throttle_j = read_control_axis(stream, k_throttle_bits, k_throttle_maximum, -1.0f, 1.0f);
	if (bitstream_read_flag(stream))
		state->buttons = (word)bitstream_read_number(stream, k_control_button_bits);

	// The weapon set, both slots and zoom use zero for NONE on the wire.
	state->weapons.identifier = (short)(bitstream_read_number(stream, k_unit_weapon_set_bits) - 1);
	state->weapons.primary_index = (char)(bitstream_read_number(stream, k_unit_weapon_slot_bits) - 1);
	state->weapons.secondary_index = (char)(bitstream_read_number(stream, k_unit_weapon_slot_bits) - 1);
	state->zoom_level = (short)(bitstream_read_number(stream, k_control_zoom_bits) - 1);

	state->triggers[_packet_main_primary] = bitstream_read_flag(stream);
	state->triggers[_packet_main_secondary] = bitstream_read_flag(stream);
	state->triggers[_packet_offhand_primary] = bitstream_read_flag(stream);
	state->triggers[_packet_offhand_secondary] = bitstream_read_flag(stream);

	// This bit says an aim report follows. The report has its own bit for whether it found a target.
	state->send_aim_target = bitstream_read_flag(stream);
	if (state->send_aim_target)
		result = simulation_read_aim_target(stream, &state->aim_target) != false;
	state->did_dry_fire[_control_main_hand] = bitstream_read_flag(stream);
	state->did_dry_fire[_control_offhand] = bitstream_read_flag(stream);
	state->shows_on_motion_sensor = bitstream_read_flag(stream);

	// The validator reads the prefix through zoom_level.
	if (result && player_input_state_is_valid((s_player_input_state const *)state))
		return true;
	return false;
}

// Writes an angle or a throttle axis as a code: the number of steps from lo, the lower end of its range. multiplier is the
// number of steps per unit.
PRIVATE inline void write_control_axis(s_bitstream *stream, real axis, real lo, real multiplier, long bits)
{
	real scaled = (axis - lo) * multiplier;
	long quantized;
	// Round the stored float with the current x87 rounding mode.
	__asm
	{
		fld scaled
		fistp quantized
	}
	bitstream_write_number(stream, quantized, bits);
}

// Writes a player's or actor's facing, movement, buttons, weapon choices and aim target to the stream.
// Both hands report their triggers separately and share one optional aim target.
// @retail 0xaaef0
void simulation_write_player_control(s_bitstream *stream, s_simulation_control_packet const *state)
{
	write_control_axis(stream, state->facing_yaw, 0.0f, k_control_yaw_scale, k_control_yaw_bits);
	write_control_axis(stream, state->facing_pitch, -k_control_pitch_limit, k_control_pitch_scale, k_control_pitch_bits);
	write_control_axis(stream, state->throttle_i, -1.0f, k_throttle_scale, k_throttle_bits);
	write_control_axis(stream, state->throttle_j, -1.0f, k_throttle_scale, k_throttle_bits);
	stream_write_bit(stream, state->buttons != 0);
	if (state->buttons)
		stream_write_checked(stream, state->buttons, k_control_button_bits);

	stream_write_checked(stream, state->weapons.identifier + 1, k_unit_weapon_set_bits);
	stream_write_checked(stream, state->weapons.primary_index + 1, k_unit_weapon_slot_bits);
	stream_write_checked(stream, state->weapons.secondary_index + 1, k_unit_weapon_slot_bits);
	stream_write_checked(stream, state->zoom_level + 1, k_control_zoom_bits);

	stream_write_bit(stream, state->triggers[_packet_main_primary]);
	stream_write_bit(stream, state->triggers[_packet_main_secondary]);
	stream_write_bit(stream, state->triggers[_packet_offhand_primary]);
	stream_write_bit(stream, state->triggers[_packet_offhand_secondary]);
	stream_write_bit(stream, state->send_aim_target);
	if (state->send_aim_target)
		simulation_write_aim_target(&state->aim_target, stream);
	stream_write_bit(stream, state->did_dry_fire[_control_main_hand]);
	stream_write_bit(stream, state->did_dry_fire[_control_offhand]);
	stream_write_bit(stream, state->shows_on_motion_sensor);
}

// Shortens a correction to maximum if it is longer.
PRIVATE inline void limit_motion_correction(vector3f *correction, real maximum)
{
	real squared = correction->k * correction->k + correction->j * correction->j + correction->i * correction->i;
	if (squared > maximum * maximum)
	{
		scale_vector_by_double(correction, maximum / sqrt(squared), correction);
	}
}

// Computes velocities that steer an object toward the desired placement and writes them to the two results.
// The object stays unchanged. The corrections come from the transform that takes the current placement to the desired
// one. The linear correction is 0.9 times its translation, capped at 0.05. Without a turn that translation is the
// desired position minus the current one. With a turn the current position is first rotated about the world origin by
// that turn. The angular correction is 5 times the rotation angle along the rotation axis, capped at length 1.
// @retail 0xaaca0
void object_steer_towards_placement(long object_index, point3f const *position, vector3f const *forward, vector3f const *up,
	vector3f const *linear_velocity, vector3f const *angular_velocity,
	vector3f *linear_result, vector3f *angular_result)
{
	transform4x3f current, desired, inverse, difference;
	quaternionf rotation;
	vector3f correction;
	real angle;
	object_compute_world_transform(object_index, &current);
	matrix4x3_from_position_and_axes(&desired, position, forward, up);
	matrix4x3_invert(&current, &inverse);
	matrix4x3_concatenate(&desired, &inverse, &difference);

	// Correct orientation along the axis of the relative rotation.
	quaternion_from_matrix3x3(&difference.rotation, &rotation);
	quaternion_get_angle_and_axis(&rotation, &angle, &correction);
	real angular_scale = angle * k_angular_correction_gain;
	correction.i *= angular_scale;
	correction.j *= angular_scale;
	correction.k *= angular_scale;
	limit_motion_correction(&correction, k_angular_correction_limit);
	vector3f angular;
	angular.i = correction.i;
	angular.j = correction.j;
	angular.k = correction.k;

	// Limit the position correction independently of the turn.
	vector3f translation;
	translation.i = difference.position.x * k_linear_correction_gain;
	translation.j = difference.position.y * k_linear_correction_gain;
	translation.k = difference.position.z * k_linear_correction_gain;
	limit_motion_correction(&translation, k_linear_correction_limit);
	linear_result->i = linear_velocity->i + translation.i;
	linear_result->j = linear_velocity->j + translation.j;
	linear_result->k = linear_velocity->k + translation.k;
	angular_result->i = angular_velocity->i + angular.i;
	angular_result->j = angular_velocity->j + angular.j;
	angular_result->k = angular_velocity->k + angular.k;
}
