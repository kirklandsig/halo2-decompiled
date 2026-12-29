// @flags /O2 /GL-
// Reporting a pair of overlapping bodies from a query that took the two bodies the other way round: the pair goes on to
// the real collector with its bodies swapped back. Its stop flag is not passed back to the query.
#include "physlib_flip_collectors.h"

// @retail 0x3018d0
void c_physlib_flip_body_pair_collector::add(s_physlib_child_query_body const *body_a, s_physlib_child_query_body const *body_b)
{
	collector->add(body_b, body_a);
}
