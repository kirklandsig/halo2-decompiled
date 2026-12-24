// @flags /O2 /GL-
// Havok (third-party physics library): a test of a ray against a plane-like
// record and two limits.
#include <xmmintrin.h>

struct s_havok_welded_contact_answer
{
	char value;

	s_havok_welded_contact_answer(bool value_) : value((char)value_) {}
};

// a start point and a direction
struct s_havok_welding_surface_ray
{
	__m128 start;
	__m128 direction;
};

// a point whose fourth float is a weight, and a direction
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

// three-term dot product of two vectors
inline float havok_weld_dot(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa), _mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return result;
}

// false only when the surface's weight is at least -0.1, the two directions
// align less than the limit, and the surface lies no further along the ray
// than the distance limit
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
