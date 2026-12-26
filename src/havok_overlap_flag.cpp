// @flags /O2 /GL-
// The bounding volume agent tests early_out after the query. It shares this byte with can_stop_early.

#include "havok_bounding_volume_agents.h"

// @retail 0x3019f0
void c_havok_flag_body_pair_collector::add(s_havok_child_query_body const *, s_havok_child_query_body const *)
{
	can_stop_early = true;
}
