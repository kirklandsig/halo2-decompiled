// @flags /O2 /GL-
// The ray collector receives the surface normal in world space and the body's shape key.

#include "havok_shape_hit_report.h"

// Casts the ray against the shape and reports a hit with the body's key and the normal in world space.
// The hit record starts at the normal and carries the collector's initial fraction into the cast.
// @retail 0x2df110
void c_havok_castable_shape::havok_shape_report_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
{
	s_havok_collected_hit hit;
	hit.hit_fraction = collector->early_out_fraction;
	if (cast_ray(query, &hit.normal).value)
	{
		__m128 const local_normal = hit.normal;
		hit.shape_key = body->key;
		__m128 const *rotation = body->placement->rotation;
		hit.normal = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(rotation[0], _mm_shuffle_ps(local_normal, local_normal, 0)),
			_mm_mul_ps(rotation[1], _mm_shuffle_ps(local_normal, local_normal, 0x55))),
			_mm_mul_ps(rotation[2], _mm_shuffle_ps(local_normal, local_normal, 0xaa)));
		collector->add(body, &hit);
	}
}
