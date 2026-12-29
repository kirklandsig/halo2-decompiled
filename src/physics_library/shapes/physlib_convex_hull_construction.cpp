// @flags /O2 /GL- /GX
// Builds a heap-allocated convex hull, the class c_shape_arrays, from a description.
// The hull stores its planes and packs its vertices in groups of four, with each coordinate
// in a separate vector. The center and half extents describe the box around the vertices.
// After construction, the allocated shapes forward queries to c_convex_shape and
// c_model_hull_shape, which read the same fields in shapes stored in physics models.
#include "allocated_hull_shape.h"
#include "physlib_point_array_bounds.h"
#include "physlib_rounded_shape_types.h"

#define k_hull_vertices_per_block 4

// The start of s_physlib_convex_hull_description in physlib_hull_description_export.cpp, up to the plane count.
// Construction reads nothing after that count.
struct s_physlib_hull_creation_info
{
	long user_value;
	float radius;
	float const *vertices_data;
	long vertex_count;
	long vertices_capacity_flags;
	s_physlib_hull_plane_view planes;
};

// Packs the hull vertices into blocks and computes the center and half extents of their bounding box.
// Copies of the last vertex fill unused lanes in the final block. The bounds calculation reads the first
// vertex even when count is zero.
// @retail 0x2fdaa0
void c_shape_arrays::physlib_hull_set_vertices(float const *points, long stride_bytes, long count)
{
	long const padded_count = (count + k_hull_block_lane_mask) & ~k_hull_block_lane_mask;
	s_physlib_hull_vertex_array *const vertex_blocks = &blocks;
	point_count = count;
	vertex_blocks->resize(padded_count / k_hull_vertices_per_block);
	char const *point = (char const *)points;
	int vertex_index;
	for (vertex_index = 0; vertex_index < count; vertex_index++)
	{
		vertex_blocks->set_point(vertex_index, (float const *)point);
		point += stride_bytes;
	}
	point -= stride_bytes;
	for (; vertex_index < padded_count; vertex_index++)
	{
		float const *last = (float const *)point;
		vertex_blocks->data[vertex_index >> k_hull_block_index_shift].x.m128_f32[vertex_index & k_hull_block_lane_mask] = last[0];
		vertex_blocks->data[vertex_index >> k_hull_block_index_shift].y.m128_f32[vertex_index & k_hull_block_lane_mask] = last[1];
		vertex_blocks->data[vertex_index >> k_hull_block_index_shift].z.m128_f32[vertex_index & k_hull_block_lane_mask] = last[2];
	}

	// The bounds use the original point count and stride.
	s_physlib_bounds bounds;
	physlib_compute_strided_point_bounds(points, count, stride_bytes, &bounds);
	centre.set_add(bounds.lower, bounds.upper);
	centre.scale(0.5f);
	half_extents.set_sub(bounds.upper, bounds.lower);
	half_extents.scale(0.5f);
}

// Copies the description's planes and points. The base reads the user value and radius at the start.
// @retail 0x2fdcf0
c_shape_arrays::c_shape_arrays(void const *description) :
	c_physlib_rounded_shape_base(*(s_physlib_rounded_primitive_settings const *)description)
{
	s_physlib_hull_creation_info const *hull_description = (s_physlib_hull_creation_info const *)description;
	planes.assign(hull_description->planes);
	physlib_hull_set_vertices(hull_description->vertices_data, (long)sizeof(__m128), hull_description->vertex_count);
}

struct s_physlib_rounded_shape_type;

// The virtual functions of c_allocated_convex_shape and c_shape_arrays. Each calls the function that answers
// the same question for the shapes stored in physics models.
void *c_allocated_convex_shape::get_type_descriptor()
{
	return ((c_physlib_shape_descriptor_provider *)this)->physlib_radius_shape_get_type();
}

float c_allocated_convex_shape::reach(__m128 const &direction) const
{
	return ((c_convex_shape const *)this)->c_convex_shape::reach(&direction);
}

void c_allocated_convex_shape::collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const
{
	((c_convex_shape const *)this)->c_convex_shape::collect_hit(
		ray, (s_physlib_hit_body_view const *)body, (c_physlib_ray_hit_collector *)collector);
}

void *c_shape_arrays::get_type_descriptor()
{
	return ((c_model_hull_shape *)this)->c_model_hull_shape::get_type_descriptor();
}

void c_shape_arrays::get_bounds(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const
{
	((c_model_hull_shape const *)this)->c_model_hull_shape::get_bounds((__m128 const *)transform, tolerance, (__m128 *)out);
}

c_physlib_ray_test_result c_shape_arrays::cast_ray(s_physlib_shape_ray_input const *ray, s_physlib_collection_ray_hit *hit) const
{
	c_physlib_ray_test_result result;
	result.value = ((c_model_hull_shape const *)this)->c_model_hull_shape::cast_ray(
		(s_physlib_hull_ray const *)ray, hit).value;
	return result;
}

__m128 *c_shape_arrays::get_vertices(__m128 *out) const
{
	return ((c_model_hull_shape const *)this)->c_model_hull_shape::get_vertices(out);
}

void c_shape_arrays::get_support(__m128 const *direction, __m128 *out) const
{
	((c_model_hull_shape const *)this)->c_model_hull_shape::get_support(direction, out);
}

void c_shape_arrays::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((c_model_hull_shape const *)this)->c_model_hull_shape::gather(indices, count, out);
}

void c_shape_arrays::get_first_vertex(s_physlib_first_shape_vertex *out) const
{
	((c_model_hull_shape const *)this)->c_model_hull_shape::get_first_vertex(out);
}
