// @flags /O2 /arch:SSE /Gr
/* Checks that numbers, vectors, angles, motion states and player inputs have sound values, for
   example when they come from the network. vector3f_limit_length shortens a vector instead. */

#include "angles.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>
#include "orthonormal_vectors.h"
#include "unit_object_type.h"
#include "simulation_control.h"
#include "layout_checks.h"

enum
{
	k_player_input_zoom_level_count = 4
};

#define k_real_tolerance 0.001f
#define k_player_input_unused_buttons_mask 0xfff0

// Tells whether the squared length of a vector is finite and within a thousandth of one.
// @retail 0xa0190
inline bool vector3f_is_unit_length(vector3f const *vector)
{
	real difference = length_sq3f(vector) - 1.0f;

	return real_value_is_finite(difference) && fabs(difference) < k_real_tolerance;
}

// Keep this comparison out of line in the original build.
__declspec(noinline) bool real_is_nearly_equal(real first, real second);

// Tells whether the absolute difference of two reals is finite and under a thousandth.
// @retail 0xa0200
bool real_is_nearly_equal(real first, real second)
{
	real difference = first - second;

	return real_value_is_finite(difference) && fabs(difference) < k_real_tolerance;
}

// Tells whether all three components are finite. It is inline to match the original's code in its callers.
// @retail 0xa7570
inline bool vector3f_is_finite(vector3f const *vector)
{
	return real_value_is_finite(vector->i) && real_value_is_finite(vector->j) && real_value_is_finite(vector->k);
}

// Tells whether a yaw is between 0 and a full turn and a pitch is at most a quarter turn up or down, in
// radians. angles holds the yaw and then the pitch.
// @retail 0xaba40
bool facing_angles_are_valid(real const *angles)
{
	if (real_value_is_finite(angles[0]) && real_value_is_finite(angles[1]) &&
		angles[0] >= 0.0f && angles[0] <= k_radians_per_turn &&
		angles[1] >= -k_half_pi && angles[1] <= k_half_pi)
		return true;
	return false;
}

// Shortens the vector in place if it exceeds maximum. Returns true only when it changes the length.
// It is inline to match the original's code in its callers.
// @retail 0xa75d0
inline bool __stdcall vector3f_limit_length(vector3f *vector, real maximum)
{
	real length_squared = length_sq3f(vector);
	if (length_squared > maximum * maximum)
	{
		real scale = (real)(maximum / sqrt(length_squared));
		vector->i = (real)(scale * vector->i);
		vector->j = (real)(scale * vector->j);
		vector->k = (real)(scale * vector->k);
		return true;
	}
	return false;
}

// View of s_player_object_motion with position treated as a vector for the component checks.
struct s_player_motion_state
{
	long entity_identifier;
	vector3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
};
CHECK_SIZE(s_player_motion_state, sizeof(s_player_object_motion));

// The network readers call this check out of line.
__declspec(noinline) bool motion_state_is_valid(s_player_motion_state const *state);

// Tells whether a state has an identifier, finite position and velocities, and axes that are at right angles
// and of unit length.
// @retail 0xab9f0
bool motion_state_is_valid(s_player_motion_state const *state)
{
	if (state && state->entity_identifier != NONE)
	{
		if (vector3f_is_finite(&state->position))
		{
			if (vectors_are_orthonormal(&state->forward, &state->up))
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

// The prefix of s_simulation_control_packet through zoom_level. The trigger and aim data follow it.
struct s_player_input_state
{
	real angles[2];
	real movement[2];
	word buttons;
	short weapon_set_identifier;
	char primary_weapon_slot;
	char secondary_weapon_slot;
	short zoom_level;
};
CHECK_OFFSET(s_player_input_state, weapon_set_identifier, offsetof(s_simulation_control_packet, weapons));
CHECK_OFFSET(s_player_input_state, zoom_level, offsetof(s_simulation_control_packet, zoom_level));

// Movement stays within one unit per axis. Only the four low button bits may be set.
// Each weapon slot and the zoom level may be NONE or 0 to 3. The two-bit zoom field in
// simulation_read_player_control can supply only NONE or 0 to 2.
// Both hands may be empty, but they cannot select the same weapon slot.
// @retail 0xab510
bool player_input_state_is_valid(s_player_input_state const *state)
{
	if (state && facing_angles_are_valid(state->angles) && real_value_is_finite(state->movement[0]) &&
		real_value_is_finite(state->movement[1]) && fabs(state->movement[0]) <= 1.0f && fabs(state->movement[1]) <= 1.0f &&
		!(state->buttons & k_player_input_unused_buttons_mask) &&
		(state->primary_weapon_slot == NONE ||
			(state->primary_weapon_slot >= 0 && state->primary_weapon_slot < k_unit_weapon_slot_count)) &&
		(state->secondary_weapon_slot == NONE ||
			(state->secondary_weapon_slot >= 0 && state->secondary_weapon_slot < k_unit_weapon_slot_count)) &&
		(state->primary_weapon_slot == NONE || state->primary_weapon_slot != state->secondary_weapon_slot) &&
		(state->zoom_level == NONE || (state->zoom_level >= 0 && state->zoom_level < k_player_input_zoom_level_count)))
		return true;
	return false;
}
