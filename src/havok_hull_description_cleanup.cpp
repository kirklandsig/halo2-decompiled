// @flags /O2 /GL- /GX
// Destroying a hull description releases its vertex and plane arrays. Each array skips
// the release if the high bit of its capacity marks storage it does not own.

#include "havok_referenced_objects.h"
#include <xmmintrin.h>
#include "havok_hull_description_cleanup.h"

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

// @retail 0x2fd170
c_havok_hull_description_storage::~c_havok_hull_description_storage()
{
}

// This callback destroys the description in place. The caller retains the memory that holds it.
// @retail 0x2fd200
void __cdecl havok_hull_type_release_description(c_havok_hull_description_storage *object)
{
	object->~c_havok_hull_description_storage();
}
