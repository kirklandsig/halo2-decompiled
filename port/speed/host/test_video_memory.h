/* port/speed/host/test_video_memory.h: the memory that a host test's textures
   lie in, for the tests that give the drawing textures as the game does, by
   their physical address. The test defines TEST_MEMORY, its bytes. */

#ifndef PORT_SPEED_TEST_VIDEO_MEMORY_H
#define PORT_SPEED_TEST_VIDEO_MEMORY_H

#include "../../graphics/graphics.h"

#define TEST_PHYSICAL 0x100000u      /* the address the memory begins at */
static BYTE __attribute__((aligned(4096))) test_memory[TEST_MEMORY];

void *port_video_pointer(DWORD physical)
{
	return test_memory + (physical - TEST_PHYSICAL);
}

/* a texel's number in the swizzled order of a texture of 2^ACROSS by 2^DOWN:
   the column's and the row's bits in turns, the longer side's last bits on
   top */
static unsigned test_swizzled(unsigned column, unsigned row, unsigned across, unsigned down)
{
	unsigned out = 0, at = 0, bit;
	for (bit = 0; bit < across || bit < down; bit++)
	{
		if (bit < across)
			out |= (column >> bit & 1) << at++;
		if (bit < down)
			out |= (row >> bit & 1) << at++;
	}
	return out;
}

#endif
