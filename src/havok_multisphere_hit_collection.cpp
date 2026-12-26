// @flags /O2 /GL-
// The ray collector receives the nearest sphere hit before its cutoff fraction.
// The body rotation takes the surface normal into world space.

#include "sphere_set_shape.h"

// The collector copies the fraction of s_havok_collection_ray_hit as a word.
struct s_havok_multisphere_collected_hit
{
	__m128 normal;
	long sphere_index;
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

// Unlike havok_shape_report_hit, this keeps the sphere index instead of copying the body's key.
// @retail 0x2fc980
void c_sphere_set_shape::collect_hit(void const *query, s_havok_multisphere_ray_body const *body, c_havok_multisphere_hit_collector *collector) const
{
	s_havok_multisphere_collected_hit hit;
	// Copy the float cutoff by its bits. cast_ray reads and updates the whole record starting at normal.
	hit.fraction = collector->early_out;
	if (cast_ray(query, &hit.normal).value)
	{
		__m128 const local_normal = hit.normal;
		__m128 const *rotation = body->motion->rotation;
		hit.normal = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(rotation[0], _mm_shuffle_ps(local_normal, local_normal, 0)),
			_mm_mul_ps(rotation[1], _mm_shuffle_ps(local_normal, local_normal, 0x55))),
			_mm_mul_ps(rotation[2], _mm_shuffle_ps(local_normal, local_normal, 0xaa)));
		collector->add(body, &hit);
	}
}
