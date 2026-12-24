// @flags /O2 /GL-
// Havok (third-party physics library): a box's normal for a contact feature:
// an axis for a face, a scaled edge direction for an edge, or the feature's
// own normal otherwise.
#include <xmmintrin.h>

struct s_havok_box_normal_source
{
	char pad_0[0x20];
	__m128 normal;
	float distance;
	char pad_34[4];
	unsigned short type;
};

// a flag passed by value
struct s_havok_new_contact_flag
{
	s_havok_new_contact_flag(bool value_) : value(value_) {}
	s_havok_new_contact_flag(s_havok_new_contact_flag const &other) : value(other.value) {}

	bool value;
};

class c_havok_box_normal_builder
{
public:
	char pad_0[0x40];
	__m128 edges[3];

	void havok_box_set_manifold_normal(__m128 *out, unsigned short const *index, s_havok_box_normal_source const *feature, s_havok_new_contact_flag unused) const;
};

// Sets the shared contact normal from a signed face axis of either box or the edge contact normal.
// @retail 0x3059e0
void c_havok_box_normal_builder::havok_box_set_manifold_normal(__m128 *out, unsigned short const *index, s_havok_box_normal_source const *feature, s_havok_new_contact_flag unused) const
{
	int const type = feature->type;
	if (type <= 2)
	{
		int const axis = *index;
		*out = _mm_setzero_ps();
		((float *)out)[axis] = -feature->distance;
	}
	else if (type <= 5)
	{
		__m128 const scalar = _mm_set_ss(-feature->distance);
		*out = _mm_mul_ps(_mm_shuffle_ps(scalar, scalar, 0), edges[*index]);
	}
	else
	{
		*out = feature->normal;
	}
}
