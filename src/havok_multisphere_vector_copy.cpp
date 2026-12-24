// @flags /O2 /GL-
// Havok (third-party physics library): copies an object's word and its
// vectors out, appending the vectors to an array.
#include <xmmintrin.h>
#include "growable_array_2d91d0.h"
#include "word_holder_2df1f0.h"

ELEMENTS_2D91D0_ALIGNED(s_havok_sphere_vector_array, __m128);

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

// Copies the user value and appends the sphere centers and radii to the description.
// @retail 0x2fc820
void c_havok_multisphere_source::havok_multisphere_export_description(s_havok_multisphere_description *out) const
{
	havok_shape_get_user_value(&out->user_value);
	for (long i = 0; i < vector_count; i++)
	{
		out->vectors.next_slot() = vectors[i];
	}
}
