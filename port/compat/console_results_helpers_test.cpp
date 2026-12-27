// Run the console result tests' memory helpers on the host, without the game's 32-bit data layouts.
// Only the test allocator's own allocate_block method is needed here.

#include <assert.h>
#include "console_results/check.h"

class c_havok_memory_allocator {};
#include "console_results/memory_blocks.h"

static void port_test(void)
{
	c_port_memory memory;
	long const sizes[] = { -1, 0, 1, 15, 16, 17 };
	for (long size : sizes)
	{
		unsigned char *block = (unsigned char *)memory.allocate_block(size, 0);
		for (long i = 0; i < size; i++)
			assert(block[i] == 0xcd);
		assert(block[size > 0 ? size : 0] == 0);
	}

	assert((port_fill_stack<unsigned char, 1>(0xa5) == 0xa5));
	assert((port_fill_stack<float, 512>(1.0e10f) == 1.0e10f));
	assert((port_fill_stack<unsigned int, 0x3e0>(0x42000995) == 0x42000995));
}
