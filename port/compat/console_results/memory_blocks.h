/* port/compat/console_results/memory_blocks.h: the game's allocator, made up, for block_of_*.cpp. The size of a
   block is written into it before its constructor runs, and the block is given back with that size. A newer
   compiler clears an object that is made with `new T()`, the console's does not: with clang the size was lost. */

#include <new>

/* blocks full of 0xcd, each remembered with the size and the tag it was asked for */
c_havok_block_release_view *g_havok_memory_allocator;

struct s_port_block
{
	unsigned char *start;
	long size, tag;
};
static s_port_block port_blocks[64];
static int port_block_count;
static long port_room[0x4000];
static long port_used;

class c_port_memory : public c_havok_memory_allocator
{
public:
	virtual void *allocate_block(long size, long tag)
	{
		s_port_block &block = port_blocks[port_block_count++];
		block.start = (unsigned char *)port_room + port_used;
		block.size = size;
		block.tag = tag;
		for (long i = 0; i < size; i++)
		{
			block.start[i] = 0xcd;
		}
		port_used += (size + 31) & ~15;
		return block.start;
	}
};

/* what the console's code leaves in the block: its size where the allocation wrote it, and one reference */
static void port_check_block(void *object, long size, long tag, char const *what)
{
	unsigned short *words = (unsigned short *)object;
	int found = 0;

	for (int i = 0; i < port_block_count; i++)
	{
		found += port_blocks[i].start == object && port_blocks[i].size == size && port_blocks[i].tag == tag;
	}
	printf("%s: size %d of %d, %d reference\n", what, words[2], (int)size, words[3]);
	port_check(found == 1, "its block has the console's size and tag");
	port_check(words[2] == size, "the block still knows its size");
	port_check(words[3] == 1, "and is held once");
}

/* (a global's constructor would not run in this build) */
static void port_make_memory(void)
{
	static long room[sizeof(c_port_memory) / sizeof(long)];

	g_havok_memory_allocator = (c_havok_block_release_view *)::new (room) c_port_memory;
}
