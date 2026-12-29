// @flags /O2 /GL-
// The overlap collector flags the first body pair so the query can stop early.
// The bounding volume agent reads the flag after the query.

#include "physlib_bounding_volume_agents.h"

// @retail 0x3019f0
void c_physlib_flag_body_pair_collector::add(s_physlib_child_query_body const *, s_physlib_child_query_body const *)
{
	early_out = true;
}
