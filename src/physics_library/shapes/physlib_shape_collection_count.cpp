// @flags /O2 /GL-
// The collection counts children by following their keys until it reaches -1.

#include "physlib_shape_collection.h"

// @retail 0x2fbb40
long c_physlib_shape_collection::child_count()
{
	int count = 0;
	for (int key = first(); key != NONE; key = next(key))
	{
		count++;
	}
	return count;
}
