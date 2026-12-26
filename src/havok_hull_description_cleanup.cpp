// @flags /O2 /GL- /GX
// Destroying a hull description releases its vertex and plane arrays. Each array skips
// the release if the high bit of its capacity marks storage it does not own.

#include "havok_referenced_objects.h"
#include <xmmintrin.h>
#include "havok_hull_description_cleanup.h"

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff

enum
{
	_havok_allocation_tag_array = 0x12
};

struct s_havok_hull_vector_array
{
	__m128 *data;
	long size;
	unsigned long capacity_and_flags;

	~s_havok_hull_vector_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			void *block = data;
			g_havok_block_allocator->release_block(block,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(__m128), _havok_allocation_tag_array);
		}
	}
};

// This view of s_havok_convex_hull_description gives each array its own destructor.
class c_havok_hull_description_storage
{
public:
	long user_value;
	long radius;
	s_havok_hull_vector_array vertices;
	s_havok_hull_vector_array planes;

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
