// @flags /O2 /GL-
// Havok (third-party physics library): the constructor of an object built
// on two interfaces, holding switches, a value passed in and seven empty
// arrays (two of them with room for one value inline).
#include "owner_317280.h"

// Owns body, action, constraint and pair lists and tracks their usage and changes.
// @retail 0x3171a0
c_havok_simulation_island::c_havok_simulation_island(long value)
	: field_20(value), dirty(false), flag_29(true), flag_2c(false), flag_30(true), field_34(0), field_38(0)
{
	field_a8 = -1;
	field_ac = 0;
	flag_ae = 0;
}
