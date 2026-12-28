// @flags /O2 /Ob1 /arch:SSE /Gr
/* Object values that scripts change: clears the named values that a script blends on an object, one or all
   of them, and starts the fade of an object's recent shield damage toward a value. The named values are set
   in object_interpolated_values.cpp. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "object_interpolated_values_setup.h"
#include "object_script_values.h"
#include "object_value_fades.h"

enum { k_maximum_object_fade_ticks = 0x7f };

/* Stops blending the object's value with this name; its entry becomes free. */
// @retail 0x10aca0
void object_interpolated_value_clear(long object_index, long name)
{
	if (object_index != NONE && name && name != NONE)
	{
		s_interpolated_values *values = &g_object_interpolated_values->table;
		for (long index = 0; index < k_object_interpolated_value_count; index++)
		{
			if (values->object_indices[index] == object_index && values->entries[index].name == name)
				values->object_indices[index] = NONE;
		}
	}
}

/* Stops blending all the object's named values. Also called when the object is deleted. */
// @retail 0x10ace0
void object_interpolated_values_clear_all(long object_index)
{
	if (object_index != NONE)
	{
		s_scripted_object *object = SCRIPTED_OBJECT_GET(object_index);
		if (TEST_FIELD_BIT(object->may_have_interpolated_values))
		{
			s_interpolated_values *values = &g_object_interpolated_values->table;
			for (long index = 0; index < k_object_interpolated_value_count; index++)
			{
				if (values->object_indices[index] == object_index)
					values->object_indices[index] = NONE;
			}
			object->may_have_interpolated_values = false;
		}
	}
}

/* Fades the object's recent shield damage to the target over a time in seconds, at most 127 ticks. A time
   that rounds to no tick sets it at once. The target holds until another call. Target and time both zero
   clear the value and restore normal decay. */
// @retail 0x10ad90
void object_recent_shield_damage_fade_start(long object_index, real target, real seconds)
{
	if (object_index != NONE)
	{
		s_scripted_object *object = SCRIPTED_OBJECT_GET(object_index);
		if (target == 0.0f && seconds == 0.0f)
		{
			object->overrides_shield_damage_decay = false;
			object->recent_shield_damage = 0.0f;
			object->lingering_shield_damage = 0.0f;
			object->shield_damage_ticks = NONE;
		}
		else
		{
			long ticks = real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
			if (ticks > k_maximum_object_fade_ticks)
				ticks = k_maximum_object_fade_ticks;
			object->shield_damage_ticks = (char)ticks;
			if (object->shield_damage_ticks == 0)
			{
				real *value = &object->recent_shield_damage;
				*value = target;
				real *rate = &object->lingering_shield_damage;
				*(volatile real *)rate = 0.0f; /* Written this way to match the original's code. */
			}
			else
			{
				real *rate = &object->lingering_shield_damage;
				*rate = (target - object->recent_shield_damage) / object->shield_damage_ticks;
			}
			object->overrides_shield_damage_decay = true;
		}
	}
}
