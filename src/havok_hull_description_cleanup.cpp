// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object holding two arrays of
// vectors: its destructor, which gives back the storage each array owns.
#include "reference_counted_2d88a0.h"
#include <xmmintrin.h>

struct s_havok_hull_vector_array
{
	__m128 *data;
	long size;
	unsigned long capacity_and_flags;

	~s_havok_hull_vector_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			void *block = data;
			g_havok_block_allocator->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(__m128), 0x12);
		}
	}
};

class c_havok_hull_description_storage
{
public:
	long field_0;
	long field_4;
	s_havok_hull_vector_array first;
	s_havok_hull_vector_array second;

	~c_havok_hull_description_storage();
};

// Holds the user value, radius and two arrays released when the hull description is destroyed.
// @retail 0x2fd170
c_havok_hull_description_storage::~c_havok_hull_description_storage()
{
}

// destroys one object in place, as a callback
// @retail 0x2fd200
void __cdecl havok_hull_type_release_description(c_havok_hull_description_storage *object)
{
	object->~c_havok_hull_description_storage();
}
