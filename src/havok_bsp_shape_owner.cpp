#include "base_definitions.h"
#include "havok_bsp_shape_owner.h"
#include <new>
// @flags /O2 /Ob1 /Gr

class c_havok_block_allocator
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *havok_shape_create_swept_child(long arg_0, long arg_1) = 0;
};

extern c_shape_owner *g_havok_bsp_shape_owner;

inline c_shape_owner::c_shape_owner(c_havok_reference_counted *arg_0, long arg_1)
 : c_shape_library_base_a(arg_0, arg_1), object(arg_0)
{
 ++arg_0->reference_count;
}

// Pairs the supplied collection with the BSP collision tree and stores the new owner globally.
// @retail 0x1c3b20
c_shape_owner *havok_bsp_create_shape_owner(c_havok_reference_counted *arg_0)
{
 void *local_0 = ((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0x18, 0x22);
 ((c_shape_library_base_a *)local_0)->flags = 0x18;
 c_shape_owner *local_1 = new (local_0) c_shape_owner(arg_0, *(long *)((byte *)g_loaded_level_section + 0x1e4));
 g_havok_bsp_shape_owner = local_1;
 return local_1;
}
