// @flags /O2 /GL-
// Havok (third-party physics library): counting the items of an iteration
// that ends at -1.

#include "shape_collection_2fbcc0.h"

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
