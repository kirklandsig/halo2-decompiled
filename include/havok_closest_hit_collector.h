#ifndef HAVOK_CLOSEST_HIT_COLLECTOR_H
#define HAVOK_CLOSEST_HIT_COLLECTOR_H
#include <xmmintrin.h>

struct s_havok_closest_hit
{
	__m128 position;
	__m128 normal;
	float distance() const { return position.m128_f32[3]; }
};

// Shared view of the collector whose operation keeps the nearest hit.
class c_havok_hit_collector_base
{
public:
 virtual ~c_havok_hit_collector_base() {}
 virtual void add_hit(s_havok_closest_hit const *) = 0;
 float early_out;
};
class c_havok_closest_hit_collector : public c_havok_hit_collector_base
{
public:
	bool has_hit;
	s_havok_closest_hit hit;

	virtual void add_hit(const s_havok_closest_hit *candidate);
};

typedef char assert_collector_size[(sizeof(c_havok_hit_collector_base) == 8) ? 1 : -1];
#endif
