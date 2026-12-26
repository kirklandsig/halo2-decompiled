/* The description callback updates a shape list's user value and collision filters in place. */

#ifndef HAVOK_SHAPE_LIST_IMPORT_H
#define HAVOK_SHAPE_LIST_IMPORT_H

#include "layout_checks.h"
#include "shape_user_value.h"

/* The array index is the child key. The first word holds the shape's address. */
struct s_havok_shape_filter_entry
{
	long child_shape;
	long collision_filter;
};

/* Filter updates read the user value and copy the second array of s_havok_shape_list_info as filter values. */
struct s_havok_shape_list_settings
{
	long user_value;
	char child_shapes[0xc];
	struct
	{
		long *data;
		int size;
	} child_filters;
};

class c_havok_shape_list_filters
{
public:
	c_havok_shape_user_value shape_header;
	s_havok_shape_filter_entry *entries;
	int count;

	void havok_shape_list_apply_filters(s_havok_shape_list_settings const *description);
};

CHECK_SIZE(s_havok_shape_filter_entry, 8);
CHECK_OFFSET(s_havok_shape_list_settings, child_filters, 0x10);
CHECK_SIZE(s_havok_shape_list_settings, 0x18);
CHECK_OFFSET(c_havok_shape_list_filters, entries, 0xc);
CHECK_SIZE(c_havok_shape_list_filters, 0x14);

/* The child shapes stay in place. Filters change only if the description supplies one per child. */
void __cdecl havok_shape_list_apply_description(
	c_havok_shape_list_filters *object, s_havok_shape_list_settings const *description);

#endif
