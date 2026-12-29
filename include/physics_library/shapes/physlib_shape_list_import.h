/* Updates the user value and collision filters of an existing shape list from a description.
   The child shapes stay in place. */

#ifndef PHYSLIB_SHAPE_LIST_IMPORT_H
#define PHYSLIB_SHAPE_LIST_IMPORT_H

#include "layout_checks.h"
#include "shape_user_value.h"

/* One child of a live shape list with its collision filter. The first word holds the shape's address.
   The array index is the child key. */
struct s_physlib_shape_filter_entry
{
	long child_shape;
	long collision_filter;
};

/* Filter updates read the user value and the second array of s_physlib_shape_list_info.
   The 12 bytes of child_shapes hold the first array's pointer, size and capacity flags.
   The update skips that array and reads the collision filters from the second one. */
struct s_physlib_shape_list_settings
{
	long user_value;
	char child_shapes[0xc];
	struct
	{
		long *data;
		int size;
	} child_filters;
};

/* This view of a live shape list includes the reference header, the user value, the entries and their count. */
class c_physlib_shape_list_update_view
{
public:
	c_physlib_shape_user_value shape_header;
	s_physlib_shape_filter_entry *entries;
	int count;

	/* Sets the user value, and the filters if the description has one per child. */
	void physlib_shape_list_apply_settings(s_physlib_shape_list_settings const *description);
};

CHECK_SIZE(s_physlib_shape_filter_entry, 8);
CHECK_OFFSET(s_physlib_shape_list_settings, child_filters, 0x10);
CHECK_SIZE(s_physlib_shape_list_settings, 0x18);
CHECK_OFFSET(c_physlib_shape_list_update_view, entries, 0xc);
CHECK_SIZE(c_physlib_shape_list_update_view, 0x14);

/* Copies the description's user value into the list and leaves the child shapes in place.
   Filters change only if the description supplies one per child. */
void __cdecl physlib_shape_list_apply_description(
	c_physlib_shape_list_update_view *object, s_physlib_shape_list_settings const *description);

#endif
