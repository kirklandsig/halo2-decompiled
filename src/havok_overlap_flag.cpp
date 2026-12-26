// @flags /O2 /GL-
// The overlap collector flags the first body pair so the query can stop early.
// The bounding volume agent reads the flag as early_out, which shares a byte with can_stop_early.

#include "havok_bounding_volume_agents.h"

// @retail 0x3019f0
void c_havok_flag_body_pair_collector::add(s_havok_child_query_body const *, s_havok_child_query_body const *)
{
	can_stop_early = true;
}
