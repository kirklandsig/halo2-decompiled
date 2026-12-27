// @flags /O2 /GL-
#include "sphere_set_shape.h"
#include "havok_matrix_compare.h"
#include "havok_shape_hit_report.h"

// A multisphere ray test reports the nearest entry before the collector's cutoff.
// The collector receives the sphere index and a world-space normal.

// The hit record stores the collector's cutoff fraction as a word.
struct s_havok_multisphere_collected_hit
{
	__m128 normal;
	long sphere_index;
	long fraction;
};

struct s_havok_multisphere_ray_body
{
	long shape;
	long key;
	s_havok_query_placement *motion;
};

class c_havok_multisphere_hit_collector
{
public:
	virtual void add(s_havok_multisphere_ray_body const *body, s_havok_multisphere_collected_hit const *hit) {}

	long early_out_fraction;
};

// The ray collector receives the nearest sphere hit before its cutoff fraction.
// The body rotation takes the surface normal into world space.
// Unlike havok_shape_report_hit, this keeps the sphere index instead of copying the body's key.
// @retail 0x2fc980
void c_sphere_set_shape::collect_hit(void const *query, s_havok_multisphere_ray_body const *body, c_havok_multisphere_hit_collector *collector) const
{
	s_havok_multisphere_collected_hit hit;
	// Copy the float cutoff by its bits. cast_ray reads the fraction and fills the record on a hit.
	hit.fraction = collector->early_out_fraction;
	if (cast_ray(query, &hit.normal).value)
	{
		__m128 const local_normal = hit.normal;
		__m128 const *rotation = body->motion->transform.axes;
		hit.normal = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(rotation[0], _mm_shuffle_ps(local_normal, local_normal, k_havok_splat_x)),
			_mm_mul_ps(rotation[1], _mm_shuffle_ps(local_normal, local_normal, k_havok_splat_y))),
			_mm_mul_ps(rotation[2], _mm_shuffle_ps(local_normal, local_normal, k_havok_splat_z)));
		collector->add(body, &hit);
	}
}
