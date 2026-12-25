// port/compat/console_results/block_of_an_empty_array.cpp: the physics library's object with an empty array keeps its
// block's size (src/havok_array_service_create.cpp).

#include "../../../src/havok_array_service_create.cpp"
#include "check.h"
#include "memory_blocks.h"

static void port_test(void)
{
	port_make_memory();
	c_havok_array_service *object = havok_array_service_make();

	port_check_block(object, 0x14, 0x13, "the object with an empty array");
	port_check(!object->items.data && !object->items.count && object->items.capacity_and_flags == 0x80000000,
		"its array is empty and owns nothing");
}
