// @flags /O2 /GL-
// Havok (third-party physics library): adding and taking away usage
// figures.

#include "owner_317280.h"

inline long havok_island_usage_maximum(long a, long b)
{
	return a > b ? a : b;
}

// @retail 0x315f60
void c_havok_simulation_island::add(c_havok_indexed_island_entity *entity, const s_havok_constraint_storage_requirements *amount)
{
	peak = havok_island_usage_maximum(peak, amount->field_0);
	peak = havok_island_usage_maximum(peak, amount->field_4);
	field_c += amount->field_4;
	field_10 += amount->field_8;
	field_18 += amount->field_c;
}

// @retail 0x315fb0
void c_havok_simulation_island::remove(c_havok_indexed_island_entity *entity, const s_havok_constraint_storage_requirements *amount)
{
	field_c -= amount->field_4;
	field_10 -= amount->field_8;
	field_18 -= amount->field_c;
}

// @retail 0x315fe0
void c_havok_simulation_island::add_14(long amount)
{
	field_14 += amount;
}

// @retail 0x315ff0
void c_havok_simulation_island::remove_14(long amount)
{
	field_14 -= amount;
}
