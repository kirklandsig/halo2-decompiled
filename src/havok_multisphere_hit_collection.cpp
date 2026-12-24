// @flags /O2 /GL-
// The ray collector receives the nearest sphere hit before its cutoff fraction.
// The body rotation takes the surface normal into world space.

#include "sphere_set_shape.h"

struct s_havok_multisphere_collected_hit
{
	__m128 point;
	long field_10;
	long fraction;
};

struct s_havok_multisphere_rotation
{
	char pad_0[0x20];
	__m128 rotation[3];
};

struct s_havok_multisphere_ray_body
{
	long field_0;
	long field_4;
	s_havok_multisphere_rotation *motion;
};

class c_havok_multisphere_hit_collector
{
public:
	virtual void add(s_havok_multisphere_ray_body const *body, s_havok_multisphere_collected_hit const *hit) {}

	long early_out;
};

// find_point writes the normal into hit.point and the sphere index into hit.field_10.
// Unlike havok_shape_report_hit, this keeps the sphere index instead of copying the body's key.
// @retail 0x2fc980
void c_sphere_set_shape::collect_hit(void const *query, s_havok_multisphere_ray_body const *body, c_havok_multisphere_hit_collector *collector) const
{
	s_havok_multisphere_collected_hit hit;
	hit.fraction = collector->early_out;
	if (find_point(query, &hit.point).value)
	{
		__m128 const point = hit.point;
		__m128 const *rotation = body->motion->rotation;
		hit.point = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(rotation[0], _mm_shuffle_ps(point, point, 0)),
			_mm_mul_ps(rotation[1], _mm_shuffle_ps(point, point, 0x55))),
			_mm_mul_ps(rotation[2], _mm_shuffle_ps(point, point, 0xaa)));
		collector->add(body, &hit);
	}
}
