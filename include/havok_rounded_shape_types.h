/* Havok identifies shapes with a radius through a shared descriptor and its parent shape type. */

#ifndef HAVOK_ROUNDED_SHAPE_TYPES_H
#define HAVOK_ROUNDED_SHAPE_TYPES_H

struct s_havok_rounded_shape_type;
class c_havok_type_descriptor;

extern s_havok_rounded_shape_type g_havok_rounded_shape_type;

/* Multispheres inherit from this parent too, with the radius stored separately for each sphere. */
extern c_havok_type_descriptor g_havok_rounded_shape_parent_type;

/* Shapes cast themselves to this type to return the shared descriptor g_havok_rounded_shape_type.
   The method reads nothing from the shape. */
struct c_havok_shape_descriptor_provider
{
	s_havok_rounded_shape_type *havok_radius_shape_get_type();
};

#endif
