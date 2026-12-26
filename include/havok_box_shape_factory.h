/* Creates a box shape on the heap from its description. */

#ifndef HAVOK_BOX_SHAPE_FACTORY_H
#define HAVOK_BOX_SHAPE_FACTORY_H

class c_havok_allocated_box;
struct s_havok_rounded_primitive_settings;

/* The description supplies the user value, rounding radius and half extents in info.first.
   The box stores the smallest half extent in the fourth component. */
c_havok_allocated_box *__cdecl havok_box_type_create(s_havok_rounded_primitive_settings const &info);

#endif
