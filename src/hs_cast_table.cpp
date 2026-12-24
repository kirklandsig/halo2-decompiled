#include "base_definitions.h"
#include "hs.h"

// @flags /O2 /Gr

extern long *g_object_indices_by_name;
long object_list_create(void);
void object_list_prepend(long list_index, long object_index);

// Looks up a scenario object name and returns a list containing that object, or -1 if absent.
// @retail 0x20a130
long __stdcall hs_cast_name_to_list(script_value value)
{
	long result = NONE;
	if (value.s >= 0 && value.s < 0x280)
	{
		long object_index = g_object_indices_by_name[value.s];
		if (object_index != NONE)
		{
			result = object_list_create();
			object_list_prepend(result, object_index);
		}
	}
	return result;
}

// Creates a list containing the given object or returns -1 if there is no object.
// @retail 0x20a170
long __stdcall hs_cast_create_singleton_list(long object_index)
{
	long result = NONE;
	if (object_index != NONE)
	{
		result = object_list_create();
		object_list_prepend(result, object_index);
	}
	return result;
}

// Slots of the type cast table g_hs_type_cast_table; they start at zero, as in retail,
// and hs_cast_table_initialize below stores these casts into them at run time (verified
// at 0x20a1e9 and 0x20a25c: 0x4f7640 and 0x4f7658 are slots 31 * 62 + 50 and
// 31 * 62 + 56 of the table at g_hs_type_cast_table). The names are the table's own slots.


typedef long (__stdcall *t_runtime_cast)(long);
extern t_runtime_cast g_hs_type_cast_table[0x3e * 0x3e];
long __stdcall callback_return_zero(long unused);
long __stdcall ai_build_object_list(long ai_index);
script_value __stdcall hs_cast_number_to_boolean(script_value value);
script_value __stdcall hs_cast_short_is_zero(script_value value);
script_value __stdcall hs_cast_string_is_empty(script_value value);
script_value __stdcall hs_cast_float_from_int16(script_value value);
script_value __stdcall hs_cast_float_from_int32(script_value value);
script_value __stdcall hs_cast_one_based_enum_value(script_value value);
script_value __stdcall hs_cast_truncate_float_to_int16(script_value value);
int __stdcall hs_cast_truncate_float_to_int32(script_value value);
int __stdcall hs_cast_sign_extend_integer(script_value value);
script_value __stdcall hs_cast_narrow_integer(script_value value);

// Registers the conversions to void, boolean, numeric and object list types in the script runtime.
// @retail 0x20a1a0
void hs_cast_table_initialize(void)
{
    for (long i = 5; i < 62; i++)
        g_hs_type_cast_table[4 * 62 + i] = callback_return_zero;
    g_hs_type_cast_table[5 * 62 + 6] = (t_runtime_cast)hs_cast_number_to_boolean;
    g_hs_type_cast_table[5 * 62 + 8] = (t_runtime_cast)hs_cast_number_to_boolean;
    g_hs_type_cast_table[6 * 62 + 44] = (t_runtime_cast)hs_cast_one_based_enum_value;
    g_hs_type_cast_table[6 * 62 + 45] = (t_runtime_cast)hs_cast_one_based_enum_value;
    g_hs_type_cast_table[6 * 62 + 46] = (t_runtime_cast)hs_cast_one_based_enum_value;
    g_hs_type_cast_table[6 * 62 + 47] = (t_runtime_cast)hs_cast_one_based_enum_value;
    g_hs_type_cast_table[6 * 62 + 48] = (t_runtime_cast)hs_cast_one_based_enum_value;
    g_hs_type_cast_table[6 * 62 + 49] = (t_runtime_cast)hs_cast_one_based_enum_value;
    g_hs_type_cast_table[31 * 62 + 50] = (t_runtime_cast)hs_cast_create_singleton_list;
    g_hs_type_cast_table[31 * 62 + 51] = (t_runtime_cast)hs_cast_create_singleton_list;
    g_hs_type_cast_table[31 * 62 + 52] = (t_runtime_cast)hs_cast_create_singleton_list;
    g_hs_type_cast_table[31 * 62 + 53] = (t_runtime_cast)hs_cast_create_singleton_list;
    g_hs_type_cast_table[31 * 62 + 54] = (t_runtime_cast)hs_cast_create_singleton_list;
    g_hs_type_cast_table[31 * 62 + 55] = (t_runtime_cast)hs_cast_create_singleton_list;
    g_hs_type_cast_table[5 * 62 + 7] = (t_runtime_cast)hs_cast_short_is_zero;
    g_hs_type_cast_table[5 * 62 + 9] = (t_runtime_cast)hs_cast_string_is_empty;
    g_hs_type_cast_table[6 * 62 + 7] = (t_runtime_cast)hs_cast_float_from_int16;
    g_hs_type_cast_table[6 * 62 + 8] = (t_runtime_cast)hs_cast_float_from_int32;
    g_hs_type_cast_table[7 * 62 + 6] = (t_runtime_cast)hs_cast_truncate_float_to_int16;
    g_hs_type_cast_table[7 * 62 + 8] = (t_runtime_cast)hs_cast_narrow_integer;
    g_hs_type_cast_table[8 * 62 + 6] = (t_runtime_cast)hs_cast_truncate_float_to_int32;
    g_hs_type_cast_table[8 * 62 + 7] = (t_runtime_cast)hs_cast_sign_extend_integer;
    g_hs_type_cast_table[31 * 62 + 56] = (t_runtime_cast)hs_cast_name_to_list;
    g_hs_type_cast_table[31 * 62 + 57] = (t_runtime_cast)hs_cast_name_to_list;
    g_hs_type_cast_table[31 * 62 + 58] = (t_runtime_cast)hs_cast_name_to_list;
    g_hs_type_cast_table[31 * 62 + 59] = (t_runtime_cast)hs_cast_name_to_list;
    g_hs_type_cast_table[31 * 62 + 60] = (t_runtime_cast)hs_cast_name_to_list;
    g_hs_type_cast_table[31 * 62 + 61] = (t_runtime_cast)hs_cast_name_to_list;
    g_hs_type_cast_table[31 * 62 + 19] = (t_runtime_cast)ai_build_object_list;
}
