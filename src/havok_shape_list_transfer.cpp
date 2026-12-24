// @flags /O2 /GL-
// Havok (third-party physics library): an object with an array of pairs of
// reference-counted objects, filled from two lists and copied out into two.
#include "physics_shape_list.h"

// Copies the user value and separates list entries into parallel arrays of child shapes and filters.
// @retail 0x2fc200
void c_havok_shape_list_storage::havok_shape_list_export_entries(s_havok_shape_list_info *lists) const
{
	havok_shape_get_user_value(&lists->field_0);
	lists->field_4.size = 0;
	long count = pairs.size;
	lists->field_4.resize(count);
	lists->field_10.resize(count);
	for (long i = 0; i < count; i++)
	{
		lists->field_4.data[i] = pairs.data[i].field_0;
		lists->field_10.data[i] = pairs.data[i].field_4;
	}
}

// Fills the list with child shapes and optional filters and retains each nonnull child.
// @retail 0x2fc2a0
void c_havok_shape_list_storage::havok_shape_list_set_children(c_havok_referenced_object **first, long count, c_havok_referenced_object **second)
{
	pairs.resize(count);
	for (long i = 0; i < count; i++)
	{
		if (first[i] != 0)
		{
			pairs.data[i].field_0 = first[i];
			pairs.data[i].field_4 = second != 0 ? second[i] : 0;
			first[i]->reference_count++;
		}
	}
}
