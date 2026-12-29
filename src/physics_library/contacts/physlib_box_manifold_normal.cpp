// @flags /O2 /GL-
// Sets the shared contact normal for two boxes. If the pair has a saved normal in the second
// box's frame, the caller then uses physlib_box_prune_misaligned_contacts to drop contacts
// whose normals differ from the new one by more than about 18 degrees.
#include "physlib_box_contact_candidate.h"
#include "physlib_box_manifold_entry.h"
#include "physlib_box_pair_query.h"
#include <xmmintrin.h>

// Sets the shared normal from the second box toward the first in the first box's frame.
// For a face, index points to the first word of the key. It selects the axis (0 to 2 on the
// first box, 3 to 5 on the second), which the builder multiplies by -face_sign.
// For two edges, the builder copies feature->normal even though the search leaves it unset
// for an existing edge pair. The builder ignores is_new_contact.
// @retail 0x3059e0
void c_physlib_box_normal_builder::physlib_box_set_manifold_normal(__m128 *out, unsigned short const *index, s_physlib_box_contact_candidate const *feature, s_physlib_new_contact_flag is_new_contact) const
{
	int const type = feature->face_axis_or_first_edge;
	if (type <= k_physlib_box_first_face_axis_last)
	{
		int const axis = *index;
		*out = _mm_setzero_ps();
		out->m128_f32[axis] = -feature->face_sign;
	}
	else if (type <= k_physlib_box_second_face_axis_last)
	{
		__m128 const normal_sign = _mm_set_ss(-feature->face_sign);
		*out = _mm_mul_ps(_mm_shuffle_ps(normal_sign, normal_sign, k_physlib_splat_x), axes_by_face[*index]);
	}
	else
	{
		*out = feature->normal;
	}
}
