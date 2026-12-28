// @flags /O2 /Gr
// This file fills the table of type conversions that script expressions and function returns share.
// Each of its 62 rows selects the requested type. The column selects the source type.
// Start at hs_cast_table_initialize, at the end. The two functions before it convert an object or
// a scenario name to an object list. The conversions of numbers, strings and enums are in hs_scalar_casts.cpp.

#include "base_definitions.h"
#include "hs.h"
#include "hs_scheduler.h"
#include "hs_game_evaluators.h"
#include "hs_cast_table.h"
#include "object_base_type.h"
#include "object_list_creation.h"
#include "virtual_memory.h"
#include "hs_scalar_casts.h"

// Builds a list containing the object assigned to a scenario name. An invalid or unassigned name returns NONE.
// Each reference links one object into the list. If no reference is free,
// object_list_prepend still increments the count, so the empty list reports one object.
// @retail 0x20a130
long __stdcall hs_cast_name_to_list(script_value object_name)
{
	long list_index = NONE;
	if (object_name.short_integer >= 0 && object_name.short_integer < k_scenario_object_name_count)
	{
		long object_index = g_object_indices_by_name[object_name.short_integer];
		if (object_index != NONE)
		{
			list_index = object_list_create();
			// If object_list_create still returns NONE after freeing unreferenced lists, prepend gets NONE.
			// The console indexes slot 0xffff. The port skips it.
			object_list_prepend(list_index, object_index);
		}
	}
	return list_index;
}

// Builds a list containing one object. A missing object returns NONE without allocating a list.
// Each reference links one object into the list. If no reference is free,
// object_list_prepend still increments the count, so the empty list reports one object.
// @retail 0x20a170
long __stdcall hs_cast_create_singleton_list(long object_index)
{
	long list_index = NONE;
	if (object_index != NONE)
	{
		list_index = object_list_create();
		// If object_list_create still returns NONE after freeing unreferenced lists, prepend gets NONE.
		// The console indexes slot 0xffff. The port skips it.
		object_list_prepend(list_index, object_index);
	}
	return list_index;
}

// The table passes each argument and result in a 32-bit slot, regardless of the script type.
typedef long (__stdcall *t_runtime_cast)(long);
extern t_runtime_cast g_hs_type_cast_table[k_hs_type_count * k_hs_type_count];

#define SCRIPT_VALUE_CONVERSION(destination, source) g_hs_type_cast_table[(destination) * k_hs_type_count + (source)]

// Fills the script type conversion table for void, boolean, numeric and object list results.
// Only the listed pairs have entries in this table. The interpreter converts a scenario name
// to an object directly when the caller requests an object.
// @retail 0x20a1a0
void hs_cast_table_initialize(void)
{
	for (long source = _hs_type_boolean; source < k_hs_type_count; source++)
		SCRIPT_VALUE_CONVERSION(_hs_type_void, source) = callback_return_zero;

	// A real or long integer converts to true only when all 32 bits are zero. Negative zero gives false.
	SCRIPT_VALUE_CONVERSION(_hs_type_boolean, _hs_type_real) = (t_runtime_cast)hs_cast_dword_is_zero;
	SCRIPT_VALUE_CONVERSION(_hs_type_boolean, _hs_type_long_integer) = (t_runtime_cast)hs_cast_dword_is_zero;

	// Enum values start at zero, but their real equivalents start at one.
	SCRIPT_VALUE_CONVERSION(_hs_type_real, _hs_type_game_difficulty) = (t_runtime_cast)hs_cast_one_based_enum_value;
	SCRIPT_VALUE_CONVERSION(_hs_type_real, _hs_type_team) = (t_runtime_cast)hs_cast_one_based_enum_value;
	SCRIPT_VALUE_CONVERSION(_hs_type_real, _hs_type_actor_type) = (t_runtime_cast)hs_cast_one_based_enum_value;
	SCRIPT_VALUE_CONVERSION(_hs_type_real, _hs_type_hud_corner) = (t_runtime_cast)hs_cast_one_based_enum_value;
	SCRIPT_VALUE_CONVERSION(_hs_type_real, _hs_type_model_state) = (t_runtime_cast)hs_cast_one_based_enum_value;
	SCRIPT_VALUE_CONVERSION(_hs_type_real, _hs_type_network_event) = (t_runtime_cast)hs_cast_one_based_enum_value;

	SCRIPT_VALUE_CONVERSION(_hs_type_object_list, _hs_type_object) = (t_runtime_cast)hs_cast_create_singleton_list;
	SCRIPT_VALUE_CONVERSION(_hs_type_object_list, _hs_type_unit) = (t_runtime_cast)hs_cast_create_singleton_list;
	SCRIPT_VALUE_CONVERSION(_hs_type_object_list, _hs_type_vehicle) = (t_runtime_cast)hs_cast_create_singleton_list;
	SCRIPT_VALUE_CONVERSION(_hs_type_object_list, _hs_type_weapon) = (t_runtime_cast)hs_cast_create_singleton_list;
	SCRIPT_VALUE_CONVERSION(_hs_type_object_list, _hs_type_device) = (t_runtime_cast)hs_cast_create_singleton_list;
	SCRIPT_VALUE_CONVERSION(_hs_type_object_list, _hs_type_scenery) = (t_runtime_cast)hs_cast_create_singleton_list;

	SCRIPT_VALUE_CONVERSION(_hs_type_boolean, _hs_type_short_integer) = (t_runtime_cast)hs_cast_short_is_zero;
	SCRIPT_VALUE_CONVERSION(_hs_type_boolean, _hs_type_string) = (t_runtime_cast)hs_cast_string_is_empty;
	SCRIPT_VALUE_CONVERSION(_hs_type_real, _hs_type_short_integer) = (t_runtime_cast)hs_cast_float_from_int16;
	SCRIPT_VALUE_CONVERSION(_hs_type_real, _hs_type_long_integer) = (t_runtime_cast)hs_cast_float_from_int32;
	SCRIPT_VALUE_CONVERSION(_hs_type_short_integer, _hs_type_real) = (t_runtime_cast)hs_cast_truncate_float_to_int16;
	SCRIPT_VALUE_CONVERSION(_hs_type_short_integer, _hs_type_long_integer) = (t_runtime_cast)hs_cast_narrow_integer;
	SCRIPT_VALUE_CONVERSION(_hs_type_long_integer, _hs_type_real) = (t_runtime_cast)hs_cast_truncate_float_to_int32;
	SCRIPT_VALUE_CONVERSION(_hs_type_long_integer, _hs_type_short_integer) = (t_runtime_cast)hs_cast_sign_extend_integer;

	SCRIPT_VALUE_CONVERSION(_hs_type_object_list, _hs_type_object_name) = (t_runtime_cast)hs_cast_name_to_list;
	SCRIPT_VALUE_CONVERSION(_hs_type_object_list, _hs_type_unit_name) = (t_runtime_cast)hs_cast_name_to_list;
	SCRIPT_VALUE_CONVERSION(_hs_type_object_list, _hs_type_vehicle_name) = (t_runtime_cast)hs_cast_name_to_list;
	SCRIPT_VALUE_CONVERSION(_hs_type_object_list, _hs_type_weapon_name) = (t_runtime_cast)hs_cast_name_to_list;
	SCRIPT_VALUE_CONVERSION(_hs_type_object_list, _hs_type_device_name) = (t_runtime_cast)hs_cast_name_to_list;
	SCRIPT_VALUE_CONVERSION(_hs_type_object_list, _hs_type_scenery_name) = (t_runtime_cast)hs_cast_name_to_list;
	SCRIPT_VALUE_CONVERSION(_hs_type_object_list, _hs_type_ai) = (t_runtime_cast)ai_build_object_list;
}
