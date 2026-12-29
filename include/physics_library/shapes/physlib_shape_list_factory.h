/* Builds a shape list, a collision shape made of child shapes, from a description of its children and their
   collision filters. */

#ifndef PHYSLIB_SHAPE_LIST_FACTORY_H
#define PHYSLIB_SHAPE_LIST_FACTORY_H

class c_physlib_referenced_object;
struct s_physlib_shape_list_info;

/* Creates a new list from the description and returns it. The list takes a reference to each child.
   If the description does not have as many filters as children, each nonnull child gets filter key zero.
   The description needs a child at every index: a null one leaves its slot unwritten, and the destructor
   dereferences every slot. Bounds queries also need at least one child. */
c_physlib_referenced_object *__cdecl physlib_shape_list_create(s_physlib_shape_list_info const *description);

#endif
