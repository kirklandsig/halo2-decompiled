/* Provides a test allocator and checks for the physics constructors in the block_of_*.cpp tests.
   The game writes the size into the block before construction and needs it again when releasing the block.
   Value-initialization with new T() can clear that field. */

#include <new>
#include <string.h>
#include "physics_allocator.h"

/* The physics constructors allocate their blocks through this pointer. port_make_memory sets it. */
c_physlib_block_release_view *g_physlib_memory_allocator;

struct s_port_block
{
	unsigned char *start;
	long size, tag;
};

enum { k_maximum_test_blocks = 64, k_test_storage_longs = 0x4000 };
static s_port_block port_blocks[k_maximum_test_blocks];
static int port_block_count;
static long port_room[k_test_storage_longs];
static long port_bytes_used;

/* Fills each block with 0xcd and records its requested size and tag in port_blocks.
   Tests must leave enough room in port_blocks for every allocation and in port_room for the blocks,
   including the rounding and the gap after each block. The allocator checks neither limit. */
class c_port_memory : public c_physlib_memory_allocator
{
public:
	virtual void *allocate_block(long size, long tag)
	{
		s_port_block &block = port_blocks[port_block_count++];
		block.start = (unsigned char *)port_room + port_bytes_used;
		block.size = size;
		block.tag = tag;
		if (size > 0)
			memset(block.start, 0xcd, size);
		long const alignment = 16, gap = 16;
		long const rounded_size = (size + alignment - 1) & ~(alignment - 1);
		port_bytes_used += rounded_size + gap;
		return block.start;
	}
};

/* Checks that the allocation has the expected size and tag and that the constructed object
   retains its allocation size and holds one reference. */
static void port_check_block(void *object, long size, long tag, char const *what)
{
	s_physlib_block_header const *header = (s_physlib_block_header const *)object;
	int found = 0;

	for (int i = 0; i < port_block_count; i++)
	{
		found += port_blocks[i].start == object && port_blocks[i].size == size && port_blocks[i].tag == tag;
	}
	printf("%s: size %d of %d, %d reference\n", what,
		header->allocation_size, (int)size, (unsigned short)header->reference_count);
	port_check(found == 1, "its block has the console's size and tag");
	port_check(header->allocation_size == size, "the block still knows its size");
	port_check(header->reference_count == 1, "and is held once");
}

/* Constructs and installs the test allocator explicitly. */
static void port_make_memory(void)
{
	static long room[sizeof(c_port_memory) / sizeof(long)];

	g_physlib_memory_allocator = (c_physlib_block_release_view *)::new (room) c_port_memory;
}
