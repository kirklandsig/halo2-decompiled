// @flags /O2 /GL-
// The ray collector receives the surface normal in world space and the body's shape key.

#include "physlib_matrix_compare.h"
#include "physlib_shape_hit_report.h"

// Casts the ray against the shape and reports a hit with the body's key and the normal in world space.
// The hit record starts at the normal and carries the collector's initial fraction into the cast.
// @retail 0x2df110
void c_physlib_castable_shape::physlib_shape_report_hit(void const *query, s_physlib_hit_body_view const *body, c_physlib_ray_hit_collector *collector) const
{
	s_physlib_collected_hit hit;
	hit.hit_fraction = collector->early_out_fraction;
	if (cast_ray(query, &hit.normal).value)
	{
		__m128 const local_normal = hit.normal;
		hit.shape_key = body->key;
		__m128 const *rotation = body->placement->transform.axes;
		hit.normal = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(rotation[0], _mm_shuffle_ps(local_normal, local_normal, k_physlib_splat_x)),
			_mm_mul_ps(rotation[1], _mm_shuffle_ps(local_normal, local_normal, k_physlib_splat_y))),
			_mm_mul_ps(rotation[2], _mm_shuffle_ps(local_normal, local_normal, k_physlib_splat_z)));
		collector->add(body, &hit);
	}
}
