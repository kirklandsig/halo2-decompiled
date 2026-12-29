// @flags /O2 /GL-
// Keeps the totals of what the physics solver needs for an island, as constraints and bodies come and go. An island is
// a group of bodies that are solved together. Its joints and contacts can also connect a body to a fixed body.
// physlib_island_constraint_solver.cpp lays out the solver's memory by these totals.

#include "physlib_simulation_island.h"

inline long physlib_island_usage_maximum(long first, long second)
{
	return first > second ? first : second;
}

// Adds what a constraint needs, or what a change of it adds. maximum_term_bytes keeps the largest of all the maxima and
// term bytes that ever came in one call.
// @retail 0x315f60
void c_physlib_simulation_island::add_constraint_usage(c_physlib_indexed_island_constraint *constraint, const s_physlib_constraint_info *amount)
{
	maximum_term_bytes = physlib_island_usage_maximum(maximum_term_bytes, amount->maximum_term_bytes);
	maximum_term_bytes = physlib_island_usage_maximum(maximum_term_bytes, amount->term_bytes);
	term_bytes += amount->term_bytes;
	operation_bytes += amount->operation_bytes;
	result_count += amount->result_count;
}

// Takes away what a constraint no longer needs. maximum_term_bytes stays as it is.
// @retail 0x315fb0
void c_physlib_simulation_island::subtract_constraint_usage(c_physlib_indexed_island_constraint *constraint, const s_physlib_constraint_info *amount)
{
	term_bytes -= amount->term_bytes;
	operation_bytes -= amount->operation_bytes;
	result_count -= amount->result_count;
}

// Adds the size of the record that a body's motion writes for the solver.
// @retail 0x315fe0
void c_physlib_simulation_island::add_motion_state_bytes(long amount)
{
	motion_state_bytes += amount;
}

// Takes away the size of a body's record.
// @retail 0x315ff0
void c_physlib_simulation_island::remove_motion_state_bytes(long amount)
{
	motion_state_bytes -= amount;
}
