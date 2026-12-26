/* port/graphics/graphics_combiners.h: shared storage and byte writers for
   compiling a draw's colour program into machine code for four pixels
   (graphics_combiners.c) or eight (graphics_combiners_eight.c). */

#ifndef PORT_GRAPHICS_COMBINERS_H
#define PORT_GRAPHICS_COMBINERS_H

#include "graphics_plan.h"

/* On 32-bit x86, port_host_code_memory supplies writable, executable
   memory on both Linux and Windows. */
#if defined(__i386__)
#include "../runtime/host_memory.h"
#define PORT_CODE_HOST 1
#else
#define PORT_CODE_HOST 0
#endif

/* Each plan has one code region. The first PORT_CODE_FOUR_BYTES hold
   the four-pixel code and the rest hold the eight-pixel code. */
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

/* Return the plan's pool index, or PORT_PLAN_POOL for the separate
   plan used by a draw outside the queue. */
size_t port_plan_place(struct port_pixel_plan const *plan);
/* Return the start of the plan's code region, or NULL if allocation fails. */
unsigned char *port_code_region(struct port_pixel_plan const *plan);

#endif
