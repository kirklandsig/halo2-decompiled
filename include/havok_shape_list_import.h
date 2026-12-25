/* The description callback updates a shape list's user value and collision filters in place. */

#ifndef HAVOK_SHAPE_LIST_IMPORT_H
#define HAVOK_SHAPE_LIST_IMPORT_H

class c_havok_shape_list_filters;
struct s_havok_shape_list_settings;

/* The child shapes stay in place. Filters change only if the description supplies one per child. */
void __cdecl havok_shape_list_apply_description(
	c_havok_shape_list_filters *object, s_havok_shape_list_settings const *description);

#endif
