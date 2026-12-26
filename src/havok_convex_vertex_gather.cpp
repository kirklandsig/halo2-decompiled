// @flags /O2 /GL-
// Havok gathers convex vertices by byte offset and forwards shape queries to the concrete shape.

#include "convex_shape_queries.h"
#include "layout_checks.h"

// Float bits for 0.5, keeping the fourth lane a normal float while its low 16 bits hold the vertex ID.
#define k_havok_vertex_id_float_tag 0x3f000000

// The reach query calls slot 12 for a support vertex. The ray query calls slot 8 for a hit.
class c_havok_convex_reach_view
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

	char unknown4[8];
	float radius;

	float reach(__m128 const *direction) const;
};

struct s_havok_shape_cast_answer
{
	bool value;
};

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
	virtual s_havok_shape_cast_answer cast_ray(void const *query, __m128 *out) const
	{
		s_havok_shape_cast_answer found = { false };
		return found;
	}

	void havok_shape_report_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const;
};

CHECK_LAYOUT(offsetof(c_havok_convex_reach_view, radius) == offsetof(c_convex_shape, radius));

float c_convex_shape::reach(__m128 const *direction) const
{
	return ((c_havok_convex_reach_view const *)this)->reach(direction);
}

void c_convex_shape::collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const
{
	((c_havok_castable_shape const *)this)->havok_shape_report_hit(query, body, collector);
}

void c_convex_shape::get_first_vertex(__m128 *out) const
{
	((c_shape_first_vector const *)this)->get_first_vertex(out);
}

// Offsets start after the 16-byte shape header. The low bits of each vertex's fourth lane
// carry its offset back to the search as a vertex ID.
// @retail 0x2dddb0
void c_convex_shape::gather(const unsigned short *offsets, int count, __m128 *out) const
{
	for (int remaining = count - 1; remaining >= 0; remaining--)
	{
		*out = *(const __m128 *)((const char *)this + (long)sizeof(c_convex_shape) + *offsets);
		((unsigned long *)out)[3] = *offsets | k_havok_vertex_id_float_tag;
		out++;
		offsets++;
	}
}
