/* The shape list factory builds a collision shape from a description of its children and filters. */

#ifndef HAVOK_SHAPE_LIST_FACTORY_H
#define HAVOK_SHAPE_LIST_FACTORY_H

class c_havok_referenced_object;
struct s_havok_shape_list_info;

/* Return the new list with a reference to each nonnull child. If the filter count differs from the child
   count, those children get null filters. A null child still occupies an index. */
c_havok_referenced_object *__cdecl havok_shape_list_create(s_havok_shape_list_info const *lists);

#endif
