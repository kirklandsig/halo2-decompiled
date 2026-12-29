// @flags /O2 /GL-
// The physics library gathers convex vertices by byte offset. The convex shape base also supplies
// shared implementations for measuring reach, reporting ray hits and reading the first vertex.

#include "physlib_shape_hit_report.h"
#include "physlib_shape_vertex_layout.h"
#include "convex_shape_queries.h"

float c_convex_shape::reach(__m128 const *direction) const
{
	return ((c_physlib_convex_reach_view const *)this)->reach(direction);
}

void c_convex_shape::collect_hit(void const *query, s_physlib_hit_body_view const *body, c_physlib_ray_hit_collector *collector) const
{
	((c_physlib_castable_shape const *)this)->physlib_shape_report_hit(query, body, collector);
}

void c_convex_shape::get_first_vertex(__m128 *out) const
{
	((c_shape_first_vector const *)this)->get_first_vertex(out);
}

// Copies the requested vertices to out in the order of the offsets.
// Offsets start after the 16-byte shape header. The low bits of each vertex's fourth lane
// carry its offset back to the search as a vertex ID.
// @retail 0x2dddb0
void c_convex_shape::gather(const unsigned short *vertex_ids, int count, __m128 *out) const
{
	for (int remaining = count - 1; remaining >= 0; remaining--)
	{
		*out = *(const __m128 *)((const char *)this + (long)sizeof(c_convex_shape) + *vertex_ids);
		((unsigned long *)out)[3] = *vertex_ids | k_physlib_vertex_id_float_tag;
		out++;
		vertex_ids++;
	}
}
