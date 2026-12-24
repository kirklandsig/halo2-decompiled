#include "base_definitions.h"
#include "bitstream_vectors.h"

// @flags /O2 /Ob1 /arch:SSE /Gr

/* Compares the packed directions, then their decoded squared distance. */
// @retail 0x24f7b0
bool vector3f::quantized_equal(vector3f const *other) const
{
	long index = direction_pack_unit_vector(this);
	long other_index = direction_pack_unit_vector(other);
	bool local_0;
	if (index == other_index)
		local_0 = true;
	else
	{
		vector3f a;
		vector3f b;
		direction_unpack_unit_vector(index, &a);
		direction_unpack_unit_vector(other_index, &b);
		real x = a.i - b.i;
		real y = a.j - b.j;
		real z = a.k - b.k;
		local_0 = x * x + y * y + z * z < 0.05f;
	}
	return local_0;
}
