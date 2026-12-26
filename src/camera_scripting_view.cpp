// @flags /O2 /arch:SSE /Gr
/* The scripted camera can look through a unit's eyes and change its field of view over time.
   This file also supplies an object's root matrix for the camera. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include <string.h>
#include "camera_scripting_view.h"
#include "object_datum.h"
#include "object_queries.h"
#include "camera_lifecycle.h"
#include "character_physics_walking.h"
#include "cutscene_state.h"
#include "view_limits.h"

// Returns the unit through whose eyes the scripted camera looks, or NONE.
// @retail 0x16c2b0
long camera_scripting_get_first_person_unit(void)
{
	long result = NONE;
	s_camera_scripting_object_view *state = (s_camera_scripting_object_view *)g_camera_scripting_globals;

	if (state->is_enabled && state->mode == _camera_scripting_mode_first_person &&
		object_try_get(state->object_index, k_object_unit_mask))
	{
		result = state->object_index;
	}
	return result;
}

// Copies the matrix of an object's first node, or the identity if there is no such object.
// @retail 0x16c6f0
void object_get_root_matrix(long object_index, transform4x3f *matrix)
{
	if (object_try_get(object_index, NONE))
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);

		*matrix = *(transform4x3f *)((byte *)object + object->node_matrices_offset);
	}
	else
	{
		*matrix = *g_real_math_identity_matrix4x3;
	}
}

#define k_seconds_per_script_tick (1.0f / 30.0f)
#define k_radians_per_script_degree 0.017453292f
#define k_real_exponent_mask 0x7f800000

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

static inline bool real_is_finite(real value)
{
	return (*(long *)&value & k_real_exponent_mask) != k_real_exponent_mask;
}

/* Interpolates the angle linearly during a cutscene. Outside a cutscene or with a zero target,
   the default field of view applies. */
__forceinline real field_of_view_current(s_camera_scripting_storage *state)
{
	real current = g_camera_default_fov;
	if (g_cutscene_globals && g_cutscene_globals->is_playing && state->field_of_view.target != 0.0f)
	{
		if (state->field_of_view.time >= state->field_of_view.duration)
		{
			current = state->field_of_view.target;
		}
		else
		{
			real fraction = state->field_of_view.time / state->field_of_view.duration;

			fraction = PIN(fraction, 0.0f, 1.0f);
			real start = state->field_of_view.start;

			current = (state->field_of_view.target - start) * fraction + start;
		}
	}
	return current;
}

// Starts changing the scripted camera's field of view to an angle in degrees over a number of ticks, 30 to
// the second. An angle outside the allowed range ends any change, and the default field of view applies.
// @retail 0x16c740
void __stdcall camera_scripting_set_field_of_view(real degrees, short ticks)
{
	s_camera_scripting_storage *state = g_camera_scripting_globals;

	if (state->field_of_view.start == 0.0f)
	{
		state->field_of_view.start = g_camera_default_fov;
	}
	// Sample the old transition before replacing it so a new command starts at the same angle.
	real current = field_of_view_current(state);
	real *transition = &state->field_of_view.time;
	state->field_of_view.start = current;
	state->field_of_view.duration = (real)ticks * k_seconds_per_script_tick;
	state->field_of_view.target = degrees * k_radians_per_script_degree;
	state->field_of_view.time = 0.0f;
	if (!(real_is_finite(state->field_of_view.target) &&
		state->field_of_view.target >= g_camera_minimum_fov && state->field_of_view.target <= g_camera_maximum_fov))
	{
		memset(transition, 0, sizeof(state->field_of_view));
	}
}
