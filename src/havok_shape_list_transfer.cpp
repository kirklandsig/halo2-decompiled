// @flags /O2 /GL-
// A shape list stores each child with its collision filter. Its description
// keeps the shapes and filters in separate arrays with matching indices.

#include "physics_shape_list.h"

// Splits the entries into separate arrays of shapes and collision filters with matching indices.
// The exported description also carries the user value of the list itself.
// @retail 0x2fc200
void c_havok_shape_list_storage::havok_shape_list_export_entries(s_havok_shape_list_info *lists) const
{
	havok_shape_get_user_value(&lists->user_value);
	lists->child_shapes.size = 0;
	long count = pairs.size;
	lists->child_shapes.resize(count);
	lists->child_filters.resize(count);
	for (long i = 0; i < count; i++)
	{
		lists->child_shapes.data[i] = pairs.data[i].retained_object;
		lists->child_filters.data[i] = pairs.data[i].collision_filter;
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
