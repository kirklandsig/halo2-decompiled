/* Fills a description from a live shape list. The type descriptor of shape lists holds this function as a callback.
   It saves the list's user value and splits child shapes and collision filters into separate arrays. */

#ifndef HAVOK_SHAPE_LIST_EXPORT_H
#define HAVOK_SHAPE_LIST_EXPORT_H

class c_havok_shape_list_storage;
struct s_havok_shape_list_info;

/* Copies the list's user value, child pointers and collision filters into the description.
   The two arrays use the same child indices. Copying a pointer does not take a reference. */
void __cdecl havok_shape_list_export_description(
	c_havok_shape_list_storage const *object, s_havok_shape_list_info *description);

#endif
