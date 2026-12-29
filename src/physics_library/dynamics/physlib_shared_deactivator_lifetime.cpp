// @flags /O2 /GL- /Ob1
// Makes and destroys the deactivators that keep bodies from sleeping.
// The shared deactivator and individually allocated instances both start
// with one reference and use the same cleanup when destroyed.

#include "physlib_shared_deactivator.h"
#include <new>
#include "physlib_shared_deactivator_lifetime.h"

// Leaves cleanup to c_reference_object, which removes any registered name.
// Type descriptors and deactivators share this reference base.
// @retail 0x3192b0
c_physlib_typed_reference_base::~c_physlib_typed_reference_base()
{
}

// @retail 0x3192c0
__forceinline c_physlib_shared_deactivator::c_physlib_shared_deactivator()
{
}

// @retail 0x3192d0 deleting c_physlib_shared_deactivator

// Creates and returns a separate deactivator that votes against sleep in both tests.
// It saves the allocation size so deletion can return the block under tag 0x26.
// @retail 0x31c4f0
c_physlib_shared_deactivator *__cdecl physlib_deactivator_create_no_sleep()
{
	c_physlib_shared_deactivator *object = (c_physlib_shared_deactivator *)g_physlib_block_allocator->allocate_block(
		sizeof(c_physlib_shared_deactivator), k_physlib_deactivator_tag);
	object->size_and_flags = sizeof(c_physlib_shared_deactivator);
	return ::new (object) c_physlib_shared_deactivator;
}
