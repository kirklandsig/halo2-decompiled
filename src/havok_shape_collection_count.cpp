// @flags /O2 /GL-
// The collection counts children by following their keys until it reaches -1.

#include "havok_shape_collection.h"

// @retail 0x2fbb40
long c_havok_shape_collection::child_count()
{
	int count = 0;
	for (int item = first(); item != -1; item = next(item))
	{
		count++;
	}
	return count;
}
