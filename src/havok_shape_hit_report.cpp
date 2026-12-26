// @flags /O2 /GL-
// The ray collector receives the surface normal in world space and the body's shape key.

#include "havok_shape_hit_report.h"

class c_havok_castable_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual s_havok_shape_cast_answer cast_ray(void const *query, __m128 *out) const { s_havok_shape_cast_answer found = { false }; return found; }

	void havok_shape_report_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const;
};

// The normal starts the hit record. Passing its address also gives the shape access to the
// part key and the collector's initial fraction. Replace the part key with the body's key on a hit.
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
