// @flags /O2 /GL-
// A multisphere, one shape made of up to eight spheres, exports its user value and sphere geometry into a shape
// description, the record that a shape can be built from.
// The callback in havok_multisphere_description_export.cpp calls the export here.

#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "havok_multisphere_description_export.h"

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_sphere_vector_array, __m128);

// The description of a multisphere: its user value and an array of sphere centers, each with the radius in the
// fourth component. Export appends vectors. The release callback sees the same record as
// c_havok_multisphere_array_owner.
struct s_havok_multisphere_description
{
	long user_value;
	s_havok_sphere_vector_array vectors;
};

// Copies the shape's user value and sphere vectors into out.
// The user value replaces the old one, and the sphere vectors follow any already in the array.
// @retail 0x2fc820
void c_havok_multisphere_source::havok_multisphere_export_description(s_havok_multisphere_description *out) const
{
	havok_shape_get_user_value(&out->user_value);
	for (long i = 0; i < vector_count; i++)
	{
		out->vectors.next_slot() = vectors[i];
	}
}
