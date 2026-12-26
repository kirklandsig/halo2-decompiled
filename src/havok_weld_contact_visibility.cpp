// @flags /O2 /GL-
// The convex welder uses one contact's point and normal as a ray to test whether it hides
// another contact. Both contacts use the container's local coordinates.
#include <xmmintrin.h>

struct s_havok_welded_contact_answer
{
	char value;

	s_havok_welded_contact_answer(bool value_) : value((char)value_) {}
};

struct s_havok_welding_surface_ray
{
	__m128 start;
	__m128 direction;
};

// The fourth component of the point holds the contact separation.
struct s_havok_weld_surface
{
	__m128 point;
	__m128 direction;
};

struct s_havok_weld_limits
{
	char unknown0[0xc];
	float distance;
	float alignment;
};

class c_havok_contact_welding_test
{
public:
	s_havok_welded_contact_answer havok_weld_contact_is_visible(s_havok_welding_surface_ray const *ray, s_havok_weld_surface const *surface, s_havok_weld_limits const *limits);
};

// Only the three spatial components contribute to the dot product.
inline float havok_weld_dot(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return result;
}

// Contacts with separation below -0.1 stay visible. Otherwise the ray hides the contact only if the
// normals' dot product is below the alignment limit and the signed distance along the ray
// is at most the distance limit.
// @retail 0x2f97e0
s_havok_welded_contact_answer c_havok_contact_welding_test::havok_weld_contact_is_visible(s_havok_welding_surface_ray const *ray, s_havok_weld_surface const *surface, s_havok_weld_limits const *limits)
{
	if (surface->point.m128_f32[3] < -0.1f)
	{
		return true;
	}
	__m128 const direction = ray->direction;
	if (havok_weld_dot(direction, surface->direction) < limits->alignment)
	{
		if (havok_weld_dot(_mm_sub_ps(surface->point, ray->start), direction) <= limits->distance)
		{
			return false;
		}
	}
	return true;
}
