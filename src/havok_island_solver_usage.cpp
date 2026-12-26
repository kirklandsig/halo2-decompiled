// @flags /O2 /GL-
// Each island tracks solver storage for constraints and body motion. maximum_term_bytes covers both
// the reported maximum and the term bytes of any single addition. Removing a constraint
// reduces the running totals but leaves maximum_term_bytes unchanged.

#include "havok_simulation_island.h"

inline long havok_island_usage_maximum(long first, long second)
{
	return first > second ? first : second;
}

// @retail 0x315f60
void c_havok_simulation_island::add_constraint_usage(c_havok_indexed_island_constraint *constraint, const s_havok_constraint_info *amount)
{
	maximum_term_bytes = havok_island_usage_maximum(maximum_term_bytes, amount->maximum_term_bytes);
	maximum_term_bytes = havok_island_usage_maximum(maximum_term_bytes, amount->term_bytes);
	term_bytes += amount->term_bytes;
	operation_bytes += amount->operation_bytes;
	result_count += amount->result_count;
}

// @retail 0x315fb0
void c_havok_simulation_island::subtract_constraint_usage(c_havok_indexed_island_constraint *constraint, const s_havok_constraint_info *amount)
{
	term_bytes -= amount->term_bytes;
	operation_bytes -= amount->operation_bytes;
	result_count -= amount->result_count;
}

// @retail 0x315fe0
void c_havok_simulation_island::add_motion_state_bytes(long amount)
{
	motion_state_bytes += amount;
}

// @retail 0x315ff0
void c_havok_simulation_island::remove_motion_state_bytes(long amount)
{
	motion_state_bytes -= amount;
}
