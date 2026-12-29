// @flags /O2 /arch:SSE /Gr
/* Lets scripts blend the function values of objects. A function value is a named number that drives tints,
   sounds and effects. Each of the 32 entries of g_object_interpolated_values blends one named value of one
   object from a first to a last value over a time, and then holds the last. */

#include "base_definitions.h"
#include "globals.h"
#include "object_interpolated_values_setup.h"
#include "object_interpolated_values.h"
#include "object_datum.h"
#include "layout_checks.h"

/* Later than any start of a blend. The search for the oldest blend begins with it. */
enum { k_latest_blend_start_tick = 0x7fffffff };

// Returns true if the table contains this object's named blend and writes its current value and index.
// A finished blend still supplies its final value. A missing entry returns false, sets the index
// to NONE and leaves the value untouched.
// @retail 0x10aac0
bool object_interpolated_value_get(long object_index, long name, real *value, long *blend_index)
{
	bool result = false;

	*blend_index = NONE;
	if (object_index != NONE)
	{
		s_interpolated_values *values = &g_object_interpolated_values->table;

		for (long i = 0; i < NUMBEROF(values->object_indices); i++)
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
				*blend_index = i;
				result = true;
				break;
			}
		}
	}
	return result;
}

// A view of s_object_common_datum for the flag that a blend sets on its object.
// Offset 0xc1 is motion_state_flags, the high byte of rigid_body_flags.
// s_scripted_object clears the same bit through the word.
// The header view below puts the object pointer at offset 8, as in s_object_header_datum.
struct s_interpolating_object_view
{
	byte unknown000[offsetof(s_object_common_datum, motion_state_flags)];
	byte : _object_may_have_interpolated_values_bit - 8;
	byte may_have_interpolated_values : 1;
	byte : 6;
};

struct s_interpolating_object_header
{
	byte unknown00[offsetof(s_object_header_datum, object)];
	s_interpolating_object_view *object;
};

/* Read through the global at each use, to match the original's code. */
#define INTERPOLATED_VALUES (&g_object_interpolated_values->table)

/* Rounds a real number to an integer by the current floating-point rounding mode. Declared twice to match the
   original's code. */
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

// Blends an object's named value from its current value to the target over the given number of script frames.
// A new name starts at the target value and replaces the oldest blend if every slot is taken.
// @retail 0x10ab80
void object_interpolated_value_start(long object_index, long name, real target, real frames)
{
	real seconds = frames * (1.0f / k_object_script_frames_per_second);

	if (object_index != NONE && name && name != NONE)
	{
		long index = NONE;
		real current_value;
		// Start from an existing entry's current value, whether blending or already held.
		real initial_value = object_interpolated_value_get(object_index, name, &current_value, &index)
			? current_value : target;

		// A new blend takes the first free slot, or the oldest occupied slot if the table is full.
		if (index == NONE)
		{
			long oldest_index = NONE;
			long oldest_time = k_latest_blend_start_tick;

			for (unsigned long i = 0; i < k_object_interpolated_value_count; i++)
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

		s_interpolating_object_view *object = ((s_interpolating_object_header *)g_object_headers->data)[
			object_index & k_object_pool_index_mask].object;

		INTERPOLATED_VALUES->object_indices[index] = object_index;
		INTERPOLATED_VALUES->entries[index].name = name;
		INTERPOLATED_VALUES->entries[index].initial_value = initial_value;
		INTERPOLATED_VALUES->entries[index].final_value = target;
		INTERPOLATED_VALUES->entries[index].start_time = g_game_time_globals->game_time;
		INTERPOLATED_VALUES->entries[index].duration = real_to_long(
			(real)g_game_time_globals->ticks_per_second * (0.0f > seconds ? 0.0f : seconds));
		object->may_have_interpolated_values = true;
	}
}
