/* Builds a shape list, a collision shape made of child shapes, from a description of its children and their
   collision filters. */

#ifndef HAVOK_SHAPE_LIST_FACTORY_H
#define HAVOK_SHAPE_LIST_FACTORY_H

class c_havok_referenced_object;
struct s_havok_shape_list_info;

/* Creates a new list from the description and returns it. The list takes a reference to each child.
   If the description does not have as many filters as children, every child gets a null filter.
   The description needs a child at every index: a null one leaves its slot unwritten, and the destructor
   dereferences every slot. Bounds queries also need at least one child. */
c_havok_referenced_object *__cdecl havok_shape_list_create(s_havok_shape_list_info const *description);

#endif
