// @flags /O2 /GL- /GX
// A shape list description releases the storage it owns for child pointers and collision filters.
// Both arrays use four bytes per entry. The high bit of the capacity marks unowned storage.
#include "havok_referenced_objects.h"
#include "havok_shape_list_description_cleanup.h"

struct s_havok_list_description_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;

	~s_havok_list_description_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			void *block = data;
			g_havok_block_allocator->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(long), 0x12);
		}
	}
};

class c_havok_list_description_storage
{
public:
	long field_0;
	s_havok_list_description_array first;
	s_havok_list_description_array second;

	~c_havok_list_description_storage();
};

// The description holds the list's user value followed by the two arrays.
// @retail 0x2fdf00
c_havok_list_description_storage::~c_havok_list_description_storage()
{
}

// The cleanup callback destroys the description in place and leaves its memory to the caller.
// @retail 0x2fdf90
void __cdecl havok_shape_list_release_description(c_havok_list_description_storage *object)
{
	object->~c_havok_list_description_storage();
}
