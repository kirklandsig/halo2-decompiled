// @flags /O2 /GL-
// A new simulation island starts awake in the supplied world and can accept pairs directly.
// All seven arrays start empty. The body and ordered constraint lists each have one inline slot.
#include "havok_simulation_island.h"

// @retail 0x3171a0
c_havok_simulation_island::c_havok_simulation_island(long owning_world)
	: world(owning_world), dirty(false), is_awake(true), successful_check_count(false),
	  can_add_pairs_directly(true), short_deactivation_time(0), long_deactivation_time(0)
{
	cluster_change_time = -1;
	cluster_change_flags = 0;
	needs_overflow_recovery = 0;
}
