// @flags /O2 /GL-
// Sets the shared contact normal for two boxes. If the pair has a saved normal in the second
// box's frame, havok_box_prune_misaligned_contacts then drops contacts that point too far away.
#include <xmmintrin.h>

enum
{
	k_havok_box_first_face_kind_max = 2,
	k_havok_box_face_kind_max = 5
};

// For a face contact, face_sign gives the sign of the direction from the first box to the second
// along the chosen axis (1 or -1). type identifies that axis on the first box (0 to 2) or the
// second (3 to 5). Higher values identify edge contacts.
struct s_havok_box_normal_source
{
	char pad_0[0x20];
	__m128 normal;
	float face_sign;
	char pad_34[4];
	unsigned short type;
};

// The caller says whether the contact is new, but this choice of normal is the same either way.
struct s_havok_new_contact_flag
{
	s_havok_new_contact_flag(bool value_) : value(value_) {}
	s_havok_new_contact_flag(s_havok_new_contact_flag const &other) : value(other.value) {}

	bool value;
};

// The part of a box pair's query with the second box's axes in the first box's frame. edges starts three
// vectors before those axes, so that the indices 3 to 5 of the second box's faces reach them.
class c_havok_box_normal_builder
{
public:
	char pad_0[0x40];
	__m128 edges[3];

	void havok_box_set_manifold_normal(__m128 *out, unsigned short const *index, s_havok_box_normal_source const *feature, s_havok_new_contact_flag is_new_contact) const;
};

// Sets the shared contact normal from a signed face axis of either box or the edge contact normal. It is in
// the first box's frame and points from the second box toward the first. index is the first field of the
// contact's key, which for a face is its axis as in type.
// @retail 0x3059e0
void c_havok_box_normal_builder::havok_box_set_manifold_normal(__m128 *out, unsigned short const *index, s_havok_box_normal_source const *feature, s_havok_new_contact_flag is_new_contact) const
{
	int const type = feature->type;
	if (type <= k_havok_box_first_face_kind_max)
	{
		int const axis = *index;
		*out = _mm_setzero_ps();
		((float *)out)[axis] = -feature->face_sign;
	}
	else if (type <= k_havok_box_face_kind_max)
	{
		__m128 const normal_sign = _mm_set_ss(-feature->face_sign);
		*out = _mm_mul_ps(_mm_shuffle_ps(normal_sign, normal_sign, 0), edges[*index]);
	}
	else
	{
		*out = feature->normal;
	}
}
