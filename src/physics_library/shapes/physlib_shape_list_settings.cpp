// @flags /O2 /GL-
// A shape list can take new collision filters from a description without replacing its children.

#include "physlib_shape_list_import.h"
#include "shape_user_value.h"

// Sets the list's user value and copies the filters if the description supplies one per child.
// A mismatched filter count leaves all filters intact. The user value still changes.
// @retail 0x2fc0e0
void c_physlib_shape_list_update_view::physlib_shape_list_apply_settings(s_physlib_shape_list_settings const *description)
{
	shape_header.physlib_shape_set_user_value(&description->user_value);
	int child_count = count;
	if (description->child_filters.size == child_count)
	{
		for (int i = 0; i < child_count; i++)
		{
			entries[i].collision_filter = description->child_filters.data[i];
		}
	}
}
