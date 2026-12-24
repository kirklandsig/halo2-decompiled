// @flags /O2 /GL- /Ob1
// Havok (third-party physics library): the shared object of kind 1, built
// with one reference and destroyed as its base is.
// The global instance and allocated instances use the same lifetime interface.
#include "havok_shared_deactivator.h"
#include <new>

// Provides the reference base shared by the entity deactivator and class descriptors.
// @retail 0x3192b0
c_havok_typed_reference_base::~c_havok_typed_reference_base()
{
}

// Provides a shared entity deactivator that returns false for both deactivation tests.
// @retail 0x3192c0
__forceinline c_havok_shared_deactivator::c_havok_shared_deactivator()
{
}

// The deleting wrapper calls the shared teardown before optionally releasing storage.
// @retail 0x3192d0 deleting c_havok_shared_deactivator

// Allocates and constructs a deactivator that returns false for both sleep tests.
// @retail 0x31c4f0
c_havok_shared_deactivator *__cdecl havok_deactivator_create_no_sleep()
{
	c_havok_shared_deactivator *object = (c_havok_shared_deactivator *)g_havok_block_allocator->allocate_block(
		sizeof(c_havok_shared_deactivator), 0x26);
	object->flags = sizeof(c_havok_shared_deactivator);
	return ::new (object) c_havok_shared_deactivator;
}
