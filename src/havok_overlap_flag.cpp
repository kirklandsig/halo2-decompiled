// @flags /O2 /GL-
// Havok (third-party physics library): sets the flag at offset 4; its two
// arguments are unused.

#include "havok_bounding_volume_agents.h"

// @retail 0x3019f0
void c_havok_flag_body_pair_collector::add(s_havok_child_query_body const *, s_havok_child_query_body const *)
{
    can_stop_early = true;
}
