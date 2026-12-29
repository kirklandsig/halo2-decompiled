/* The physics library identifies shapes with a radius through a shared descriptor and its parent shape type. */

#ifndef PHYSLIB_ROUNDED_SHAPE_TYPES_H
#define PHYSLIB_ROUNDED_SHAPE_TYPES_H

struct s_physlib_rounded_shape_type;
class c_physlib_type_descriptor;

extern s_physlib_rounded_shape_type g_physlib_rounded_shape_type;

/* Multispheres inherit from this parent too, with the radius stored separately for each sphere. */
extern c_physlib_type_descriptor g_physlib_rounded_shape_parent_type;

/* Shapes cast themselves to this type to return the shared descriptor g_physlib_rounded_shape_type.
   The method reads nothing from the shape. */
struct c_physlib_shape_descriptor_provider
{
	s_physlib_rounded_shape_type *physlib_radius_shape_get_type();
};

#endif
