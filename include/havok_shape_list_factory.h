/* The shape list factory builds a collision shape from a description of its children and filters. */

#ifndef HAVOK_SHAPE_LIST_FACTORY_H
#define HAVOK_SHAPE_LIST_FACTORY_H

class c_havok_referenced_object;
struct s_havok_shape_list_info;

/* Return a new list retaining each nonnull child. A mismatched filter count gives those children
   null filters. Supply a child at every index. A null input leaves its slot unwritten, and the
   destructor dereferences every slot. Bounds queries also require at least one child. */
c_havok_referenced_object *__cdecl havok_shape_list_create(s_havok_shape_list_info const *lists);

#endif
