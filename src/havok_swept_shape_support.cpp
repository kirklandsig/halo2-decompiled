// @flags /O2 /GL-
// Convex collision queries use the child's support vertices and the local sweep offset
// to find the extent of a swept shape.
#include <xmmintrin.h>
#include "havok_swept_shape.h"

class c_havok_support_vertex_shape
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
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void support(__m128 const *direction, __m128 *out) const {}
	virtual void gather_vertices(__m128 const *vertex_indices, int count, __m128 *out) const {}
};

// The fourth component identifies the vertex and must survive translation.
static inline void havok_vertex_move_keep_id(__m128 *vertex, __m128 const &offset)
{
	float w = vertex->m128_f32[3];
	*vertex = _mm_add_ps(*vertex, offset);
	vertex->m128_f32[3] = w;
}

// Use the end of the sweep only if it extends farther along the query direction.
// @retail 0x2dbd40
void c_havok_swept_shape::get_support(__m128 const *direction, __m128 *out) const
{
	((c_havok_support_vertex_shape *)child)->support(direction, out);
	__m128 d = _mm_mul_ps(sweep_offset, *direction);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(d, d, 0xaa), _mm_add_ss(_mm_shuffle_ps(d, d, 0x55), d)));
	if (dot > 0.0f)
	{
		havok_vertex_move_keep_id(out, sweep_offset);
	}
}

// Looks up the child's vertices by ID and moves every result to the end of the sweep.
// The child determines the meaning of each ID. A box uses corner tags and a capsule uses byte offsets.
// @retail 0x2dbdb0
void c_havok_swept_shape::gather_vertices(__m128 const *vertex_indices, int count, __m128 *out) const
{
	((c_havok_support_vertex_shape *)child)->gather_vertices(vertex_indices, count, out);
	for (int i = count - 1; i >= 0; i--)
	{
		havok_vertex_move_keep_id(out, sweep_offset);
		out++;
	}
}
