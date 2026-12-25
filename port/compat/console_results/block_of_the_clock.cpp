// port/compat/console_results/block_of_the_clock.cpp: the physics library's clock keeps its block's size
// (src/havok_clock_create.cpp).

#include "../../../src/havok_clock_create.cpp"
#include "check.h"
#include "memory_blocks.h"

static void port_test(void)
{
	port_make_memory();
	port_check_block(havok_processor_clock_create(), 8, 0x13, "the clock");
}
