// @flags /O2 /GL-
// Havok (third-party physics library): the constructor of an object built
// on two interfaces, holding switches, a value passed in and seven empty
// arrays (two of them with room for one value inline).
#include "havok_simulation_island.h"

// Owns body, action, constraint and pair lists and tracks their usage and changes.
// @retail 0x3171a0
c_havok_simulation_island::c_havok_simulation_island(long value)
	: world(value), dirty(false), is_awake(true), successful_check_count(false), can_add_pairs_directly(true), short_deactivation_time(0), long_deactivation_time(0)
{
	contact_flags_time = -1;
	contact_flags = 0;
	needs_overflow_recovery = 0;
}
