// @flags /O2 /GL-
// A multisphere exports its user value and sphere geometry into a shape description.

#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "shape_user_value.h"

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_sphere_vector_array, __m128);

// Export appends vectors. The release callback sees the same array as c_havok_multisphere_array_owner.
struct s_havok_multisphere_description
{
	long user_value;
	s_havok_sphere_vector_array vectors;
};

class c_havok_multisphere_source : public c_havok_shape_user_value
{
public:
	long vector_count;
	__m128 vectors[1];

	void havok_multisphere_export_description(s_havok_multisphere_description *out) const;
};

// The user value replaces the old one, but the sphere vectors follow any already in the array.
// @retail 0x2fc820
void c_havok_multisphere_source::havok_multisphere_export_description(s_havok_multisphere_description *out) const
{
	havok_shape_get_user_value(&out->user_value);
	for (long i = 0; i < vector_count; i++)
	{
		out->vectors.next_slot() = vectors[i];
	}
}
