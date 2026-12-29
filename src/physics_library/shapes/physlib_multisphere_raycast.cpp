// @flags /O2 /GL-
// Ray casts against a multisphere record the sphere index, segment fraction and surface normal
// at the nearest entry into a sphere.

#include <math.h>
#include "sphere_set_shape.h"
#include "physlib_matrix_compare.h"
#include "physlib_shape_collection.h"
#include "physlib_query_transform.h"
#include "physlib_dot_products.h"
#include "float_rounding.h"

extern __declspec(align(16)) const float g_physlib_interpolation_ones[4];

struct s_physlib_multisphere_element
{
	float centre[3];
	float radius;
};

// The ray test views c_sphere_set_shape as an array of spheres with separate center and radius fields.
class c_physlib_multisphere_ray_query
{
public:
	char model_shape_header[sizeof(c_model_shape)];
	int sphere_count;
	// This view marks the start of the shape's array. The cast tests sphere_count entries.
	s_physlib_multisphere_element spheres[1];

	s_physlib_sphere_set_hit physlib_multisphere_cast_ray(s_physlib_segment const *segment, s_physlib_collection_ray_hit *hit) const;
};

CHECK_OFFSET(c_physlib_multisphere_ray_query, sphere_count, 0xc);
CHECK_OFFSET(c_physlib_multisphere_ray_query, spheres, 0x10);

// Records the nearest sphere entry and returns true if it improves the current hit.
// Only an entry before the current hit and before the segment end counts. Tangencies and exits
// from inside a sphere are ignored. A hidden pointer carries the one-byte result back to the caller.
// @retail 0x2fc670
s_physlib_sphere_set_hit c_physlib_multisphere_ray_query::physlib_multisphere_cast_ray(s_physlib_segment const *segment, s_physlib_collection_ray_hit *hit) const
{
	bool found = false;
	for (int i = 0; i < sphere_count; i++)
	{
		// Put the sphere center at the origin for the segment intersection.
		// The vector load includes the radius. The dot products use only the first three components.
		__m128 const centre = *(__m128 const *)&spheres[i];
		__m128 const end = _mm_sub_ps(segment->end, centre);
		__m128 const start = _mm_sub_ps(segment->start, centre);
		__m128 const direction = _mm_sub_ps(end, start);
		float const start_distance_squared = physlib_vector_dot3(start, start);
		float const linear_term = physlib_vector_dot3(direction, start) * 2.0f;

		// An entry requires motion towards the center. A zero discriminant gives only a tangent.
		if (linear_term >= 0.0f)
		{
			continue;
		}
		float const length_squared = physlib_vector_dot3(direction, direction);
		float const discriminant = linear_term * linear_term
			- (start_distance_squared - spheres[i].radius * spheres[i].radius) * length_squared * 4.0f;
		if (discriminant <= 0.0f)
		{
			continue;
		}

		// The smaller root is still scaled by the squared segment length.
		// Test both endpoints before dividing to get the fraction.
		float const scaled_entry = (-linear_term - sqrtf(discriminant)) * 0.5f;
		if (scaled_entry >= length_squared)
		{
			continue;
		}
		if (scaled_entry < 0.0f)
		{
			continue;
		}
		float const fraction = PORT_ROUNDED(scaled_entry) / length_squared; // stored by now, and so rounded

		// Only a closer entry replaces the saved sphere and its normal.
		if (fraction < hit->fraction)
		{
			hit->fraction = fraction;
			found = true;
			__m128 const scale = _mm_set_ps1(fraction);
			__m128 const point = _mm_add_ps(
				_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, scale), start),
				_mm_mul_ps(scale, end));
			// The first store holds the offset from the center. Dividing by the radius below
			// replaces it with the unit normal.
			hit->normal = point;
			__m128 const inverse_radius = _mm_set_ss(1.0f / spheres[i].radius);
			hit->key = i;
			hit->normal = _mm_mul_ps(_mm_shuffle_ps(inverse_radius, inverse_radius, k_physlib_splat_x), point);
		}
	}
	return s_physlib_sphere_set_hit(found);
}

// Returns true for a nearer entry on the segment and writes its local normal, sphere index and fraction.
// The caller supplies a full hit record starting at out, with its fraction set to the cutoff.
s_physlib_sphere_set_hit c_sphere_set_shape::cast_ray(void const *query, __m128 *out) const
{
	return ((c_physlib_multisphere_ray_query const *)this)->physlib_multisphere_cast_ray(
		(s_physlib_segment const *)query, (s_physlib_collection_ray_hit *)out);
}
