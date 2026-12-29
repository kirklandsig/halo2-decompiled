/* The export callback copies the shape's user value and appends the sphere centers and radii to the
   description without clearing existing entries. */

#ifndef PHYSLIB_MULTISPHERE_DESCRIPTION_EXPORT_H
#define PHYSLIB_MULTISPHERE_DESCRIPTION_EXPORT_H

#include <xmmintrin.h>
#include "shape_user_value.h"

struct s_physlib_multisphere_description;

class c_physlib_multisphere_source : public c_physlib_shape_user_value
{
public:
	long vector_count;
	// This view marks the start of the shape's array. Export reads vector_count centers,
	// each with its radius in the fourth component.
	__m128 vectors[1];

	void physlib_multisphere_export_description(s_physlib_multisphere_description *out) const;
};

void __cdecl physlib_multisphere_type_get_description(
	c_physlib_multisphere_source const *object, s_physlib_multisphere_description *out);

#endif
