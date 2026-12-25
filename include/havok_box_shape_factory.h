/* Creates a box shape on the heap from its description. */

#ifndef HAVOK_BOX_SHAPE_FACTORY_H
#define HAVOK_BOX_SHAPE_FACTORY_H

class c_havok_allocated_box;
struct s_havok_rounded_primitive_settings;

/* The create operation of the type descriptor g_havok_box_shape_type. The description gives the user
   value, the radius and the half extents. */
c_havok_allocated_box *__cdecl havok_box_type_create(s_havok_rounded_primitive_settings const &info);

#endif
