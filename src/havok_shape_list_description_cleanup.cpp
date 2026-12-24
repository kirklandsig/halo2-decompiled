// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object holding two arrays of
// four-byte values: its destructor, which gives back the storage each array
// owns.
#include "havok_referenced_objects.h"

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

// Groups the list user value with the arrays of child pointers and filters released on destruction.
// @retail 0x2fdf00
c_havok_list_description_storage::~c_havok_list_description_storage()
{
}

// destroys one object in place, as a callback
// @retail 0x2fdf90
void __cdecl havok_shape_list_release_description(c_havok_list_description_storage *object)
{
	object->~c_havok_list_description_storage();
}
