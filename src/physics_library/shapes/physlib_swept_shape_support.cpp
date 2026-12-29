// @flags /O2 /GL-
// Convex collision queries use the child's support vertices and the local sweep offset
// to find the extent of a swept shape.
#include <xmmintrin.h>
#include "physlib_swept_shape.h"

// The child as these queries see it. The functions before get_support are never called here.
class c_physlib_support_vertex_shape
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void shape_kind_slot() {}
	virtual void get_bounds_slot() {}
	virtual void reach_slot() {}
	virtual void cast_ray_slot() {}
	virtual void collect_hit_slot() {}
	virtual void get_descriptor_slot() {}
	virtual void get_vertices_slot() {}
	virtual void get_support(__m128 const *direction, __m128 *out) const {}
	virtual void gather_vertices(__m128 const *vertex_indices, int count, __m128 *out) const {}
};

// Moves the vertex by offset and preserves its ID in the fourth component.
static inline void physlib_vertex_move_keep_id(__m128 *vertex, __m128 const &offset)
{
	float w = vertex->m128_f32[3];
	*vertex = _mm_add_ps(*vertex, offset);
	vertex->m128_f32[3] = w;
}

// Writes the support vertex, the one farthest along the query direction, to out.
// Moves the child's support vertex to the end of the sweep only if the sweep offset
// has a positive dot product with the query direction.
// @retail 0x2dbd40
void c_physlib_swept_shape::get_support(__m128 const *direction, __m128 *out) const
{
	((c_physlib_support_vertex_shape *)child)->get_support(direction, out);
	__m128 d = _mm_mul_ps(sweep_offset, *direction);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(d, d, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(d, d, k_physlib_splat_y), d)));
	if (dot > 0.0f)
	{
		physlib_vertex_move_keep_id(out, sweep_offset);
	}
}

// Looks up the child's vertices by ID and moves every result to the end of the sweep.
// Despite its type, vertex_indices points to an array of 16-bit vertex IDs.
// The child determines the meaning of each ID. A box uses corner tags and a capsule uses byte offsets.
// @retail 0x2dbdb0
void c_physlib_swept_shape::gather_vertices(__m128 const *vertex_indices, int count, __m128 *out) const
{
	((c_physlib_support_vertex_shape *)child)->gather_vertices(vertex_indices, count, out);
	for (int i = count - 1; i >= 0; i--)
	{
		physlib_vertex_move_keep_id(out, sweep_offset);
		out++;
	}
}
