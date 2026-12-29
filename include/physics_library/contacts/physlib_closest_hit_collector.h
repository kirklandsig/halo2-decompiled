/* Declares c_physlib_closest_hit_collector, which keeps the closest point that a query reports.
   A linear cast uses the closest contact at each position to decide how far it can advance. */

#ifndef PHYSLIB_CLOSEST_HIT_COLLECTOR_H
#define PHYSLIB_CLOSEST_HIT_COLLECTOR_H

#include <xmmintrin.h>
#include "layout_checks.h"

/* The query stores signed separation in the fourth component of the contact position. */
struct s_physlib_closest_hit
{
	enum { k_physlib_hit_distance_lane = 3 };

	__m128 position;
	__m128 normal;
	float distance() const { return position.m128_f32[k_physlib_hit_distance_lane]; }
};

/* A closest point query can use early_out as a separation limit. The collector below accepts
   its first hit unconditionally and then lowers the limit as closer hits arrive. */
class c_physlib_hit_collector_base
{
public:
	virtual ~c_physlib_hit_collector_base() {}
	virtual void add_hit(s_physlib_closest_hit const *candidate) = 0;
	float early_out;
};

/* The caller clears has_hit and sets the initial early_out limit before the query. */
class c_physlib_closest_hit_collector : public c_physlib_hit_collector_base
{
public:
	bool has_hit;
	s_physlib_closest_hit hit;

	/* Keeps the hit with the smallest signed separation, so the deepest overlap wins.
	   The first hit sets early_out. Each closer hit replaces the stored hit and lowers early_out. */
	virtual void add_hit(const s_physlib_closest_hit *candidate);
};

CHECK_SIZE(c_physlib_hit_collector_base, 8);

#endif
