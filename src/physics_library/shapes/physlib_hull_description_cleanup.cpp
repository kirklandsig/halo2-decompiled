// @flags /O2 /GL- /GX
// Destroying a hull description releases its vertex and plane arrays. Each array skips
// the release if the high bit of its capacity marks storage it does not own.

#include "physlib_referenced_objects.h"
#include <xmmintrin.h>
#include "physlib_hull_description_cleanup.h"

struct s_physlib_hull_vector_array
{
	__m128 *data;
	long size;
	unsigned long capacity_and_flags;

	~s_physlib_hull_vector_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			void *block = data;
			g_physlib_block_allocator->release_block(block,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(__m128), k_physlib_array_block_tag);
		}
	}
};

// This view of s_physlib_convex_hull_description gives each array its own destructor.
class c_physlib_hull_description_storage
{
public:
	long user_value;
	long radius;
	s_physlib_hull_vector_array vertices;
	s_physlib_hull_vector_array planes;

	~c_physlib_hull_description_storage();
};

// @retail 0x2fd170
c_physlib_hull_description_storage::~c_physlib_hull_description_storage()
{
}

// This callback destroys the description in place. The caller retains the memory that holds it.
// @retail 0x2fd200
void __cdecl physlib_hull_type_release_description(c_physlib_hull_description_storage *object)
{
	object->~c_physlib_hull_description_storage();
}
