/* These macros forward collision results from a query that swaps the two bodies.
   The flip collectors restore the caller's body order before passing on a pair, a contact or a sweep hit.
   The original virtual tables use the add methods of c_havok_flip_body_pair_collector,
   c_havok_flip_point_collector and c_havok_flip_cast_collector in these slots.
   The matching build needs only the table's address, so its methods are empty. */

#ifndef HAVOK_FLIP_FORWARDING_H
#define HAVOK_FLIP_FORWARDING_H

#if GAME_BUILD

#include "havok_flip_collectors.h"

#define HAVOK_FORWARD_FLIPPED_PAIR(first, second) \
	((c_havok_flip_body_pair_collector *)(void *)this)->c_havok_flip_body_pair_collector::add( \
		(s_havok_child_query_body const *)first, (s_havok_child_query_body const *)second);
#define HAVOK_FORWARD_FLIPPED_CONTACT(hit) \
	((c_havok_flip_point_collector *)(void *)this)->c_havok_flip_point_collector::add((s_havok_collision_point const *)hit);
#define HAVOK_FORWARD_FLIPPED_SWEEP_HIT(hit) \
	((c_havok_flip_cast_collector *)(void *)this)->c_havok_flip_cast_collector::add((s_havok_collision_point const *)hit);

#else

#define HAVOK_FORWARD_FLIPPED_PAIR(first, second)
#define HAVOK_FORWARD_FLIPPED_CONTACT(hit)
#define HAVOK_FORWARD_FLIPPED_SWEEP_HIT(hit)

#endif

#endif
