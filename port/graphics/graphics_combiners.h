/* port/graphics/graphics_combiners.h: shared input checks, storage and byte writers for
   compiling a draw's colour program into machine code for four pixels
   (graphics_combiners.c) or eight (graphics_combiners_eight.c). */

#ifndef PORT_GRAPHICS_COMBINERS_H
#define PORT_GRAPHICS_COMBINERS_H

#include "graphics_plan.h"

/* PORT_CODE_HOST is 1 on 32-bit x86, the one processor the combiner
   compilers write machine code for, and 0 elsewhere. On that processor
   port_host_code_memory supplies writable, executable memory on both
   Linux and Windows. */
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

static inline void port_code_u32_le(struct port_code *c, uint32_t value)
{
	port_code_byte(c, value & 0xff);
	port_code_byte(c, (value >> 8) & 0xff);
	port_code_byte(c, (value >> 16) & 0xff);
	port_code_byte(c, (value >> 24) & 0xff);
}

/* the codes of the x86 instructions that both compilers write */
enum
{
	PORT_CODE_RET = 0xc3,
	/* The operations on vectors. SSE has the byte 0x0f ahead of these codes. AVX has a prefix of its own there, which says
	   the same (port_mix_put in graphics_combiners_eight_code.h). */
	PORT_CODE_LOAD = 0x28, PORT_CODE_STORE = 0x29, PORT_CODE_ADD = 0x58, PORT_CODE_MUL = 0x59, PORT_CODE_SUB = 0x5c,
	PORT_CODE_MIN = 0x5d, PORT_CODE_MAX = 0x5f, PORT_CODE_XOR = 0x57, PORT_CODE_AND = 0x54, PORT_CODE_AND_NOT = 0x55,
	PORT_CODE_OR = 0x56,
	/* With the byte that SSE needs ahead of 0x0f as the high byte: F3 for the truncation to integers, 66 for AND and
	   equality of integers. The eight-pixel compiler gives port_mix_put that prefix apart from the code. */
	PORT_CODE_TRUNCATE = 0xf35b, PORT_CODE_INT_AND = 0x66db, PORT_CODE_INT_EQUAL = 0x6676
};

/* What port_pixel_code_mode and port_pixel_wide_mode return when their
   settings ask for a check. The code check runs the four-pixel code
   against C. The wide check draws each band both ways (graphics_raster.c).
   It also compares cached eight-pixel programs and their descriptions
   with a fresh build. */
enum { PORT_PIXEL_CODE_CHECK = 2, PORT_PIXEL_WIDE_CHECK = 2 };

/* Return 1 if the stage computes the products and sums its writes need,
   each destination fits and each unknown input reads a valid slot.
   The function trusts the plan for the part each input reads and for
   each write's source code.
   DESTINATIONS is the number of slots a stage may write. The eight-pixel
   compiler keeps only the writable registers and has fewer destinations. */
static inline __attribute__((always_inline)) int port_code_stage_valid(
	struct port_plan_stage const *st, unsigned destinations)
{
	int part, w;
	if (st->need_sum && (!st->need_ab || !st->need_cd))
		return 0;
	for (w = 0; w < st->writes; w++)
	{
		unsigned source = st->write[w].source;
		if (st->write[w].slot >= destinations ||
			((source == PORT_PLAN_AB || source == PORT_PLAN_AB_BLUE) && !st->need_ab) ||
			((source == PORT_PLAN_CD || source == PORT_PLAN_CD_BLUE) && !st->need_cd) ||
			(source == PORT_PLAN_SUM && !st->need_sum))
			return 0;
	}
	for (w = 0; w < 4; w++)
		for (part = 0; part < 4; part++)
			if (!st->known[w] && st->span[w][part].slot >= PORT_PLAN_SLOTS)
				return 0;
	return 1;
}

/* Return 1 if the final combiner can read its alpha component and every unknown input. */
static inline __attribute__((always_inline)) int port_code_final_inputs_valid(struct port_pixel_plan const *plan)
{
	int input;
	if (plan->g_slot >= PORT_PLAN_SLOTS || plan->g_lane > 3)
		return 0;
	for (input = 0; input < 6; input++)
		if (!plan->final_known[input] && plan->final[input].kind == PORT_PLAN_FINAL_SLOT &&
			plan->final[input].slot >= PORT_PLAN_SLOTS)
			return 0;
	return 1;
}

/* Return the plan's pool index, or PORT_PLAN_POOL for the separate
   plan used by a draw outside the queue. */
size_t port_plan_place(struct port_pixel_plan const *plan);
/* Return the start of the plan's code region, or NULL if allocation fails. */
unsigned char *port_code_region(struct port_pixel_plan const *plan);

#endif
