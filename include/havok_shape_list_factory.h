/* The shape list factory builds a collision shape from a description of its children and filters. */

#ifndef HAVOK_SHAPE_LIST_FACTORY_H
#define HAVOK_SHAPE_LIST_FACTORY_H

class c_havok_referenced_object;
struct s_havok_shape_list_info;

/* The caller receives a pointer to the reference header at the start of the new list. */
c_havok_referenced_object *__cdecl havok_shape_list_create(s_havok_shape_list_info const *lists);

#endif
