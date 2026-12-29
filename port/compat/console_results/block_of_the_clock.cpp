// Checks that the physics clock's constructor preserves the size that the allocator writes into its block.

#include "../../../src/physics_library/base/physlib_clock_create.cpp"
#include "check.h"
#include "memory_blocks.h"

static void port_test(void)
{
	long const expected_clock_bytes = 8, expected_service_tag = 0x13;

	port_make_memory();
	port_check_block(physlib_processor_clock_create(), expected_clock_bytes, expected_service_tag, "the clock");
}
