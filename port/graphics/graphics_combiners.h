/* port/graphics/graphics_combiners.h: what the two writers of a draw's colour program
   as machine code share (graphics_combiners.c for four pixels,
   graphics_combiners_eight.c for eight): the memory for the code, and its bytes
   written one after another. */

#ifndef PORT_GRAPHICS_COMBINERS_H
#define PORT_GRAPHICS_COMBINERS_H

#include "graphics_plan.h"

/* the memory is the runtime's (port_host_code_memory), which gives it on
   both hosts, so the Windows image runs the draws' code too */
#if defined(__i386__)
#include "../runtime/host_memory.h"
#define PORT_CODE_HOST 1
#else
#define PORT_CODE_HOST 0
#endif

/* (a region's first part is the code for four pixels', the rest the one
   for eight's) */
#define PORT_CODE_REGION_BYTES 49152
#define PORT_CODE_FOUR_BYTES 24576

/* code being written: where the next byte goes, and whether there was no room for one */
struct port_code
{
	unsigned char *at, *end;
	int failed;
};

static inline void port_code_byte(struct port_code *c, unsigned value)
{
	if (c->at < c->end)
		*c->at++ = (unsigned char)value;
	else
		c->failed = 1;
}

static inline void port_code_word(struct port_code *c, uint32_t value)
{
	port_code_byte(c, value & 0xff);
	port_code_byte(c, (value >> 8) & 0xff);
	port_code_byte(c, (value >> 16) & 0xff);
	port_code_byte(c, (value >> 24) & 0xff);
}

/* a plan's place among the regions of its code: its own in the pool, or the one after them */
size_t port_plan_place(struct port_pixel_plan const *plan);
unsigned char *port_code_region(struct port_pixel_plan const *plan);

#endif
