/* The export callback copies the shape's user value and appends the sphere centers and radii to the
   description without clearing existing entries. */

#ifndef HAVOK_MULTISPHERE_DESCRIPTION_EXPORT_H
#define HAVOK_MULTISPHERE_DESCRIPTION_EXPORT_H

#include <xmmintrin.h>
#include "shape_user_value.h"

struct s_havok_multisphere_description;

class c_havok_multisphere_source : public c_havok_shape_user_value
{
public:
	long vector_count;
	// This view marks the start of the shape's array. Export reads vector_count centers,
	// each with its radius in the fourth component.
	__m128 vectors[1];

	void havok_multisphere_export_description(s_havok_multisphere_description *out) const;
};

void __cdecl havok_multisphere_type_get_description(
	c_havok_multisphere_source const *object, s_havok_multisphere_description *out);

#endif
