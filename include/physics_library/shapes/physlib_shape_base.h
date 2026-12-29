/* Collision shapes carry a user value. Rounded shapes add a radius to their points, edges or faces. */

#ifndef PHYSLIB_SHAPE_BASE_H
#define PHYSLIB_SHAPE_BASE_H

#include "physlib_referenced_objects.h"
#include <xmmintrin.h>

/* Each shape description begins with the user value. */
struct s_physlib_shape_description_header
{
	long user_value;
};

/* A shape copies the user value from its description or starts with zero. */
class c_physlib_shape_base : public c_physlib_referenced_object
{
public:
	long user_value;

	c_physlib_shape_base()
	{
		user_value = 0;
	}
	c_physlib_shape_base(s_physlib_shape_description_header const &info)
	{
		user_value = info.user_value;
	}
};

/* The description from which a rounded shape is created. A sphere needs only the user value and radius, as in
   s_physlib_radius_description. A box adds one vector and a capsule uses both.
   The triangle description adds a third corner after these two vectors.
   This view reads the radius as a float. s_physlib_box_description and s_physlib_capsule_values
   copy its bits as a 32-bit integer. The box description ends before second. */
struct s_physlib_rounded_primitive_settings : s_physlib_shape_description_header
{
	float radius;
	long pad_08[2]; /* The vectors start on a 16-byte boundary. */
	__m128 first; /* Box half extents, first capsule endpoint or first triangle corner. */
	__m128 second; /* Second capsule endpoint or second triangle corner. */
};

/* The shape keeps the radius in local distance units. */
class c_physlib_rounded_shape_base : public c_physlib_shape_base
{
public:
	float radius;

	c_physlib_rounded_shape_base(s_physlib_rounded_primitive_settings const &info) : c_physlib_shape_base(info)
	{
		radius = info.radius;
	}
	c_physlib_rounded_shape_base(float shape_radius)
	{
		radius = shape_radius;
	}
};

#endif
