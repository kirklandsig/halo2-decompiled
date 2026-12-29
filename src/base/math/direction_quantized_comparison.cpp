// @flags /O2 /Ob1 /arch:SSE /Gr
/* Compares directions after packing them, allowing an angular difference of about 13 degrees. */

#include "base_definitions.h"
#include "bitstream_vectors.h"

#define k_direction_distance_squared_limit 0.05f

/* Returns true if the packed directions have equal indices or their unpacked unit vectors
   have a squared distance strictly less than 0.05. */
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
		vector3f unpacked;
		vector3f other_unpacked;
		direction_unpack_unit_vector(index, &unpacked);
		direction_unpack_unit_vector(other_index, &other_unpacked);
		real x = unpacked.i - other_unpacked.i;
		real y = unpacked.j - other_unpacked.j;
		real z = unpacked.k - other_unpacked.k;
		is_equal = x * x + y * y + z * z < k_direction_distance_squared_limit;
	}
	return is_equal;
}
