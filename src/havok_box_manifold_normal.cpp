// @flags /O2 /GL-
// Sets the shared contact normal for two boxes. If the pair has a saved normal in the second
// box's frame, havok_box_prune_misaligned_contacts then drops contacts that point too far away.
#include "havok_box_contact_candidate.h"
#include "havok_box_manifold_entry.h"
#include <xmmintrin.h>

// The caller says whether the contact is new, but this choice of normal is the same either way.
struct s_havok_new_contact_flag
{
	s_havok_new_contact_flag(bool value_) : value(value_) {}
	s_havok_new_contact_flag(s_havok_new_contact_flag const &other) : value(other.value) {}

	bool value;
};

// The second box's axes in the first box's frame start at +0x70 in the query.
// The first three slots span the expanded bounds and tolerances. Only indices 3 to 5 are axes.
class c_havok_box_normal_builder
{
public:
	char pad_0[0x40];
	__m128 axes_by_face[k_havok_box_second_face_axis_last + 1];

	void havok_box_set_manifold_normal(__m128 *out, unsigned short const *index, s_havok_box_contact_candidate const *feature, s_havok_new_contact_flag is_new_contact) const;
};

// Sets the shared contact normal from a signed face axis of either box or the edge contact normal. The
// search leaves that normal unset for an existing edge pair. Otherwise it points from the second box toward
// the first in the first box's frame. index is the first field of the contact's key.
// @retail 0x3059e0
void c_havok_box_normal_builder::havok_box_set_manifold_normal(__m128 *out, unsigned short const *index, s_havok_box_contact_candidate const *feature, s_havok_new_contact_flag is_new_contact) const
{
	int const type = feature->kind;
	if (type <= k_havok_box_first_face_axis_last)
	{
		int const axis = *index;
		*out = _mm_setzero_ps();
		((float *)out)[axis] = -feature->face_sign;
	}
	else if (type <= k_havok_box_second_face_axis_last)
	{
		__m128 const normal_sign = _mm_set_ss(-feature->face_sign);
		*out = _mm_mul_ps(_mm_shuffle_ps(normal_sign, normal_sign, 0), axes_by_face[*index]);
	}
	else
	{
		*out = feature->normal;
	}
}
