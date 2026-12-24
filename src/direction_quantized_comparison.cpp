// @flags /O2 /Ob1 /arch:SSE /Gr
/* Compares directions after packing them, allowing an angular difference of about 13 degrees. */

#include "base_definitions.h"
#include "bitstream_vectors.h"

/* Equal indices always match. Otherwise the squared distance between the unpacked unit vectors
   must be strictly less than 0.05. */
// @retail 0x24f7b0
bool vector3f::quantized_equal(vector3f const *other) const
{
	long index = direction_pack_unit_vector(this);
	long other_index = direction_pack_unit_vector(other);
	bool is_equal;
	if (index == other_index)
		is_equal = true;
	else
	{
		vector3f a;
		vector3f b;
		direction_unpack_unit_vector(index, &a);
		direction_unpack_unit_vector(other_index, &b);
		real x = a.i - b.i;
		real y = a.j - b.j;
		real z = a.k - b.k;
		is_equal = x * x + y * y + z * z < 0.05f;
	}
	return is_equal;
}
