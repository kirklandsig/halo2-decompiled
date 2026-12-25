/* The export callback saves the list's user value and splits child shapes and collision filters into
   separate arrays. */

#ifndef HAVOK_SHAPE_LIST_EXPORT_H
#define HAVOK_SHAPE_LIST_EXPORT_H

class c_havok_shape_list_storage;
struct s_havok_shape_list_info;

void __cdecl havok_shape_list_export_description(
	c_havok_shape_list_storage const *object, s_havok_shape_list_info *lists);

#endif
