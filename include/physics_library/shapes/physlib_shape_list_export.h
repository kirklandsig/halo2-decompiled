/* Fills a description from a live shape list. The type descriptor of shape lists holds this function as a callback.
   It saves the list's user value and splits child shapes and collision filters into separate arrays. */

#ifndef PHYSLIB_SHAPE_LIST_EXPORT_H
#define PHYSLIB_SHAPE_LIST_EXPORT_H

class c_physlib_shape_list_storage;
struct s_physlib_shape_list_info;

/* Copies the list's user value, child pointers and collision filters into the description.
   The two arrays use the same child indices. Copying a pointer does not take a reference. */
void __cdecl physlib_shape_list_export_description(
	c_physlib_shape_list_storage const *object, s_physlib_shape_list_info *description);

#endif
