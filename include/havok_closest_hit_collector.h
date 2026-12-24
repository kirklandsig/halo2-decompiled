#ifndef HAVOK_CLOSEST_HIT_COLLECTOR_H
#define HAVOK_CLOSEST_HIT_COLLECTOR_H
// Havok (third-party physics library): the collector of a query that keeps only the nearest of the hits it is
// given.
#include <xmmintrin.h>

// The fourth component of position holds the signed separation between the shapes.
struct s_havok_closest_hit
{
	__m128 position;
	__m128 normal;
	float distance() const { return position.m128_f32[3]; }
};

// What a query reports its hits to. A hit farther away than early_out is of no more use to the collector.
class c_havok_hit_collector_base
{
public:
 virtual ~c_havok_hit_collector_base() {}
 virtual void add_hit(s_havok_closest_hit const *) = 0;
 float early_out;
};

// The caller clears has_hit and sets the initial early_out limit before the query.
class c_havok_closest_hit_collector : public c_havok_hit_collector_base
{
public:
	bool has_hit;
	s_havok_closest_hit hit;

	virtual void add_hit(const s_havok_closest_hit *candidate);
};

typedef char assert_collector_size[(sizeof(c_havok_hit_collector_base) == 8) ? 1 : -1];
#endif
