// @flags /O2 /arch:SSE /Gr
/* The scripted camera can look through a unit's eyes and change its field of view over time.
   This file also supplies an object's root matrix and finds the last occupied slot in a data array. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"

#include <string.h>

// Finds the next occupied slot, starting at the first for NONE. The high half of the returned index
// comes from the record so it identifies the current occupant of the slot.
static inline long data_next_index_inlined(s_record_pool *data, long datum_index)
{
	long start;
	long index;
	long result;

	if (datum_index == NONE)
	{
		start = 0;
	}
	else
	{
		start = (datum_index & 0xffff) + 1;
	}

	index = data_next_absolute_index_inlined(data, start);
	result = NONE;
	if (index != NONE)
	{
		result = (*(short *)(data->data + data->size * index) << 16) | index;
	}

	return result;
}

// Returns the index of the last element in use of a data array, or NONE if it is empty.
// @retail 0x16bc40
long data_last_index(s_record_pool *data)
{
	long datum_index = NONE;
	long result;

	for (;;)
	{
		long next_index;

		result = datum_index;
		next_index = data_next_index_inlined(data, datum_index);
		if (next_index == NONE)
		{
			break;
		}
		datum_index = next_index;
	}

	return result;
}

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

/* the part of the scripted camera's state that camera_scripting_get_first_person_unit reads; mode 4 is the
   view through the eyes of a unit */
struct s_camera_scripting_object_view
{
	bool active;
	byte unknown01;
	short mode;
	byte unknown04[0x3c - 0x4];
	long object_index;
};

struct s_unknown_78;
extern s_unknown_78 *g_camera_scripting_globals;

// Returns the unit through whose eyes the scripted camera looks, or NONE.
// @retail 0x16c2b0
long camera_scripting_get_first_person_unit(void)
{
	long result = NONE;
	s_camera_scripting_object_view *state = (s_camera_scripting_object_view *)g_camera_scripting_globals;

	if (state->active && state->mode == 4 && object_try_get(state->object_index, 3))
		result = state->object_index;
	return result;
}

extern transform4x3f *g_real_math_identity_matrix4x3;

/* the field of an object that tells how far its node matrices are from its start */
struct s_object_matrix_offset_view
{
	byte unknown000[0x116];
	short matrix_offset;
};

struct s_object_matrix_header_view
{
	byte unknown00[8];
	s_object_matrix_offset_view *object;
};

// Copies the matrix of an object's first node, or the identity if there is no such object.
// @retail 0x16c6f0
void object_get_root_matrix(long object_index, transform4x3f *matrix)
{
	if (object_try_get(object_index, NONE))
	{
		s_object_matrix_offset_view *object = ((s_object_matrix_header_view *)g_object_headers->data)[object_index & 0xffff].object;

		*matrix = *(transform4x3f *)((byte *)object + object->matrix_offset);
	}
	else
	{
		*matrix = *g_real_math_identity_matrix4x3;
	}
}

/* The change of the scripted camera's field of view, inside its state. The times are in seconds and the
   angles in radians; current is the angle that the change starts from. */
struct s_field_of_view_transition
{
	byte unknown00[4];
	real time;
	real duration;
	real current;
	real target;
};

struct s_cutscene_active_view
{
	byte unknown0[5];
	bool active;
};

struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;
extern real g_camera_default_fov;
extern real g_camera_minimum_fov;
extern real g_camera_maximum_fov;

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

static inline bool real_is_finite(real value)
{
	return (*(long *)&value & 0x7f800000) != 0x7f800000;
}

/* Interpolates the angle linearly during a cutscene. Outside a cutscene or with a zero target,
   the default field of view applies. */
__forceinline real field_of_view_current(s_field_of_view_transition *state)
{
	real current = g_camera_default_fov;
	if (g_cutscene_globals && ((s_cutscene_active_view *)g_cutscene_globals)->active && state->target != 0.0f)
	{
		if (state->time >= state->duration)
		{
			current = state->target;
		}
		else
		{
			real fraction = state->time / state->duration;

			fraction = PIN(fraction, 0.0f, 1.0f);
			real start = state->current;

			current = (state->target - start) * fraction + start;
		}
	}
	return current;
}

// Starts changing the scripted camera's field of view to an angle in degrees over a number of ticks, 30 to
// the second. An angle outside the allowed range ends any change, and the default field of view applies.
// @retail 0x16c740
void __stdcall camera_scripting_set_field_of_view(real value, short ticks)
{
	s_field_of_view_transition *state = (s_field_of_view_transition *)g_camera_scripting_globals;

	if (state->current == 0.0f)
	{
		state->current = g_camera_default_fov;
	}
	real current = field_of_view_current(state);
	real *transition = &state->time;
	state->current = current;
	state->duration = (real)ticks * (1.0f / 30.0f);
	state->target = value * 0.017453292f;
	state->time = 0.0f;
	if (!(real_is_finite(state->target) && state->target >= g_camera_minimum_fov && state->target <= g_camera_maximum_fov))
	{
		memset(transition, 0, 4 * sizeof(real));
	}
}
