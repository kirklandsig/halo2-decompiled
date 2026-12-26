// Check the eight-byte allocation for the physics clock. The constructor must preserve the size that the
// allocator writes into the block.

#include "../../../src/havok_clock_create.cpp"
#include "check.h"
#include "memory_blocks.h"

static void port_test(void)
{
	port_make_memory();
	port_check_block(havok_processor_clock_create(), 8, 0x13, "the clock");
}
