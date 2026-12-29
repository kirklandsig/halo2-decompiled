// Checks that the constructor of a physics service preserves the allocated block's size and leaves its array empty.

#include "../../../src/physics_library/base/physlib_array_service_create.cpp"
#include "check.h"
#include "memory_blocks.h"

static void port_test(void)
{
	long const expected_array_service_bytes = 0x14, expected_service_tag = 0x13;
	unsigned long const expected_unowned_flag = 0x80000000;

	port_make_memory();
	c_physlib_array_service *object = physlib_array_service_make();

	port_check_block(object, expected_array_service_bytes, expected_service_tag, "the object with an empty array");
	port_check(!object->items.data && !object->items.count && object->items.capacity_and_flags == expected_unowned_flag,
		"its array is empty and owns nothing");
}
