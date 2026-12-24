// @flags /O2 /GL-
// Havok (third-party physics library): a pair passed on to the collector at
// +8 with its two bodies swapped.
#include "lane_b_flip_collectors.h"

// @retail 0x3018d0
void c_havok_flip_body_pair_collector::add(s_havok_child_query_body const *a, s_havok_child_query_body const *b)
{
	collector->add(b, a);
}
