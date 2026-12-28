// @flags /O2 /GL-
// Moves the children of a shape list between the list and its description, the record from which a list is created.
// The list stores each child with its collision filter. The description keeps the shapes and the filters in
// separate arrays with matching indices.

#include "physics_shape_list.h"

// Fills the description from the list. Each entry is split into a shape and a collision filter at the same index of
// the two arrays. The description also gets the list's user value.
// @retail 0x2fc200
void c_havok_shape_list_storage::havok_shape_list_export_entries(s_havok_shape_list_info *description) const
{
	havok_shape_get_user_value(&description->user_value);
	description->child_shapes.size = 0;
	long count = pairs.size;
	description->child_shapes.resize(count);
	description->child_filters.resize(count);
	for (long i = 0; i < count; i++)
	{
		description->child_shapes.data[i] = pairs.data[i].retained_object;
		description->child_filters.data[i] = pairs.data[i].collision_filter;
	}
}

// Builds the list entries by pairing each nonnull child with the filter at the same index.
// The list retains each nonnull child. A missing filter array gives each such child a null filter.
// A null child still counts toward the list size, but the loop leaves its entry untouched.
// @retail 0x2fc2a0
void c_havok_shape_list_storage::havok_shape_list_set_children(
	c_havok_referenced_object **shapes, long child_count, c_havok_referenced_object **filters)
{
	pairs.resize(child_count);
	for (long i = 0; i < child_count; i++)
	{
		if (shapes[i] != 0)
		{
			pairs.data[i].retained_object = shapes[i];
			pairs.data[i].collision_filter = filters != 0 ? filters[i] : 0;
			shapes[i]->reference_count++;
		}
	}
}
