// @flags /O2 /GL-
// Havok (third-party physics library): adding and taking away usage
// figures.

#include "owner_317280.h"

inline long maximum_315f60(long a, long b)
{
	return a > b ? a : b;
}

// @retail 0x315f60
void owner_317280::add(entity_316000 *entity, const s_315f60 *amount)
{
	peak = maximum_315f60(peak, amount->field_0);
	peak = maximum_315f60(peak, amount->field_4);
	field_c += amount->field_4;
	field_10 += amount->field_8;
	field_18 += amount->field_c;
}

// @retail 0x315fb0
void owner_317280::remove(entity_316000 *entity, const s_315f60 *amount)
{
	field_c -= amount->field_4;
	field_10 -= amount->field_8;
	field_18 -= amount->field_c;
}

// @retail 0x315fe0
void owner_317280::add_14(long amount)
{
	field_14 += amount;
}

// @retail 0x315ff0
void owner_317280::remove_14(long amount)
{
	field_14 -= amount;
}
