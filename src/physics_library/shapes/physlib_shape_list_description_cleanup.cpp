// @flags /O2 /GL- /GX
// Releases the storage that a shape list description owns. The description is the record from which
// a shape list is built. It has one array of child pointers and one of collision filters.
// Both arrays use four bytes per entry. The high bit of the capacity marks unowned storage.
#include "physlib_referenced_objects.h"
#include "physlib_shape_list_description_cleanup.h"

struct s_physlib_list_description_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;

	~s_physlib_list_description_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			void *block = data;
			g_physlib_block_allocator->release_block(block, (capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(long), k_physlib_array_block_tag);
		}
	}
};

// This view of s_physlib_shape_list_info gives each array a destructor that frees the storage it owns.
class c_physlib_list_description_storage
{
public:
	long user_value;
	s_physlib_list_description_array child_shapes;
	s_physlib_list_description_array child_filters;

	~c_physlib_list_description_storage();
};

// Frees the storage the description owns for child pointers and collision filters.
// The description holds the list's user value followed by the two arrays.
// The array destructors run after the empty destructor body.
// Neither changes the child shapes' reference counts.
// @retail 0x2fdf00
c_physlib_list_description_storage::~c_physlib_list_description_storage()
{
}

// The cleanup callback destroys the description in place and leaves its memory to the caller.
// @retail 0x2fdf90
void __cdecl physlib_shape_list_release_description(c_physlib_list_description_storage *object)
{
	object->~c_physlib_list_description_storage();
}
