// @flags /O2 /GL-
// Sets the shared contact normal for two boxes. If the pair has a saved normal in the second
// box's frame, havok_box_prune_misaligned_contacts then drops contacts that point too far away.
#include "havok_box_contact_candidate.h"
#include "havok_box_manifold_entry.h"
#include "havok_box_pair_query.h"
#include <xmmintrin.h>

// Sets the shared contact normal from a signed face axis of either box or the edge contact normal. The
// search leaves that normal unset for an existing edge pair. Otherwise it points from the second box toward
// the first in the first box's frame. Only face contacts use index, the first word of the key.
// The builder copies the edge normal even when the search left it unset. It ignores is_new_contact.
// @retail 0x3059e0
void c_havok_box_normal_builder::havok_box_set_manifold_normal(__m128 *out, unsigned short const *index, s_havok_box_contact_candidate const *feature, s_havok_new_contact_flag is_new_contact) const
{
	int const type = feature->face_axis_or_first_edge;
	if (type <= k_havok_box_first_face_axis_last)
	{
		int const axis = *index;
		*out = _mm_setzero_ps();
		out->m128_f32[axis] = -feature->face_sign;
	}
	else if (type <= k_havok_box_second_face_axis_last)
	{
		__m128 const normal_sign = _mm_set_ss(-feature->face_sign);
		*out = _mm_mul_ps(_mm_shuffle_ps(normal_sign, normal_sign, k_havok_splat_x), axes_by_face[*index]);
	}
	else
	{
		*out = feature->normal;
	}
}
