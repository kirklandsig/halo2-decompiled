// @flags /O2 /GL-
// Havok (third-party physics library): gathering vertices by their byte
// offsets, each tagged in w with its offset.
#include "convex_shape_queries.h"

// The two out-of-line queries in havok_convex_reach.cpp and havok_shape_hit_report.cpp
// use these receiver declarations. They call back into the concrete shape
// through slots 12 (support vertex) and 8 (ray hit).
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
	virtual s_havok_shape_cast_answer find_point(void const *query, __m128 *out) const { s_havok_shape_cast_answer found = { false }; return found; }

	void havok_shape_report_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const;
};

typedef char assert_projection_radius[
	(offsetof(c_havok_convex_reach_view, radius) == offsetof(c_convex_shape, radius)) ? 1 : -1];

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

// @retail 0x2dddb0
void c_convex_shape::gather(const unsigned short *offsets, int count, __m128 *out) const
{
	for (int i = count - 1; i >= 0; i--)
	{
		*out = *(const __m128 *)((const char *)this + 0x10 + *offsets);
		((unsigned long *)out)[3] = *offsets | 0x3f000000;
		out++;
		offsets++;
	}
}
