// @flags /O2 /GL-
// Havok (third-party physics library): an object with an array of pairs of
// reference-counted objects, filled from two lists and copied out into two.
#include "physics_shape_list.h"

// @retail 0x2fc200
void class_2fc200::function_2fc200(lists_2fc200 *lists) const
{
	function_2df210(&lists->field_0);
	lists->field_4.size = 0;
	long count = pairs.size;
	lists->field_4.resize(count);
	lists->field_10.resize(count);
	for (long i = 0; i < count; i++)
	{
		lists->field_4.data[i] = pairs.data[i].field_0;
		lists->field_10.data[i] = pairs.data[i].field_4;
	}
}

// @retail 0x2fc2a0
void class_2fc200::function_2fc2a0(referenced_2d88a0 **first, long count, referenced_2d88a0 **second)
{
	pairs.resize(count);
	for (long i = 0; i < count; i++)
	{
		if (first[i] != 0)
		{
			pairs.data[i].field_0 = first[i];
			pairs.data[i].field_4 = second != 0 ? second[i] : 0;
			first[i]->reference_count++;
		}
	}
}
