// @flags /O2 /arch:SSE /Gr
/* Checks that numbers, vectors, angles, motion states and player inputs have sound values, for
   example when they come from the network. vector3f_limit_length shortens a vector instead. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>

#define k_real_tolerance 0.001f

// Tells whether the squared length of a vector is finite and within a thousandth of one.
// @retail 0xa0190
inline bool vector3f_is_unit_length(vector3f const *vector)
{
	real difference = length_sq3f(vector) - 1.0f;

	return real_value_is_finite(difference) && fabs(difference) < k_real_tolerance;
}

__declspec(noinline) bool real_is_nearly_equal(real a, real b);

// Tells whether the absolute difference of two reals is finite and under a thousandth.
// @retail 0xa0200
bool real_is_nearly_equal(real a, real b)
{
	real difference = a - b;

	return real_value_is_finite(difference) && fabs(difference) < k_real_tolerance;
}

// Tells whether all three components are finite. It is inline to match the original's code in its callers.
// @retail 0xa7570
inline bool vector3f_is_finite(vector3f const *vector)
{
	return real_value_is_finite(vector->i) && real_value_is_finite(vector->j) && real_value_is_finite(vector->k);
}

// Tells whether a yaw is between 0 and a full turn and a pitch is at most a quarter turn up or down, in
// radians. values holds the yaw and then the pitch.
// @retail 0xaba40
bool facing_angles_are_valid(real const *values)
{
	if (real_value_is_finite(values[0]) && real_value_is_finite(values[1]) &&
		values[0] >= 0.0f && values[0] <= 6.2831854820251465f &&
		values[1] >= -1.5707963705062866f && values[1] <= 1.5707963705062866f)
		return true;
	return false;
}

// Shortens a vector to a maximum length and returns true, or returns false if it is not longer than that. It
// is inline to match the original's code in its callers.
// @retail 0xa75d0
inline bool __stdcall vector3f_limit_length(vector3f *vector, real maximum)
{
	real squared = length_sq3f(vector);
	if (squared > maximum * maximum)
	{
		real scale = (real)(maximum / sqrt(squared));
		vector->i = (real)(scale * vector->i);
		vector->j = (real)(scale * vector->j);
		vector->k = (real)(scale * vector->k);
		return true;
	}
	return false;
}

bool vectors_are_orthonormal(vector3f const *forward, vector3f const *up);

// simulation_read_player_motion stores the forward axis in up and the up axis in forward.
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

// Tells whether a state has an identifier, finite position and velocities, and axes that are at right angles
// and of unit length.
// @retail 0xab9f0
bool motion_state_is_valid(s_z_transform_state const *state)
{
	if (state && state->identifier != NONE)
	{
		if (vector3f_is_finite(&state->position))
		{
			if (vectors_are_orthonormal(&state->up, &state->forward))
			{
				if (vector3f_is_finite(&state->linear_velocity))
				{
					if (vector3f_is_finite(&state->angular_velocity))
						return true;
				}
			}
		}
	}
	return false;
}

struct s_z_input_state
{
 real angles[2];
 real movement[2];
 word flags;
 byte unknown12[2];
 char first;
 char second;
 short third;
};

// Checks the angles, each movement component from -1 to 1 and that only the low four flags are set.
// Each weapon slot and the grenade choice may be -1 (none) or 0 to 3. Both hands may be empty,
// but they cannot select the same weapon slot.
// @retail 0xab510
bool player_input_state_is_valid(s_z_input_state const *state)
{
 if (state && facing_angles_are_valid(state->angles) && real_value_is_finite(state->movement[0]) &&
  real_value_is_finite(state->movement[1]) && fabs(state->movement[0]) <= 1.0f && fabs(state->movement[1]) <= 1.0f &&
  !(state->flags & 0xfff0) &&
  (state->first == NONE || (state->first >= 0 && state->first < 4)) &&
  (state->second == NONE || (state->second >= 0 && state->second < 4)) &&
  (state->first == NONE || state->first != state->second) &&
  (state->third == NONE || (state->third >= 0 && state->third < 4)))
  return true;
 return false;
}
