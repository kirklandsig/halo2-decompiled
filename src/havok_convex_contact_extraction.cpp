// @flags /O2 /GL-
// Havok (third-party physics library): fills a contact from a plane: the
// reversed normal, the distance, and a point and weight that depend on which
// of the object's two flags is set.
#include <xmmintrin.h>

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

struct s_havok_separating_plane
{
	__m128 normal;
	float distance()
	{
		return ((float *)&normal)[3];
	}
};

struct s_havok_convex_contact
{
	__m128 normal;
	__m128 point;
	float distance;
	float weight;
};

class c_havok_convex_contact_builder
{
public:
	long first_flag;
	long second_flag;
	char pad_8[0x18];
	__m128 first_point;
	char pad_30[0x70];
	__m128 second_origin;
	char pad_b0[0x80];
	__m128 third_point;

	void havok_convex_extract_contact(void *unused, s_havok_separating_plane *plane, s_havok_convex_contact *out) const;
};

// Copies the plane distance, reverses its normal and chooses a contact point and weight from the features.
// @retail 0x3032c0
void c_havok_convex_contact_builder::havok_convex_extract_contact(void *unused, s_havok_separating_plane *plane, s_havok_convex_contact *out) const
{
	out->distance = plane->distance();
	__m128 const normal = _mm_xor_ps(plane->normal, *(__m128 const *)g_havok_vector_sign_mask);
	out->normal = normal;
	if (first_flag == 1)
	{
		out->point = first_point;
		out->weight = 1.0f;
	}
	else if (second_flag == 1)
	{
		__m128 const scalar = _mm_set_ss(plane->distance());
		out->point = _mm_add_ps(second_origin, _mm_mul_ps(_mm_shuffle_ps(scalar, scalar, 0), normal));
		out->weight = 0.0f;
	}
	else
	{
		out->point = third_point;
		out->weight = 0.5f;
	}
}
