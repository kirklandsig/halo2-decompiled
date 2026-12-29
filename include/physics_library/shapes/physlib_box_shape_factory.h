/* Creates a box shape on the heap from its description. */

#ifndef PHYSLIB_BOX_SHAPE_FACTORY_H
#define PHYSLIB_BOX_SHAPE_FACTORY_H

class c_physlib_allocated_box;
struct s_physlib_rounded_primitive_settings;

/* Creates a box from info.user_value, info.radius and the half extents in info.first.
   The box stores the smallest half extent in the fourth component. */
c_physlib_allocated_box *__cdecl physlib_box_type_create(s_physlib_rounded_primitive_settings const &info);

#endif
