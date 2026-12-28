/* Runs two helpers of the console result tests on the host, without the game's 32-bit data layouts: the allocator of
   memory_blocks.h, and port_fill_stack of check.h. tools_test.py builds and runs this. A check that fails ends the program. */

#include <assert.h>
#include "console_results/check.h"

/* memory_blocks.h derives its allocator from this class of the game's. Its functions are not needed here. */
class c_havok_memory_allocator {};
#include "console_results/memory_blocks.h"

/* Each block is filled up to its size, and the gap behind it stays zero. A size of zero or less gives an empty block.
   The sizes lie on both sides of the allocator's step of 16 bytes. */
static void check_block_fill(void)
{
	unsigned char const filled = 0xcd;
	long const sizes[] = { -1, 0, 1, 15, 16, 17 };
	c_port_memory memory;

	for (long size : sizes)
	{
		unsigned char *block = (unsigned char *)memory.allocate_block(size, 0);
		for (long i = 0; i < size; i++)
			assert(block[i] == filled);
		assert(block[size > 0 ? size : 0] == 0);
	}
}

/* The array's last element comes back as it was given: a byte, a float and a word, the last two as the tests use them. */
static void check_stack_fill(void)
{
	assert((port_fill_stack<unsigned char, 1>(0xa5) == 0xa5));
	assert((port_fill_stack<float, 512>(1.0e10f) == 1.0e10f));
	assert((port_fill_stack<unsigned int, 0x3e0>(0x42000995) == 0x42000995));
}

static void port_test(void)
{
	check_block_fill();
	check_stack_fill();
}
