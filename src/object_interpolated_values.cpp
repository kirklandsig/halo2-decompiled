// @flags /O2 /arch:SSE /Gr
/* OBJECT_INTERPOLATED_VALUES.CPP: the interpolated values of g_object_interpolated_values
   (object_interpolated_values_setup.cpp): each of its 32 entries blends from one value to
   another over a time, for one object and name */

#include "base_definitions.h"
#include "globals.h"
#include "object_interpolated_values_setup.h"


struct s_interpolated_value
{
	long name;
	real initial_value;
	real final_value;
	long start_time;
	long duration;
};

struct s_interpolated_values
{
	s_interpolated_value entries[32];
	long object_indices[32];
};

// Gets an object's named value at this moment and its place in the table; false when it is not blended.
// @retail 0x10aac0
bool object_interpolated_value_get(long object_index, long name, real *value, long *index)
{
	bool result = false;

	*index = NONE;
	if (object_index != NONE)
	{
		s_interpolated_values *values = (s_interpolated_values *)g_object_interpolated_values;

		for (long i = 0; i < sizeof(values->object_indices) / sizeof(values->object_indices[0]); i++)
		{
			if (values->object_indices[i] == object_index && values->entries[i].name == name)
			{
				s_interpolated_value *entry = &values->entries[i];
				real initial_value = entry->initial_value;
				real final_value = entry->final_value;
				long duration = entry->duration;
				long elapsed = g_game_time_globals->game_time - entry->start_time;

				if (elapsed < duration && duration)
					*value = (real)elapsed / (real)duration * (final_value - initial_value) + initial_value;
				else
					*value = final_value;
				*index = i;
				result = true;
				break;
			}
		}
	}
	return result;
}

struct s_interpolating_object_view
{
	byte unknown000[0xc1];
	byte unknown0c1 : 1;
	byte interpolating : 1;
	byte : 6;
};

struct s_interpolating_object_header
{
	byte unknown00[8];
	s_interpolating_object_view *object;
};

/* the interpolated values, read through the global at each use */
#define INTERPOLATED_VALUES ((s_interpolated_values *)g_object_interpolated_values)

static __forceinline long real_to_long(real value);
static inline long real_to_long(real value)
{
	long result;
	__asm
	{
		fld value
		fistp result
	}
	return result;
}

/* starts blending an object's named value from its current value to `value`
   over `frames` (30 per second), reusing the entry it already has, else a free
   one, else the oldest */
// @retail 0x10ab80
void object_interpolated_value_start(long object_index, long name, real value, real frames)
{
	real seconds = frames * (1.0f / 30.0f);

	if (object_index != NONE && name && name != NONE)
	{
		long index = NONE;
		real current_value;
		real initial_value = object_interpolated_value_get(object_index, name, &current_value, &index) ? current_value : value;

		if (index == NONE)
		{
			long oldest_index = NONE;
			long oldest_time = 0x7fffffff;

			for (unsigned long i = 0; i < 32; i++)
			{
				if (INTERPOLATED_VALUES->object_indices[i] == NONE)
				{
					index = i;
					break;
				}
				if (INTERPOLATED_VALUES->entries[i].start_time < oldest_time)
				{
					oldest_time = INTERPOLATED_VALUES->entries[i].start_time;
					oldest_index = i;
				}
			}
			if (index == NONE)
				index = oldest_index;
		}

		s_interpolating_object_view *object = ((s_interpolating_object_header *)g_object_headers->data)[object_index & 0xffff].object;

		INTERPOLATED_VALUES->object_indices[index] = object_index;
		INTERPOLATED_VALUES->entries[index].name = name;
		INTERPOLATED_VALUES->entries[index].initial_value = initial_value;
		INTERPOLATED_VALUES->entries[index].final_value = value;
		INTERPOLATED_VALUES->entries[index].start_time = g_game_time_globals->game_time;
		INTERPOLATED_VALUES->entries[index].duration = real_to_long((real)g_game_time_globals->ticks_per_second * (0.0f > seconds ? 0.0f : seconds));
		object->interpolating = true;
	}
}
