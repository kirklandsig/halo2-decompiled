// @flags /O2 /arch:SSE /Gr
/* CAMERA_SCRIPTING_VIEW.CPP: the last used datum of a data array (it follows the
   data array code of record_pool.cpp) and two object queries of the file
   after it (0x16bd10..0x16cfa0) */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"

#include <string.h>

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

/* the state at g_camera_scripting_globals (camera_lifecycle.cpp), as read here */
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

// Returns the unit through whose eyes the scripted camera looks, or -1.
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

/* an object, as read here: the offset of its matrix at +0x116 */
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

/* the field of view interpolation of the state at g_camera_scripting_globals */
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

// Starts changing the scripted camera's field of view to an angle in degrees over a number of ticks.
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
