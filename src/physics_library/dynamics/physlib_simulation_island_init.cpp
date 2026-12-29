// @flags /O2 /GL-
// A new simulation island starts awake in the supplied world. Other islands can process new overlaps
// with its bodies immediately without queuing them here for the next sweep.
// An island groups bodies that the solver advances together and that sleep together.
// All seven arrays start empty. The body and ordered constraint lists each have one inline slot.
#include "physlib_simulation_island.h"

// @retail 0x3171a0
c_physlib_simulation_island::c_physlib_simulation_island(long owning_world)
	: world(owning_world), dirty(false), is_awake(true), successful_strict_check_count(0),
	  can_add_pairs_directly(true), strict_elapsed_seconds(0), relaxed_elapsed_seconds(0)
{
	cluster_change_time = NONE;
	cluster_change_flags = 0;
	needs_overflow_recovery = 0;
}
