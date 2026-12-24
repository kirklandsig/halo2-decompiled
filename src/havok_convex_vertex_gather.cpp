// @flags /O2 /GL-
// Havok (third-party physics library): gathering vertices by their byte
// offsets, each tagged in w with its offset.
#include "convex_shape_queries.h"

// The two out-of-line queries in unknown_2df0b0.cpp and unknown_2df110.cpp
// use these receiver declarations. They call back into the concrete shape
// through slots 12 (support vertex) and 8 (ray hit).
class convex_2df0b0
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

struct found_2df110
{
	bool value;
};

class shape_2df110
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
	virtual found_2df110 find_point(void const *query, __m128 *out) const { found_2df110 found = { false }; return found; }

	void function_2df110(void const *query, body_2df110 const *body, collector_2df110 *collector) const;
};

typedef char assert_projection_radius[
	(offsetof(convex_2df0b0, radius) == offsetof(c_convex_shape, radius)) ? 1 : -1];

float c_convex_shape::reach(__m128 const *direction) const
{
	return ((convex_2df0b0 const *)this)->reach(direction);
}

void c_convex_shape::collect_hit(void const *query, body_2df110 const *body, collector_2df110 *collector) const
{
	((shape_2df110 const *)this)->function_2df110(query, body, collector);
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
