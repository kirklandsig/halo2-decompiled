/* A capsule's description holds its user value, radius and two endpoints. The callbacks of the capsule type copy
   it out of a capsule or apply it to one. Applying it puts the radius in the fourth component of both endpoints
   and leaves the shape's separate radius unchanged. */

#ifndef PHYSLIB_CAPSULE_DESCRIPTION_H
#define PHYSLIB_CAPSULE_DESCRIPTION_H

#include "physlib_shape_export.h"
#include "layout_checks.h"
#include <xmmintrin.h>

/* The get and set callbacks use this layout of the capsule description and copy the radius bits
   as a word. Two other views of the same record use a float radius. s_physlib_capsule_description
   sets the defaults. s_physlib_rounded_primitive_settings names the endpoints first and second. */
struct s_physlib_capsule_values : s_physlib_shape_export_values
{
	char endpoint_alignment_padding[8];
	__m128 endpoint_a;
	__m128 endpoint_b;
};

/* The live capsule shape as the get and set callbacks see it. */
class c_physlib_capsule_description_view : public c_physlib_shape_export_view
{
public:
	__m128 endpoint_a;
	__m128 endpoint_b;

	void physlib_capsule_get_description(s_physlib_capsule_values *out) const;
	void physlib_capsule_set_description(s_physlib_capsule_values const *description);
};

CHECK_OFFSET(s_physlib_capsule_values, endpoint_a, 0x10);
CHECK_SIZE(s_physlib_capsule_values, 0x30);

#endif
