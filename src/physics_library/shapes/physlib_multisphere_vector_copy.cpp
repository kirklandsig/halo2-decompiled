// @flags /O2 /GL-
// A multisphere, one shape made of up to eight spheres, exports its user value and sphere geometry into a shape
// description, the record that a shape can be built from.
// The callback in physlib_multisphere_description_export.cpp calls the export here.

#include <xmmintrin.h>
#include "physlib_growable_array.h"
#include "physlib_multisphere_description_export.h"

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_sphere_vector_array, __m128);

// The description of a multisphere: its user value and an array of sphere centers, each with the radius in the
// fourth component. Export appends vectors. The release callback sees the same record as
// c_physlib_multisphere_array_owner.
struct s_physlib_multisphere_description
{
	long user_value;
	s_physlib_sphere_vector_array vectors;
};

// Copies the shape's user value and sphere vectors into out.
// The user value replaces the old one, and the sphere vectors follow any already in the array.
// @retail 0x2fc820
void c_physlib_multisphere_source::physlib_multisphere_export_description(s_physlib_multisphere_description *out) const
{
	physlib_shape_get_user_value(&out->user_value);
	for (long i = 0; i < vector_count; i++)
	{
		out->vectors.next_slot() = vectors[i];
	}
}
