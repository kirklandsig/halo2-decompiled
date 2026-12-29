// @flags /O2 /GL-
// A multisphere is a shape made of up to eight spheres. Its ray test reports the nearest entry into a sphere
// before the collector's cutoff. The collector receives the sphere index and a world-space normal.
#include "sphere_set_shape.h"
#include "physlib_matrix_compare.h"
#include "physlib_shape_hit_report.h"

// The record that the collector receives. fraction holds the bits of a float. Before the ray test it is the
// collector's cutoff. After a hit it is the fraction of the ray length at which the ray enters the sphere.
struct s_physlib_multisphere_collected_hit
{
	__m128 normal;
	long sphere_index;
	long fraction;
};

// The body whose shape the ray tests, as in s_physlib_hit_body_view.
struct s_physlib_multisphere_ray_body
{
	long shape;
	long key;
	s_physlib_query_placement *placement;
};

class c_physlib_multisphere_hit_collector
{
public:
	virtual void add(s_physlib_multisphere_ray_body const *body, s_physlib_multisphere_collected_hit const *hit) {}

	long early_out_fraction; // The cutoff as the bits of a float.
};

// Casts a ray and reports the nearest sphere hit before the collector's cutoff fraction.
// query is an s_physlib_segment in the shape's frame.
// The body rotation takes the surface normal into world space.
// Unlike physlib_shape_report_hit, this keeps the sphere index instead of copying the body's key.
// @retail 0x2fc980
void c_sphere_set_shape::collect_hit(void const *query, s_physlib_multisphere_ray_body const *body, c_physlib_multisphere_hit_collector *collector) const
{
	s_physlib_multisphere_collected_hit hit;
	// Copy the float cutoff by its bits. cast_ray treats &hit.normal as the start of the full hit record.
	// It reads the cutoff and fills the record on a hit.
	hit.fraction = collector->early_out_fraction;
	if (cast_ray(query, &hit.normal).value)
	{
		__m128 const local_normal = hit.normal;
		__m128 const *rotation = body->placement->transform.axes;
		hit.normal = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(rotation[0], _mm_shuffle_ps(local_normal, local_normal, k_physlib_splat_x)),
			_mm_mul_ps(rotation[1], _mm_shuffle_ps(local_normal, local_normal, k_physlib_splat_y))),
			_mm_mul_ps(rotation[2], _mm_shuffle_ps(local_normal, local_normal, k_physlib_splat_z)));
		collector->add(body, &hit);
	}
}
