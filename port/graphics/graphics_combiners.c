/* port/graphics/graphics_combiners.c: a draw's colour program (the console's
   register combiners) made ready to run on several pixels at once: as the
   processor's own code on a PC, or as a list of steps for a short loop.

   There are two makers. The first writes the plan's stages one after the other
   for four pixels, for a processor without SSE4.1. The second puts the whole
   program down as sums, products and bounds first and leaves out what no pixel
   needs, for eight pixels; a program it made is kept, and found again for the
   next draw that asks for the same. A draw that neither takes goes through the
   combiners in C (port_span_combine in graphics_plan.c). */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics.h"
#include "graphics_plan.h"

/* ---- the plan's combiners as machine code ----

   port_span_combine reads each stage's description at every span: each
   input part's slot, part, clamp and sign, which products, sums and
   writes the stage has, each a test. A draw's description does not
   change while it is drawn, so port_plan_code_of writes, once a draw,
   the host's own instructions for port_span_combine's steps with every
   one of those decided: straight-line code that does only the
   arithmetic. Each step is the same operation on the same values in the
   same order as port_span_combine's (the packed SSE operations a vector
   expression compiles to: multiply, add, subtract, exclusive or for the
   sign, and port_vclamp's two choices, which are exactly the packed
   minimum with the bound first and then the packed maximum with the
   bound first, the not-a-number and zero cases included), so the parts
   it gives are the same bits.

   The code works on the span's registers (b->s) and keeps its working
   values right after them (b->span_work), both from the one address it
   is given; it reads the stage's numbers (factors, addends, scales,
   known values) where the plan keeps them, at their own addresses (the
   plan is one static object). Only on a 32-bit x86 host. Elsewhere, where
   the host gives no memory to run, and for a draw whose stages choose by
   R0's alpha (the multiplexer) when the plan does not round to the nearest
   (its lrintf then rounds through the x87 unit's mode), the span runs
   port_span_combine.

   The code for a draw goes into its plan's own region of one mapping, so a
   region is written again only when its plan is given to another draw
   (each draw's bands have all finished before that: port_pixel_plan_end).

   HALO2_PORT_PIXEL_CODE: unset or 1, the code runs; 0, never (every span
   through port_span_combine); check, each span runs both, from the same
   registers, takes port_span_combine's parts and counts the spans whose
   parts differ (a line on the error output at a difference and every
   500 draws, like the plan's check). */

int port_pixel_code_mode(void)
{
	static int mode = -1;
	if (mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_CODE");
		int got = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "check") == 0 ? 2 : 1;
		if (got == 2)
			port_at_end(port_plan_last_report, &port_plan_last_told);
		mode = got;
	}
	return mode;
}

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
/* a region for each plan, its own (the pool's plans in order, then the one
   plan of a draw drawn at once): a plan's code is written only when the
   plan is begun, after the draw that had it before is done
   (port_pixel_plan_end), so no thread is in it; and two plans begun at the
   same time on two threads (queued draws are set up ahead, on the drawing
   threads) write two regions. */
#define PORT_CODE_REGIONS (PORT_PLAN_POOL + 1)

#if PORT_CODE_HOST

/* the numbers the code reads that are no stage's: each in every lane */
static port_vec const port_code_zero = { 0.0f, 0.0f, 0.0f, 0.0f };
static port_vec const port_code_one = { 1.0f, 1.0f, 1.0f, 1.0f };
static port_vec const port_code_minus_one = { -1.0f, -1.0f, -1.0f, -1.0f };
static port_ivec const port_code_sign = { (int)0x80000000u, (int)0x80000000u, (int)0x80000000u, (int)0x80000000u };
static port_vec const port_code_255 = { 255.0f, 255.0f, 255.0f, 255.0f };
static port_vec const port_code_2_23 = { 8388608.0f, 8388608.0f, 8388608.0f, 8388608.0f };
static port_ivec const port_code_bit_msb = { 0x80, 0x80, 0x80, 0x80 };
static port_ivec const port_code_bit_lsb = { 1, 1, 1, 1 };
static port_ivec const port_code_int_zero = { 0, 0, 0, 0 };

/* the packed operations (the second byte after 0x0f) */
enum
{
	PORT_CODE_LOAD = 0x28, PORT_CODE_STORE = 0x29, PORT_CODE_ADD = 0x58, PORT_CODE_MUL = 0x59, PORT_CODE_SUB = 0x5c,
	PORT_CODE_MIN = 0x5d, PORT_CODE_MAX = 0x5f, PORT_CODE_XOR = 0x57, PORT_CODE_AND = 0x54, PORT_CODE_AND_NOT = 0x55,
	PORT_CODE_OR = 0x56,
	/* with a prefix byte (the second byte below; 0 for none): the
	   truncating conversion to whole numbers (f3), and the whole numbers'
	   and and equality (66) */
	PORT_CODE_TRUNCATE = 0xf35b, PORT_CODE_INT_AND = 0x66db, PORT_CODE_INT_EQUAL = 0x6676
};

/* where a value is: at an address of its own (a constant, a number of
   the plan's), or at an offset from the span's registers (a register's
   part, a working value) */
struct port_code_place
{
	void const *address;
	long offset;
};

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

static void port_code_word(struct port_code *c, uint32_t value)
{
	port_code_byte(c, value & 0xff);
	port_code_byte(c, (value >> 8) & 0xff);
	port_code_byte(c, (value >> 16) & 0xff);
	port_code_byte(c, (value >> 24) & 0xff);
}

/* operation xmm, place (a store: place, xmm). An address of its own is
   given whole (mod 00, r/m 101); an offset is from eax (mod 10, r/m 000) */
static void port_code_op(struct port_code *c, unsigned op, unsigned xmm, struct port_code_place place)
{
	if (op > 0xff)
		port_code_byte(c, op >> 8);
	port_code_byte(c, 0x0f);
	port_code_byte(c, op & 0xff);
	if (place.address)
	{
		port_code_byte(c, 0x05 | (xmm << 3));
		port_code_word(c, (uint32_t)(uintptr_t)place.address);
	}
	else
	{
		port_code_byte(c, 0x80 | (xmm << 3));
		port_code_word(c, (uint32_t)place.offset);
	}
}

/* operation xmm, from (two registers) */
static void port_code_ops(struct port_code *c, unsigned op, unsigned xmm, unsigned from)
{
	if (op > 0xff)
		port_code_byte(c, op >> 8);
	port_code_byte(c, 0x0f);
	port_code_byte(c, op & 0xff);
	port_code_byte(c, 0xc0 | (xmm << 3) | from);
}

static struct port_code_place port_code_at(void const *address)
{
	struct port_code_place place;
	place.address = address;
	place.offset = 0;
	return place;
}

/* a slot's part of the span's registers, and a working value */
static struct port_code_place port_code_slot(unsigned slot, unsigned part)
{
	struct port_code_place place;
	place.address = NULL;
	place.offset = (long)((slot * 4 + part) * sizeof(port_vec));
	return place;
}

static struct port_code_place port_code_work(unsigned index)
{
	struct port_code_place place;
	place.address = NULL;
	place.offset = (long)(offsetof(struct port_plan_band, span_work) - offsetof(struct port_plan_band, s) +
		index * sizeof(port_vec));
	return place;
}

/* port_vclamp(xmm, low, high), through spare: high < v ? high : v is the
   packed minimum with high first; low > kept ? low : kept the packed
   maximum with low first (each takes its second operand on a not-a-number
   or two equal values, as the choice does) */
static void port_code_clamp(struct port_code *c, unsigned xmm, unsigned spare, void const *low, void const *high)
{
	port_code_op(c, PORT_CODE_LOAD, spare, port_code_at(high));
	port_code_ops(c, PORT_CODE_MIN, spare, xmm);
	port_code_op(c, PORT_CODE_LOAD, xmm, port_code_at(low));
	port_code_ops(c, PORT_CODE_MAX, xmm, spare);
}

/* 1 - xmm, through spare (the result back in xmm) */
static void port_code_invert(struct port_code *c, unsigned xmm, unsigned spare)
{
	port_code_op(c, PORT_CODE_LOAD, spare, port_code_at(&port_code_one));
	port_code_ops(c, PORT_CODE_SUB, spare, xmm);
	port_code_ops(c, PORT_CODE_LOAD, xmm, spare);
}

/* port_span_input's part into xmm (spare: a register it may use) */
static void port_code_input(struct port_code *c, struct port_plan_stage const *st, int k, int part, unsigned xmm,
	unsigned spare)
{
	struct port_span_part sp;
	if (st->known[k])
	{
		port_code_op(c, PORT_CODE_LOAD, xmm, port_code_at(&st->span_known[k][part]));
		return;
	}
	sp = st->span[k][part];
	port_code_op(c, PORT_CODE_LOAD, xmm, port_code_slot(sp.slot, sp.part));
	if (sp.clamp)
		port_code_clamp(c, xmm, spare, &port_code_zero, &port_code_one);
	if (sp.negate)
		port_code_op(c, PORT_CODE_XOR, xmm, port_code_at(&port_code_sign));
	port_code_op(c, PORT_CODE_MUL, xmm, port_code_at(&st->span_factor[k][part]));
	port_code_op(c, PORT_CODE_ADD, xmm, port_code_at(&st->span_bias[k][part]));
}

/* port_span_input twice and port_span_product, into the working values
   from first on (four parts) */
static void port_code_product(struct port_code *c, struct port_plan_stage const *st, int k, int dot, unsigned first)
{
	int part;
	for (part = 0; part < 4; part++)
	{
		port_code_input(c, st, k, part, 0, 1);
		port_code_input(c, st, k + 1, part, 2, 3);
		port_code_ops(c, PORT_CODE_MUL, 0, 2);
		port_code_ops(c, PORT_CODE_LOAD, 4 + part, 0);
	}
	if (dot)
	{
		/* (red + green) + blue, in the three colour parts */
		port_code_ops(c, PORT_CODE_ADD, 4, 5);
		port_code_ops(c, PORT_CODE_ADD, 4, 6);
		port_code_ops(c, PORT_CODE_LOAD, 5, 4);
		port_code_ops(c, PORT_CODE_LOAD, 6, 4);
	}
	for (part = 0; part < 4; part++)
		port_code_op(c, PORT_CODE_STORE, 4 + part, port_code_work(first + part));
}

/* the outputs' scale on a working value's four parts:
   clamp((value - scale_bias) * scale_factor, -1, 1) */
static void port_code_scale(struct port_code *c, struct port_plan_stage const *st, unsigned first)
{
	int part;
	for (part = 0; part < 4; part++)
	{
		port_code_op(c, PORT_CODE_LOAD, 0, port_code_work(first + part));
		port_code_op(c, PORT_CODE_SUB, 0, port_code_at(&st->span_scale_bias[part]));
		port_code_op(c, PORT_CODE_MUL, 0, port_code_at(&st->span_scale_factor[part]));
		port_code_clamp(c, 0, 1, &port_code_minus_one, &port_code_one);
		port_code_op(c, PORT_CODE_STORE, 0, port_code_work(first + part));
	}
}

/* port_span_stage_run's steps; 0 for a stage the code leaves to
   port_span_combine */
static int port_code_stage(struct port_code *c, struct port_pixel_plan const *plan, struct port_plan_stage const *st)
{
	enum { AB = 0, CD = 4, SUM = 8 };
	int part, w;
	if (st->need_sum && (!st->need_ab || !st->need_cd || (st->muxes && !plan->nearest)))
		return 0;
	for (w = 0; w < st->writes; w++)
	{
		unsigned source = st->write[w].source;
		if (st->write[w].slot >= PORT_PLAN_SLOTS)
			return 0;
		if (((source == PORT_PLAN_AB || source == PORT_PLAN_AB_BLUE) && !st->need_ab) ||
			((source == PORT_PLAN_CD || source == PORT_PLAN_CD_BLUE) && !st->need_cd) ||
			(source == PORT_PLAN_SUM && !st->need_sum))
			return 0;
	}
	for (w = 0; w < 4; w++)
		for (part = 0; part < 4; part++)
			if (!st->known[w] && st->span[w][part].slot >= PORT_PLAN_SLOTS)
				return 0;
	if (st->need_ab)
	{
		if (st->ab_known)
			for (part = 0; part < 4; part++)
			{
				port_code_op(c, PORT_CODE_LOAD, 0, port_code_at(&st->span_ab[part]));
				port_code_op(c, PORT_CODE_STORE, 0, port_code_work(AB + part));
			}
		else
			port_code_product(c, st, 0, st->ab_dot, AB);
	}
	if (st->need_cd)
	{
		if (st->cd_known)
			for (part = 0; part < 4; part++)
			{
				port_code_op(c, PORT_CODE_LOAD, 0, port_code_at(&st->span_cd[part]));
				port_code_op(c, PORT_CODE_STORE, 0, port_code_work(CD + part));
			}
		else
			port_code_product(c, st, 2, st->cd_dot, CD);
	}
	if (st->need_sum)
	{
		for (part = 0; part < 4; part++)
		{
			port_code_op(c, PORT_CODE_LOAD, 0, port_code_work(AB + part));
			port_code_op(c, PORT_CODE_ADD, 0, port_code_work(CD + part));
			port_code_op(c, PORT_CODE_STORE, 0, port_code_work(SUM + part));
		}
		if (st->muxes)
		{
			/* each pixel's R0 alpha chooses (port_span_stage_run's
			   steps, with the plan rounding to the nearest: the clamped
			   alpha times 255, added to 2^23 and taken off again, then
			   truncated, the same whole number; a not-a-number truncates
			   to 0x80000000 both ways). xmm0 is all ones where the bit is
			   clear (AB kept) and 0 where it is set (CD) */
			port_code_op(c, PORT_CODE_LOAD, 0, port_code_slot(PORT_REG_R0, 3));
			port_code_clamp(c, 0, 1, &port_code_zero, &port_code_one);
			port_code_op(c, PORT_CODE_MUL, 0, port_code_at(&port_code_255));
			port_code_op(c, PORT_CODE_ADD, 0, port_code_at(&port_code_2_23));
			port_code_op(c, PORT_CODE_SUB, 0, port_code_at(&port_code_2_23));
			port_code_ops(c, PORT_CODE_TRUNCATE, 0, 0);
			port_code_op(c, PORT_CODE_INT_AND, 0, port_code_at(plan->mux_msb ? &port_code_bit_msb : &port_code_bit_lsb));
			port_code_op(c, PORT_CODE_INT_EQUAL, 0, port_code_at(&port_code_int_zero));
			for (part = 0; part < 4; part++)
			{
				if (!st->mux[part])
					continue;
				port_code_ops(c, PORT_CODE_LOAD, 1, 0);
				port_code_op(c, PORT_CODE_AND, 1, port_code_work(AB + part));
				port_code_ops(c, PORT_CODE_LOAD, 2, 0);
				port_code_op(c, PORT_CODE_AND_NOT, 2, port_code_work(CD + part));
				port_code_ops(c, PORT_CODE_OR, 1, 2);
				port_code_op(c, PORT_CODE_STORE, 1, port_code_work(SUM + part));
			}
		}
		port_code_scale(c, st, SUM);
	}
	if (st->need_ab && st->keep_ab)
		port_code_scale(c, st, AB);
	if (st->need_cd && st->keep_cd)
		port_code_scale(c, st, CD);
	for (w = 0; w < st->writes; w++)
	{
		struct port_plan_write const *write = &st->write[w];
		for (part = 0; part < 4; part++)
		{
			unsigned from;
			if (!write->lanes[part])
				continue;
			switch (write->source)
			{
			case PORT_PLAN_AB: from = AB + part; break;
			case PORT_PLAN_CD: from = CD + part; break;
			case PORT_PLAN_SUM: from = SUM + part; break;
			case PORT_PLAN_AB_BLUE: from = AB + 2; break;
			default: from = CD + 2; break;
			}
			port_code_op(c, PORT_CODE_LOAD, 0, port_code_work(from));
			port_code_op(c, PORT_CODE_STORE, 0, port_code_slot(write->slot, part));
		}
	}
	return 1;
}

/* port_span_final_input's part into xmm (spare: a register it may use;
   sum and ef: where V1 + R0 and E times F are) */
static void port_code_final_input(struct port_code *c, struct port_pixel_plan const *plan, int k, int part,
	struct port_code_place sum, struct port_code_place ef, unsigned xmm, unsigned spare)
{
	struct port_plan_final_input in = plan->final[k];
	if (plan->final_known[k])
	{
		port_code_op(c, PORT_CODE_LOAD, xmm, port_code_at(&plan->span_final[k][part]));
		return;
	}
	switch (in.kind)
	{
	case PORT_PLAN_FINAL_SUM: port_code_op(c, PORT_CODE_LOAD, xmm, sum); break;
	case PORT_PLAN_FINAL_EF: port_code_op(c, PORT_CODE_LOAD, xmm, ef); break;
	case PORT_PLAN_FINAL_ZERO: port_code_op(c, PORT_CODE_LOAD, xmm, port_code_at(&port_code_zero)); break;
	default: port_code_op(c, PORT_CODE_LOAD, xmm, port_code_slot(in.slot, in.alpha ? 3 : (unsigned)part)); break;
	}
	port_code_clamp(c, xmm, spare, &port_code_zero, &port_code_one);
	if (in.invert)
		port_code_invert(c, xmm, spare);
}

/* port_span_combine's final combiner, its parts into the working values
   12 to 15 */
static int port_code_final(struct port_code *c, struct port_pixel_plan const *plan)
{
	enum { SUM = 0, EF = 1, OUT = 12 };
	int part;
	if (plan->g_slot >= PORT_PLAN_SLOTS || plan->g_lane > 3)
		return 0;
	for (part = 0; part < 6; part++)
		if (!plan->final_known[part] && plan->final[part].kind == PORT_PLAN_FINAL_SLOT &&
			plan->final[part].slot >= PORT_PLAN_SLOTS)
			return 0;
	for (part = 0; part < 3; part++)
	{
		struct port_code_place zero = port_code_at(&port_code_zero), sum = zero, ef = zero;
		if (plan->needs_ef)
		{
			port_code_final_input(c, plan, 0, part, zero, zero, 0, 1);
			port_code_final_input(c, plan, 1, part, zero, zero, 2, 3);
			port_code_ops(c, PORT_CODE_MUL, 0, 2);
			ef = port_code_work(EF);
			port_code_op(c, PORT_CODE_STORE, 0, ef);
		}
		if (plan->needs_sum)
		{
			port_code_op(c, PORT_CODE_LOAD, 0, port_code_slot(PORT_REG_V1, part));
			port_code_clamp(c, 0, 1, &port_code_zero, &port_code_one);
			port_code_op(c, PORT_CODE_LOAD, 2, port_code_slot(PORT_REG_R0, part));
			port_code_clamp(c, 2, 3, &port_code_zero, &port_code_one);
			if (plan->v1_invert)
				port_code_invert(c, 0, 1);
			if (plan->r0_invert)
				port_code_invert(c, 2, 3);
			port_code_ops(c, PORT_CODE_ADD, 0, 2);
			if (plan->sum_clamp)
				port_code_clamp(c, 0, 1, &port_code_zero, &port_code_one);
			sum = port_code_work(SUM);
			port_code_op(c, PORT_CODE_STORE, 0, sum);
		}
		/* d in xmm6, then a, b and c in xmm0, xmm2 and xmm4; each sum and
		   product with its operands in the order the C build (clang -O1)
		   gives them, d + (b * a + (1 - a) * c) and d + abc, since when
		   both operands are NaNs the first one's sign and payload are
		   the result's */
		port_code_final_input(c, plan, 5, part, sum, ef, 6, 7);
		if (plan->abc_known)
		{
			port_code_op(c, PORT_CODE_LOAD, 0, port_code_at(&plan->span_abc[part]));
			port_code_ops(c, PORT_CODE_ADD, 6, 0);
		}
		else
		{
			port_code_final_input(c, plan, 2, part, sum, ef, 0, 1);
			port_code_final_input(c, plan, 3, part, sum, ef, 2, 3);
			port_code_final_input(c, plan, 4, part, sum, ef, 4, 5);
			port_code_op(c, PORT_CODE_LOAD, 1, port_code_at(&port_code_one));
			port_code_ops(c, PORT_CODE_SUB, 1, 0);
			port_code_ops(c, PORT_CODE_MUL, 1, 4);
			port_code_ops(c, PORT_CODE_MUL, 2, 0);
			port_code_ops(c, PORT_CODE_ADD, 2, 1);
			port_code_ops(c, PORT_CODE_ADD, 6, 2);
		}
		port_code_clamp(c, 6, 7, &port_code_zero, &port_code_one);
		port_code_op(c, PORT_CODE_STORE, 6, port_code_work(OUT + part));
	}
	port_code_op(c, PORT_CODE_LOAD, 0, port_code_slot(plan->g_slot, plan->g_lane));
	port_code_clamp(c, 0, 1, &port_code_zero, &port_code_one);
	if (plan->g_invert)
		port_code_invert(c, 0, 1);
	port_code_clamp(c, 0, 1, &port_code_zero, &port_code_one);
	port_code_op(c, PORT_CODE_STORE, 0, port_code_work(OUT + 3));
	return 1;
}

#endif

/* a plan's place: its own in the pool, or the one after them */
static size_t port_plan_place(struct port_pixel_plan const *plan)
{
	return plan >= port_plan_pool && plan < port_plan_pool + PORT_PLAN_POOL ? (size_t)(plan - port_plan_pool) :
		PORT_PLAN_POOL;
}

#if PORT_CODE_HOST
/* the plan's own region (above), or NULL when the host gives no memory */
static unsigned char *port_code_region(struct port_pixel_plan const *plan)
{
	static unsigned char *memory;
	static int failed;
	unsigned char *mapping = __atomic_load_n(&memory, __ATOMIC_ACQUIRE);
	if (failed)
		return NULL;
	if (!mapping)
	{
		/* the block's name in the process's map tells a profile this
		   code from the host device's (port/speed) */
		void *mapped = port_host_code_memory((size_t)PORT_CODE_REGION_BYTES * PORT_CODE_REGIONS, "port pixel code");
		if (!mapped)
		{
			failed = 1;
			return NULL;
		}
		/* two threads may come here at once: the first block put in place is
		   everyone's, the other goes back */
		if (__atomic_compare_exchange_n(&memory, &mapping, (unsigned char *)mapped, 0, __ATOMIC_ACQ_REL,
				__ATOMIC_ACQUIRE))
			mapping = (unsigned char *)mapped;
		else
			port_host_code_memory_free(mapped);
	}
	return mapping + port_plan_place(plan) * PORT_CODE_REGION_BYTES;
}
#endif

/* the draw's code (plan->code), or none */
void port_plan_code_of(struct port_pixel_plan *plan)
{
	plan->code = NULL;
	plan->code_check = 0;
#if PORT_CODE_HOST
	{
		struct port_code c;
		unsigned char *start;
		DWORD i;
		int mode = port_pixel_code_mode(), ok = 1;
		if (!mode || !plan->spans)
			return;
		start = port_code_region(plan);
		if (!start)
			return;
		c.at = start;
		c.end = c.at + PORT_CODE_FOUR_BYTES;
		c.failed = 0;
		/* mov eax, [esp + 4]: the span's registers */
		port_code_byte(&c, 0x8b);
		port_code_byte(&c, 0x44);
		port_code_byte(&c, 0x24);
		port_code_byte(&c, 0x04);
		for (i = 0; ok && i < plan->count; i++)
			ok = port_code_stage(&c, plan, &plan->stages[i]);
		ok = ok && port_code_final(&c, plan);
		port_code_byte(&c, 0xc3);
		/* (the counts added as one step each, since plans are begun on
		   several threads) */
		if (!ok || c.failed)
		{
			__atomic_add_fetch(&port_code_refused_all, 1, __ATOMIC_RELAXED);
			return;
		}
		plan->code = (void (*)(port_vec (*)[4]))(void *)start;
		plan->code_check = mode == 2;
		__atomic_add_fetch(&port_code_draws_all, 1, __ATOMIC_RELAXED);
	}
#endif
}

/* ---- the draw's program for eight pixels ----

   The combiners for four pixels are taken one after the other, each part
   loaded, worked on and stored again. For eight pixels the draw's program
   is first put down as values, each a sum, a product or a bound of two
   others (port_mix_...). From those comes the processor's own code
   (port_mix_write), or, where the host runs none or none is asked for, a
   list of the same steps that a short loop goes through
   (port_mix_list, and PORT_W(steps) in graphics_pixel_lanes.h). A phone
   takes the list; it costs about a sixth of the combiners.

   - a value two parts or two stages ask for is worked out once, and one
     nothing reads (a stage's alpha no later stage takes) never;
   - each value carries the range its steps leave it in, so a bound it
     cannot pass is left out: a texture's parts, the two colours and the
     fog are 0 to 1 as they come, a product of such stays there, and
     every stage's result was bounded when it was made. (A value that is
     not a number passes through a bound as it does through none.)
   - a product with 1 and a sum with 0 are left out, a step on two known
     numbers is taken here once, and a sign is carried to the next sum,
     which becomes a difference;
   - in code the values stay in the eight registers as long as they are
     read soon; one that must give way is kept beside the span's registers,
     where the list keeps them all.

   Each step left out gives back the bits it was given, but for the sign
   of a zero, and the sign and payload of a value that is not a number:
   no later step (sums, products, bounds, the alpha's test, the blend, the
   conversion to a byte) tells either apart. A product with 0 is kept,
   since the other factor may be infinite or no number.

   Which parts of each texture's register the program reads is left in the
   texture's PARTS, so the reads weigh no others. */

enum
{
	PORT_MIX_NUMBER, PORT_MIX_INPUT, PORT_MIX_ADD, PORT_MIX_SUB, PORT_MIX_MUL, PORT_MIX_LEAST, PORT_MIX_MOST,
	PORT_MIX_BIT, PORT_MIX_PICK
};

#define PORT_MIX_VALUES 700
#define PORT_MIX_TABLE 1024
#define PORT_MIX_NEVER 0x7fffffff
#define PORT_MIX_NUMBERS 60

/* one value: how it is made from others (their places in the list; a
   bound's first is the bound), its range, and while the code is written
   the register it is in (-1: none), its place in memory (-1: none; a
   number's in the region's numbers, an input's among the span's
   registers, another's among the kept ones) and the step that reads it
   next */
struct port_mix_value
{
	unsigned char op, need, seen;
	signed char held;
	short a, b, c, home;
	float number, low, high;
	int next;
};

struct port_mix_step
{
	short value, part;     /* the value to make, or (part 0 to 3) the colour's part to store */
	int after[3];          /* the step that reads each operand after this one */
};

struct port_mix
{
	struct port_mix_value v[PORT_MIX_VALUES];
	short table[PORT_MIX_TABLE];
	struct port_mix_step steps[PORT_MIX_VALUES + 4];
	int count, step_count, failed;
	unsigned long long kept;                 /* a bit a kept value's place that is taken */
#if PORT_CODE_HOST
	/* the writer's of machine code */
	struct port_code code;
	int now, numbers;
	int twice;                               /* the code is for four lanes, in SSE4.1's steps, and runs twice */
	short in[8];                             /* the value in each register, -1 none */
	float (*pool)[PORT_WIDE_MOST_LANES];     /* the region's numbers, each in eight lanes */
#endif
};

/* a value given as twice its place in the list, plus 1 when it is taken
   with its sign turned (never a number: that is turned itself) */
static int port_mix_value_of(struct port_mix *m, int op, int a, int b, int c, float number, float low, float high)
{
	struct port_mix_value *v;
	uint32_t bits;
	unsigned at;
	memcpy(&bits, &number, sizeof(bits));
	at = (((unsigned)a * 131u + (unsigned)b) * 31u + (unsigned)c * 7u + (unsigned)op + (bits >> 13) + bits) %
		PORT_MIX_TABLE;
	for (; m->table[at]; at = (at + 1) % PORT_MIX_TABLE)
	{
		v = &m->v[m->table[at] - 1];
		if (v->op == op && v->a == a && v->b == b && v->c == c && memcmp(&v->number, &number, sizeof(number)) == 0)
			return 2 * (m->table[at] - 1);
	}
	if (m->count == PORT_MIX_VALUES)
	{
		m->failed = 1;
		return 0;
	}
	v = &m->v[m->count];
	v->op = (unsigned char)op;
	v->a = (short)a;
	v->b = (short)b;
	v->c = (short)c;
	v->number = number;
	v->low = low;
	v->high = high;
	v->seen = 0;
	v->held = -1;
	v->home = -1;
	v->next = PORT_MIX_NEVER;
	v->need = 0;
	if (op >= PORT_MIX_ADD)
	{
		unsigned x = m->v[a].need, y = m->v[b].need;
		v->need = (unsigned char)(x == y ? x + 1 : x > y ? x : y);
	}
	m->table[at] = (short)++m->count;
	return 2 * (m->count - 1);
}

static int port_mix_number(struct port_mix *m, float number)
{
	if (number == 0.0f)
		number = 0.0f;   /* (never -0) */
	return port_mix_value_of(m, PORT_MIX_NUMBER, 0, 0, 0, number, number, number);
}

static int port_mix_turned(struct port_mix *m, int x)
{
	return m->v[x >> 1].op == PORT_MIX_NUMBER ? port_mix_number(m, -m->v[x >> 1].number) : x ^ 1;
}

/* the value with its sign in it */
static int port_mix_whole(struct port_mix *m, int x)
{
	struct port_mix_value const *v = &m->v[x >> 1];
	if (!(x & 1))
		return x;
	if (v->op == PORT_MIX_SUB)
		return port_mix_value_of(m, PORT_MIX_SUB, v->b, v->a, 0, 0.0f, -v->high, -v->low);
	if (v->op == PORT_MIX_ADD && m->v[v->b].op == PORT_MIX_NUMBER)
		return port_mix_value_of(m, PORT_MIX_SUB, port_mix_number(m, -m->v[v->b].number) >> 1, v->a, 0, 0.0f, -v->high,
			-v->low);
	return port_mix_value_of(m, PORT_MIX_SUB, 0, x >> 1, 0, 0.0f, -v->high, -v->low);
}

static int port_mix_add(struct port_mix *m, int x, int y)
{
	struct port_mix_value const *a, *b;
	if (m->v[x >> 1].op == PORT_MIX_NUMBER || (m->v[y >> 1].op != PORT_MIX_NUMBER && (x >> 1) > (y >> 1)))
	{
		int t = x;
		x = y;
		y = t;
	}
	a = &m->v[x >> 1];
	b = &m->v[y >> 1];
	if (b->op == PORT_MIX_NUMBER)
	{
		float n = b->number;
		if (a->op == PORT_MIX_NUMBER)
			return port_mix_number(m, a->number + n);
		if (n == 0.0f)
			return x;
		if (x & 1)
			n = -n;
		return port_mix_value_of(m, PORT_MIX_ADD, x >> 1, port_mix_number(m, n) >> 1, 0, 0.0f, a->low + n, a->high + n) |
			(x & 1);
	}
	if ((x ^ y) & 1)
	{
		if (x & 1)
		{
			struct port_mix_value const *t = a;
			int k = x;
			a = b;
			b = t;
			x = y;
			y = k;
		}
		return port_mix_value_of(m, PORT_MIX_SUB, x >> 1, y >> 1, 0, 0.0f, a->low - b->high, a->high - b->low);
	}
	return port_mix_value_of(m, PORT_MIX_ADD, x >> 1, y >> 1, 0, 0.0f, a->low + b->low, a->high + b->high) | (x & 1);
}

static int port_mix_multiply(struct port_mix *m, int x, int y)
{
	struct port_mix_value const *a, *b;
	float p[4], low, high;
	int k, turn;
	if (m->v[x >> 1].op == PORT_MIX_NUMBER || (m->v[y >> 1].op != PORT_MIX_NUMBER && (x >> 1) > (y >> 1)))
	{
		int t = x;
		x = y;
		y = t;
	}
	a = &m->v[x >> 1];
	b = &m->v[y >> 1];
	turn = (x ^ y) & 1;
	if (b->op == PORT_MIX_NUMBER)
	{
		if (a->op == PORT_MIX_NUMBER)
			return port_mix_number(m, a->number * b->number);
		if (b->number < 0.0f)
		{
			turn ^= 1;
			y = port_mix_number(m, -b->number);
			b = &m->v[y >> 1];
		}
		if (b->number == 1.0f)
			return (x & ~1) | turn;
	}
	p[0] = a->low * b->low;
	p[1] = a->low * b->high;
	p[2] = a->high * b->low;
	p[3] = a->high * b->high;
	low = high = p[0];
	for (k = 1; k < 4; k++)
	{
		low = p[k] < low ? p[k] : low;
		high = p[k] > high ? p[k] : high;
	}
	return port_mix_value_of(m, PORT_MIX_MUL, x >> 1, y >> 1, 0, 0.0f, low, high) | turn;
}

/* port_vclamp(x, low, high): the high bound, then the low one */
static int port_mix_clamp(struct port_mix *m, int x, float low, float high)
{
	struct port_mix_value const *v;
	x = port_mix_whole(m, x);
	v = &m->v[x >> 1];
	if (v->op == PORT_MIX_NUMBER)
	{
		float n = v->number;
		n = high < n ? high : n;
		return port_mix_number(m, low > n ? low : n);
	}
	if (v->high > high)
	{
		x = port_mix_value_of(m, PORT_MIX_LEAST, port_mix_number(m, high) >> 1, x >> 1, 0, 0.0f,
			v->low < high ? v->low : high, high);
		v = &m->v[x >> 1];
	}
	if (v->low < low)
		x = port_mix_value_of(m, PORT_MIX_MOST, port_mix_number(m, low) >> 1, x >> 1, 0, 0.0f, low,
			v->high > low ? v->high : low);
	return x;
}

/* 1 - x */
static int port_mix_rest(struct port_mix *m, int x)
{
	return port_mix_add(m, port_mix_turned(m, x), port_mix_number(m, 1.0f));
}

/* the draw's program while it is put down: the values in the span's
   sixteen registers */
struct port_mix_program
{
	struct port_mix *m;
	struct port_pixel_plan const *plan;
	int s[16][4];
};

static int port_mix_slot(struct port_mix_program *p, unsigned slot, unsigned part)
{
	return slot < 16 ? p->s[slot][part] : port_mix_number(p->m, p->plan->constants[slot][part]);
}

/* port_span_input's part */
static int port_mix_input(struct port_mix_program *p, struct port_plan_stage const *st, int k, int part)
{
	struct port_mix *m = p->m;
	struct port_span_part sp;
	int x;
	if (st->known[k])
		return port_mix_number(m, st->span_known[k][part][0]);
	sp = st->span[k][part];
	x = port_mix_slot(p, sp.slot, sp.part);
	if (sp.clamp)
		x = port_mix_clamp(m, x, 0.0f, 1.0f);
	if (sp.negate)
		x = port_mix_turned(m, x);
	x = port_mix_multiply(m, x, port_mix_number(m, st->span_factor[k][part][0]));
	return port_mix_add(m, x, port_mix_number(m, st->span_bias[k][part][0]));
}

/* port_span_input twice and port_span_product */
static void port_mix_product(struct port_mix_program *p, struct port_plan_stage const *st, int k, int dot, int out[4])
{
	int part;
	for (part = 0; part < 4; part++)
		out[part] = port_mix_multiply(p->m, port_mix_input(p, st, k, part), port_mix_input(p, st, k + 1, part));
	if (dot)
		out[0] = out[1] = out[2] = port_mix_add(p->m, port_mix_add(p->m, out[0], out[1]), out[2]);
}

static int port_mix_scale(struct port_mix *m, struct port_plan_stage const *st, int part, int x)
{
	x = port_mix_add(m, x, port_mix_number(m, -st->span_scale_bias[part][0]));
	x = port_mix_multiply(m, x, port_mix_number(m, st->span_scale_factor[part][0]));
	return port_mix_clamp(m, x, -1.0f, 1.0f);
}

/* port_span_stage_run's steps; 0 for a stage left to port_span_combine
   (port_code_stage's rule) */
static int port_mix_stage(struct port_mix_program *p, struct port_plan_stage const *st)
{
	struct port_mix *m = p->m;
	int ab[4] = { 0 }, cd[4] = { 0 }, sum[4] = { 0 }, part, w;
	if (st->need_sum && (!st->need_ab || !st->need_cd))
		return 0;
	for (w = 0; w < st->writes; w++)
	{
		unsigned source = st->write[w].source;
		if (st->write[w].slot >= 16 ||
			((source == PORT_PLAN_AB || source == PORT_PLAN_AB_BLUE) && !st->need_ab) ||
			((source == PORT_PLAN_CD || source == PORT_PLAN_CD_BLUE) && !st->need_cd) ||
			(source == PORT_PLAN_SUM && !st->need_sum))
			return 0;
	}
	for (w = 0; w < 4; w++)
		for (part = 0; part < 4; part++)
			if (!st->known[w] && st->span[w][part].slot >= PORT_PLAN_SLOTS)
				return 0;
	if (st->need_ab)
	{
		if (st->ab_known)
			for (part = 0; part < 4; part++)
				ab[part] = port_mix_number(m, st->span_ab[part][0]);
		else
			port_mix_product(p, st, 0, st->ab_dot, ab);
	}
	if (st->need_cd)
	{
		if (st->cd_known)
			for (part = 0; part < 4; part++)
				cd[part] = port_mix_number(m, st->span_cd[part][0]);
		else
			port_mix_product(p, st, 2, st->cd_dot, cd);
	}
	if (st->need_sum)
	{
		int choose = 0;
		if (st->muxes)
		{
			/* R0's alpha as the stage found it, times 255, rounded by
			   adding 2^23 and taking it off again; then the bit that
			   chooses */
			choose = port_mix_multiply(m, port_mix_clamp(m, p->s[PORT_REG_R0][3], 0.0f, 1.0f), port_mix_number(m, 255.0f));
			choose = port_mix_add(m, choose, port_mix_number(m, 8388608.0f));
			choose = port_mix_whole(m, port_mix_add(m, choose, port_mix_number(m, -8388608.0f)));
		}
		for (part = 0; part < 4; part++)
		{
			if (!st->mux[part])
				sum[part] = port_mix_add(m, ab[part], cd[part]);
			else if (m->v[choose >> 1].op == PORT_MIX_NUMBER)
				sum[part] = ((unsigned)(int)m->v[choose >> 1].number & (p->plan->mux_msb ? 0x80 : 1)) ? cd[part] : ab[part];
			else
			{
				uint32_t bit = p->plan->mux_msb ? 0x80 : 1;
				float number;
				int mask, x = port_mix_whole(m, ab[part]), y = port_mix_whole(m, cd[part]);
				struct port_mix_value const *a = &m->v[x >> 1], *b = &m->v[y >> 1];
				memcpy(&number, &bit, sizeof(number));
				mask = port_mix_value_of(m, PORT_MIX_BIT, choose >> 1,
					port_mix_value_of(m, PORT_MIX_NUMBER, 0, 0, 0, number, number, number) >> 1, 0, 0.0f, 0.0f, 0.0f);
				sum[part] = x == y ? x : port_mix_value_of(m, PORT_MIX_PICK, mask >> 1, x >> 1, y >> 1, 0.0f,
					a->low < b->low ? a->low : b->low, a->high > b->high ? a->high : b->high);
			}
			sum[part] = port_mix_scale(m, st, part, sum[part]);
		}
	}
	for (part = 0; part < 4; part++)
	{
		if (st->need_ab && st->keep_ab)
			ab[part] = port_mix_scale(m, st, part, ab[part]);
		if (st->need_cd && st->keep_cd)
			cd[part] = port_mix_scale(m, st, part, cd[part]);
	}
	for (w = 0; w < st->writes; w++)
	{
		struct port_plan_write const *write = &st->write[w];
		for (part = 0; part < 4; part++)
		{
			if (!write->lanes[part])
				continue;
			switch (write->source)
			{
			case PORT_PLAN_AB: p->s[write->slot][part] = ab[part]; break;
			case PORT_PLAN_CD: p->s[write->slot][part] = cd[part]; break;
			case PORT_PLAN_SUM: p->s[write->slot][part] = sum[part]; break;
			case PORT_PLAN_AB_BLUE: p->s[write->slot][part] = ab[2]; break;
			default: p->s[write->slot][part] = cd[2]; break;
			}
		}
	}
	return 1;
}

/* port_span_final_input's part */
static int port_mix_final_input(struct port_mix_program *p, int k, int part, int sum, int ef)
{
	struct port_mix *m = p->m;
	struct port_plan_final_input in = p->plan->final[k];
	int x;
	if (p->plan->final_known[k])
		return port_mix_number(m, p->plan->span_final[k][part][0]);
	x = in.kind == PORT_PLAN_FINAL_SUM ? sum : in.kind == PORT_PLAN_FINAL_EF ? ef : in.kind == PORT_PLAN_FINAL_ZERO ? 0 :
		port_mix_slot(p, in.slot, in.alpha ? 3 : (unsigned)part);
	x = port_mix_clamp(m, x, 0.0f, 1.0f);
	return in.invert ? port_mix_rest(m, x) : x;
}

/* port_span_combine's final combiner */
static int port_mix_final(struct port_mix_program *p, int out[4])
{
	struct port_pixel_plan const *plan = p->plan;
	struct port_mix *m = p->m;
	int part, x;
	if (plan->g_slot >= PORT_PLAN_SLOTS || plan->g_lane > 3)
		return 0;
	for (part = 0; part < 6; part++)
		if (!plan->final_known[part] && plan->final[part].kind == PORT_PLAN_FINAL_SLOT &&
			plan->final[part].slot >= PORT_PLAN_SLOTS)
			return 0;
	for (part = 0; part < 3; part++)
	{
		int sum = 0, ef = 0;
		if (plan->needs_ef)
			ef = port_mix_multiply(m, port_mix_final_input(p, 0, part, 0, 0), port_mix_final_input(p, 1, part, 0, 0));
		if (plan->needs_sum)
		{
			int v1 = port_mix_clamp(m, p->s[PORT_REG_V1][part], 0.0f, 1.0f);
			int r0 = port_mix_clamp(m, p->s[PORT_REG_R0][part], 0.0f, 1.0f);
			if (plan->v1_invert)
				v1 = port_mix_rest(m, v1);
			if (plan->r0_invert)
				r0 = port_mix_rest(m, r0);
			sum = port_mix_add(m, v1, r0);
			if (plan->sum_clamp)
				sum = port_mix_clamp(m, sum, 0.0f, 1.0f);
		}
		x = port_mix_final_input(p, 5, part, sum, ef);
		if (plan->abc_known)
			x = port_mix_add(m, x, port_mix_number(m, plan->span_abc[part][0]));
		else
		{
			int a = port_mix_final_input(p, 2, part, sum, ef), b = port_mix_final_input(p, 3, part, sum, ef);
			int c = port_mix_final_input(p, 4, part, sum, ef);
			x = port_mix_add(m, x, port_mix_add(m, port_mix_multiply(m, a, b),
				port_mix_multiply(m, port_mix_rest(m, a), c)));
		}
		out[part] = port_mix_clamp(m, x, 0.0f, 1.0f);
	}
	x = port_mix_clamp(m, port_mix_slot(p, plan->g_slot, plan->g_lane), 0.0f, 1.0f);
	if (plan->g_invert)
		x = port_mix_rest(m, x);
	out[3] = port_mix_clamp(m, x, 0.0f, 1.0f);
	return 1;
}

/* the values an output needs, each after those it is made from, the one
   that needs more registers first */
static void port_mix_order(struct port_mix *m, int at)
{
	struct port_mix_value *v = &m->v[at];
	int first = v->a, second = v->b;
	if (v->seen || v->op < PORT_MIX_ADD)
		return;
	v->seen = 1;
	if (m->v[second].need > m->v[first].need)
	{
		first = v->b;
		second = v->a;
	}
	port_mix_order(m, first);
	port_mix_order(m, second);
	if (v->op == PORT_MIX_PICK)
		port_mix_order(m, v->c);
	m->steps[m->step_count].value = (short)at;
	m->steps[m->step_count++].part = -1;
}

/* a step's operands */
static int port_mix_operands(struct port_mix const *m, struct port_mix_step const *step, int of[3])
{
	struct port_mix_value const *v = &m->v[step->value];
	if (step->part >= 0)
	{
		of[0] = step->value;
		return 1;
	}
	of[0] = v->a;
	of[1] = v->b;
	of[2] = v->c;
	return v->op == PORT_MIX_BIT || v->op == PORT_MIX_PICK ? 3 : 2;
}

/* a place among the kept values; -1 when all are taken */
static int port_mix_keep(struct port_mix *m)
{
	int place = 0;
	while (place < PORT_WIDE_KEPT && (m->kept & (1ull << place)))
		place++;
	if (place == PORT_WIDE_KEPT)
	{
		m->failed = 1;
		return 0;
	}
	m->kept |= 1ull << place;
	return place;
}

/* what no later step reads leaves its register and its place */
static void port_mix_let_go(struct port_mix *m, struct port_mix_step const *step, int const of[3], int operands)
{
	int k;
	for (k = 0; k < operands; k++)
	{
		struct port_mix_value *o = &m->v[of[k]];
		o->next = step->after[k];
		if (o->next != PORT_MIX_NEVER)
			continue;
#if PORT_CODE_HOST
		if (o->held >= 0)
			m->in[o->held] = -1;
#endif
		o->held = -1;
		if (o->op >= PORT_MIX_ADD && o->home >= 0)
		{
			m->kept &= ~(1ull << o->home);
			o->home = -1;
		}
	}
}

/* ---- the program as a list of steps ---- */

#define PORT_MIX_DO_MOST 400

/* the list while it is written */
struct port_mix_list
{
	struct port_mix *m;
	struct port_mix_do *at, *end;
	unsigned long long lent;     /* the places of the numbers put there for one step */
};

static struct port_mix_do *port_mix_do(struct port_mix_list *list, int work)
{
	struct port_mix_do *step = list->at;
	if (step == list->end)
	{
		list->m->failed = 1;
		return step - 1;
	}
	memset(step, 0, sizeof(*step));
	step->work = (unsigned short)work;
	list->at++;
	return step;
}

/* the vector a value is in; a number is put in one of its own for this step */
static unsigned short port_mix_vector(struct port_mix_list *list, int at)
{
	struct port_mix_value const *v = &list->m->v[at];
	struct port_mix_do *step;
	int place;
	if (v->op == PORT_MIX_INPUT)
		return (unsigned short)v->home;
	if (v->op != PORT_MIX_NUMBER)
		return (unsigned short)(PORT_WIDE_REGISTERS + v->home);
	place = port_mix_keep(list->m);
	list->lent |= 1ull << place;
	step = port_mix_do(list, PORT_DO_NUMBER);
	step->number = v->number;
	return step->into = (unsigned short)(PORT_WIDE_REGISTERS + place);
}

/* whether step I's value is read by the next step alone, and that one makes a
   value by OP */
static int port_mix_leads_to(struct port_mix const *m, int i, int op)
{
	struct port_mix_step const *step = &m->steps[i], *next = step + 1;
	int of[3], operands, k, reads = 0;
	if (step->part >= 0 || i + 1 == m->step_count || next->part >= 0 || m->v[next->value].op != op ||
		m->v[step->value].next != i + 1)
		return 0;
	operands = port_mix_operands(m, next, of);
	for (k = 0; k < operands; k++)
		if (of[k] == step->value)
		{
			if (next->after[k] != PORT_MIX_NEVER)
				return 0;
			reads++;
		}
	return reads == 1;
}

/* the value of step I made; the number of steps it took (1, or 2 where
   the next one is done with it) */
static int port_mix_list_value(struct port_mix_list *list, int i)
{
	struct port_mix *m = list->m;
	struct port_mix_step const *step = &m->steps[i];
	struct port_mix_value const *v = &m->v[step->value];
	int const first_number = m->v[v->a].op == PORT_MIX_NUMBER, second_number = m->v[v->b].op == PORT_MIX_NUMBER;
	int of[3], operands = port_mix_operands(m, step, of), next_of[3], next_operands = 0, pair = 0;
	struct port_mix_do made;
	memset(&made, 0, sizeof(made));
	switch (v->op)
	{
	case PORT_MIX_ADD:
	case PORT_MIX_MUL:
		made.work = v->op == PORT_MIX_ADD ? second_number ? PORT_DO_ADD_NUMBER : PORT_DO_ADD :
			second_number ? PORT_DO_MUL_NUMBER : PORT_DO_MUL;
		made.a = port_mix_vector(list, v->a);
		if (second_number)
			made.number = m->v[v->b].number;
		else
			made.b = port_mix_vector(list, v->b);
		if (v->op == PORT_MIX_MUL && port_mix_leads_to(m, i, PORT_MIX_ADD))
		{
			struct port_mix_value const *sum = &m->v[step[1].value];
			struct port_mix_value const *more = &m->v[sum->a == step->value ? sum->b : sum->a];
			if (second_number == (more->op == PORT_MIX_NUMBER))
			{
				made.work = second_number ? PORT_DO_MUL_ADD_NUMBER : PORT_DO_MUL_ADD;
				if (second_number)
					made.second = more->number;
				else
					made.c = port_mix_vector(list, (int)(more - m->v));
				pair = 1;
			}
		}
		break;
	case PORT_MIX_SUB:
		made.work = first_number ? PORT_DO_NUMBER_SUB : PORT_DO_SUB;
		made.a = port_mix_vector(list, first_number ? v->b : v->a);
		if (first_number)
			made.number = m->v[v->a].number;
		else
			made.b = port_mix_vector(list, v->b);
		break;
	case PORT_MIX_LEAST:
	case PORT_MIX_MOST:
		/* (the bound is the first of the two) */
		made.work = v->op == PORT_MIX_LEAST ? PORT_DO_LEAST : PORT_DO_MOST;
		made.a = port_mix_vector(list, v->b);
		made.number = m->v[v->a].number;
		if (v->op == PORT_MIX_LEAST && port_mix_leads_to(m, i, PORT_MIX_MOST))
		{
			made.work = PORT_DO_BOUNDS;
			made.second = m->v[m->v[step[1].value].a].number;
			pair = 1;
		}
		break;
	case PORT_MIX_BIT:
		made.work = PORT_DO_BIT;
		made.a = port_mix_vector(list, v->a);
		made.number = m->v[v->b].number;
		break;
	default:
		made.work = PORT_DO_PICK;
		made.a = port_mix_vector(list, v->a);
		made.b = port_mix_vector(list, v->b);
		made.c = port_mix_vector(list, v->c);
		break;
	}
	/* (a step reads all it needs before it writes, so what it read last may
	   give its place to the result) */
	port_mix_let_go(m, step, of, operands);
	if (pair)
	{
		next_operands = port_mix_operands(m, step + 1, next_of);
		port_mix_let_go(m, step + 1, next_of, next_operands);
	}
	m->kept &= ~list->lent;
	m->v[step[pair].value].home = (short)port_mix_keep(m);
	made.into = (unsigned short)(PORT_WIDE_REGISTERS + m->v[step[pair].value].home);
	*port_mix_do(list, made.work) = made;
	return 1 + pair;
}

/* the steps in their order into STEPS; how many bytes, 0 when they do not fit */
static unsigned port_mix_write_list(struct port_mix *m, struct port_mix_do *steps, size_t bytes)
{
	struct port_mix_list list = { m, steps, steps + bytes / sizeof(*steps), 0 };
	int i = 0;
	while (i < m->step_count && !m->failed)
	{
		struct port_mix_step const *step = &m->steps[i];
		list.lent = 0;
		if (step->part < 0)
			i += port_mix_list_value(&list, i);
		else
		{
			unsigned short const from = port_mix_vector(&list, step->value);
			struct port_mix_do *out = port_mix_do(&list, PORT_DO_OUT);
			int const of[3] = { step->value };
			out->a = from;
			out->into = (unsigned short)step->part;
			port_mix_let_go(m, step, of, 1);
			m->kept &= ~list.lent;
			i++;
		}
	}
	port_mix_do(&list, PORT_DO_END);
	return m->failed ? 0 : (unsigned)((size_t)(list.at - steps) * sizeof(*steps));
}

/* the lists, one a plan (the pool's plans in order, then the one plan of a
   draw drawn at once), as the regions of the code are */
static struct port_mix_do port_mix_lists[PORT_PLAN_POOL + 1][PORT_MIX_DO_MOST];

#if PORT_CODE_HOST

/* ---- the program as machine code ---- */

/* an AVX operation on eight lanes: its prefix (PREFIX 0 none, 1 66, 2 f3;
   FIRST the register of its first operand, or -1), then the operation,
   then the other operand: register or place in memory (the numbers at
   their own address, the rest from eax, the span's registers). TWICE: the
   same on four lanes, whose first operand is the register it goes into */
static void port_mix_put(struct port_mix *m, unsigned op, unsigned prefix, int first)
{
	if (m->twice)
	{
		if (prefix)
			port_code_byte(&m->code, prefix == 1 ? 0x66 : 0xf3);
		port_code_byte(&m->code, 0x0f);
		port_code_byte(&m->code, op);
		return;
	}
	port_code_byte(&m->code, 0xc5);
	port_code_byte(&m->code, 0x84 | ((~(unsigned)(first < 0 ? 0 : first) & 15u) << 3) | prefix);
	port_code_byte(&m->code, op);
}

static void port_mix_place(struct port_mix *m, int into, int at)
{
	struct port_mix_value const *v = &m->v[at];
	unsigned r = (unsigned)into << 3;
	if (v->held >= 0)
		port_code_byte(&m->code, 0xc0 | r | (unsigned)v->held);
	else if (v->op == PORT_MIX_NUMBER)
	{
		/* (from ecx, the numbers' place, so that the code reads the same
		   wherever it lies) */
		port_code_byte(&m->code, 0x81 | r);
		port_code_word(&m->code, (uint32_t)((size_t)v->home * sizeof(m->pool[0])));
	}
	else
	{
		port_code_byte(&m->code, 0x80 | r);
		port_code_word(&m->code, (uint32_t)(v->op == PORT_MIX_INPUT ? (size_t)v->home * sizeof(m->pool[0]) :
			offsetof(struct port_wide_register, kept) + (size_t)v->home * sizeof(m->pool[0])));
	}
}

/* a register for a new value, none of KEEP's: an empty one, else the one
   whose value is read last (one that has a place in memory before one
   that must be stored first) */
static int port_mix_register(struct port_mix *m, unsigned keep)
{
	int r, best = -1, far = -1;
	struct port_mix_value *v;
	for (r = 0; r < 8; r++)
		if (m->in[r] < 0 && !(keep & (1u << r)))
			return r;
	for (r = 0; r < 8; r++)
	{
		int away;
		if (keep & (1u << r))
			continue;
		v = &m->v[m->in[r]];
		away = v->next - m->now;
		if (v->home >= 0)
			away *= 3;
		if (away > far)
		{
			far = away;
			best = r;
		}
	}
	v = &m->v[m->in[best]];
	if (v->home < 0)
	{
		int place = port_mix_keep(m);
		/* vmovaps [eax + place], best */
		port_mix_put(m, 0x29, 0, -1);
		v->held = -1;
		v->home = (short)place;
		port_mix_place(m, best, m->in[best]);
	}
	v->held = -1;
	m->in[best] = -1;
	return best;
}

/* the value into a register, if it is in none */
static int port_mix_load(struct port_mix *m, int at, unsigned keep)
{
	struct port_mix_value *v = &m->v[at];
	int r = v->held;
	if (r >= 0)
		return r;
	r = port_mix_register(m, keep);
	if (at == 0)
	{
		/* 0: vxorps r, r, r */
		port_mix_put(m, 0x57, 0, r);
		port_code_byte(&m->code, 0xc0 | ((unsigned)r << 3) | (unsigned)r);
	}
	else
	{
		port_mix_put(m, 0x28, 0, -1);
		port_mix_place(m, r, at);
	}
	v->held = (signed char)r;
	m->in[r] = (short)at;
	return r;
}

static unsigned port_mix_held(struct port_mix const *m, int at)
{
	return m->v[at].held >= 0 ? 1u << m->v[at].held : 0;
}

/* the steps' code */
static void port_mix_write(struct port_mix *m)
{
	int i, k;
	for (i = 0; i < m->step_count && !m->failed; i++)
	{
		struct port_mix_step const *step = &m->steps[i];
		struct port_mix_value *v = &m->v[step->value];
		int of[3], operands = port_mix_operands(m, step, of), first, into;
		m->now = i;
		if (step->part >= 0)
		{
			/* vmovaps [edx + 32 * part], first */
			first = port_mix_load(m, of[0], 0);
			port_mix_put(m, 0x29, 0, -1);
			port_code_byte(&m->code, 0x42 | ((unsigned)first << 3));
			port_code_byte(&m->code, 32u * (unsigned)step->part);
		}
		else if (v->op == PORT_MIX_BIT)
		{
			/* all ones where the bit is clear: vcvttps2dq, vpand, vpcmpeqd */
			into = port_mix_register(m, port_mix_held(m, of[0]) | port_mix_held(m, of[1]) | port_mix_held(m, of[2]));
			port_mix_put(m, 0x5b, 2, -1);
			port_mix_place(m, into, of[0]);
			port_mix_put(m, 0xdb, 1, into);
			port_mix_place(m, into, of[1]);
			port_mix_put(m, 0x76, 1, into);
			port_mix_place(m, into, of[2]);
			v->held = (signed char)into;
			m->in[into] = step->value;
		}
		else if (v->op == PORT_MIX_PICK)
		{
			/* vblendvps into, CD, AB, the mask */
			unsigned keep = port_mix_held(m, of[0]) | port_mix_held(m, of[1]) | port_mix_held(m, of[2]);
			int mask = port_mix_load(m, of[0], keep), other;
			keep |= 1u << mask;
			other = port_mix_load(m, of[2], keep);
			keep |= 1u << other;
			into = port_mix_register(m, keep);
			if (m->twice)
			{
				/* (the mask is all ones or 0, PORT_MIX_BIT's: its part of AB,
				   and CD's where it is clear) */
				int rest = port_mix_register(m, keep | 1u << into);
				unsigned const to = (unsigned)into << 3, by = (unsigned)rest << 3;
				port_mix_put(m, 0x28, 0, -1);
				port_code_byte(&m->code, 0xc0 | to | (unsigned)mask);
				port_mix_put(m, 0x28, 0, -1);
				port_code_byte(&m->code, 0xc0 | by | (unsigned)into);
				port_mix_put(m, 0x55, 0, -1);
				port_code_byte(&m->code, 0xc0 | by | (unsigned)other);
				port_mix_put(m, 0x54, 0, -1);
				port_mix_place(m, into, of[1]);
				port_mix_put(m, 0x56, 0, -1);
				port_code_byte(&m->code, 0xc0 | to | (unsigned)rest);
			}
			else
			{
				port_code_byte(&m->code, 0xc4);
				port_code_byte(&m->code, 0xe3);
				port_code_byte(&m->code, 0x05 | ((~(unsigned)other & 15u) << 3));
				port_code_byte(&m->code, 0x4a);
				port_mix_place(m, into, of[1]);
				port_code_byte(&m->code, (unsigned)mask << 4);
			}
			v->held = (signed char)into;
			m->in[into] = step->value;
		}
		else
		{
			static unsigned char const codes[] = { 0, 0, 0x58, 0x5c, 0x59, 0x5d, 0x5f };
			struct port_mix_value was;
			unsigned keep;
			int x = of[0], y = of[1];
			if ((v->op == PORT_MIX_ADD || v->op == PORT_MIX_MUL) && m->v[x].held < 0 && m->v[y].held >= 0)
			{
				x = of[1];
				y = of[0];
			}
			first = port_mix_load(m, x, port_mix_held(m, y));
			/* the operands no later step reads give their registers up
			   before the result takes one */
			was = m->v[y];
			keep = (1u << first) | port_mix_held(m, y);
			for (k = 0; k < 2; k++)
			{
				struct port_mix_value *o = &m->v[of[k]];
				o->next = step->after[k];
				if (o->next == PORT_MIX_NEVER && o->held >= 0)
				{
					keep &= ~(1u << o->held);
					m->in[o->held] = -1;
					o->held = -1;
				}
			}
			/* (four lanes: the first operand is moved there before the other
			   is read) */
			if (m->twice && was.held >= 0 && was.held != first)
				keep |= 1u << was.held;
			into = port_mix_register(m, keep);
			if (m->twice && into != first)
			{
				port_mix_put(m, 0x28, 0, -1);
				port_code_byte(&m->code, 0xc0 | ((unsigned)into << 3) | (unsigned)first);
			}
			{
				struct port_mix_value now = m->v[y];
				port_mix_put(m, codes[v->op], 0, first);
				m->v[y].held = was.held;
				port_mix_place(m, into, y);
				m->v[y].held = now.held;
			}
			v->held = (signed char)into;
			m->in[into] = step->value;
		}
		port_mix_let_go(m, step, of, operands);
	}
}

/* the code's first instructions: mov eax, [esp + 4] (the span's
   registers), mov edx, [esp + 8] (the colours), mov ecx, the numbers */
#define PORT_MIX_ECX 9

static void port_mix_moved(unsigned char *region, unsigned start)
{
	uint32_t numbers = (uint32_t)(uintptr_t)region;
	memcpy(region + start + PORT_MIX_ECX, &numbers, sizeof(numbers));
}

/* the numbers the steps read, each in eight lanes from the region's start;
   0 when there are too many */
static int port_mix_pool(struct port_mix *m, unsigned char *region)
{
	int i, k, lane;
	m->numbers = 0;
	m->pool = (float (*)[PORT_WIDE_MOST_LANES])(void *)region;
	for (i = m->step_count; i-- > 0; )
	{
		int of[3], operands = port_mix_operands(m, &m->steps[i], of);
		for (k = 0; k < operands; k++)
		{
			struct port_mix_value *v = &m->v[of[k]];
			if (v->op != PORT_MIX_NUMBER || v->home >= 0)
				continue;
			if (m->numbers == PORT_MIX_NUMBERS)
				return 0;
			for (lane = 0; lane < PORT_WIDE_MOST_LANES; lane++)
				memcpy(&m->pool[m->numbers][lane], &v->number, sizeof(float));
			v->home = (short)m->numbers++;
		}
	}
	return 1;
}

/* the code into REGION, its numbers before it: how many bytes from the
   region's start, and where the code STARTs; 0 when it does not fit. TWICE:
   in SSE4.1's steps, for four pixels, run on the registers' first halves and
   then on their second ones */
static unsigned port_mix_write_code(struct port_mix *m, unsigned char *region, size_t bytes, unsigned *start, int twice)
{
	int i;
	if (!port_mix_pool(m, region))
		return 0;
	m->now = 0;
	m->twice = twice;
	for (i = 0; i < 8; i++)
		m->in[i] = -1;
	*start = (unsigned)(((size_t)m->numbers * sizeof(m->pool[0]) + 63) & ~(size_t)63);
	/* (what no number fills, so that the same program is the same bytes) */
	memset(region + (size_t)m->numbers * sizeof(m->pool[0]), 0, *start - (size_t)m->numbers * sizeof(m->pool[0]));
	m->code.at = region + *start;
	m->code.end = region + bytes;
	m->code.failed = 0;
	port_code_word(&m->code, 0x0424448bu);
	port_code_word(&m->code, 0x0824548bu);
	port_code_byte(&m->code, 0xb9);
	port_code_word(&m->code, (uint32_t)(uintptr_t)region);
	port_mix_write(m);
	/* vzeroupper, ret */
	if (twice)
		port_code_byte(&m->code, 0xc3);
	else
		port_code_word(&m->code, 0xc377f8c5u);
	return m->failed || m->code.failed ? 0 : (unsigned)(m->code.at - region);
}

#endif

/* the registers before the first stage, as port_wide8_span sets them. A
   stage's parts are weighed from bytes by weights of 0 to 1, or are the
   coordinates bounded so, or 0 off a cube map */
static void port_mix_inputs(struct port_mix_program *p, DWORD const *modes)
{
	struct port_mix *m = p->m;
	struct port_pixel_plan const *plan = p->plan;
	int slot, part;
	DWORD stage;
	for (slot = 0; slot < 16; slot++)
		for (part = 0; part < 4; part++)
			p->s[slot][part] = 0;
	for (slot = PORT_REG_V0; slot <= PORT_REG_V1; slot++)
		for (part = 0; part < 4; part++)
			p->s[slot][part] = port_mix_value_of(m, PORT_MIX_INPUT, 4 * slot + part, 0, 0, 0.0f, 0.0f, 1.0f);
	for (part = 0; part < 4; part++)
		p->s[PORT_REG_FOG][part] = port_mix_number(m, plan->fog_color[part]);
	if (plan->fog)
		p->s[PORT_REG_FOG][3] = port_mix_value_of(m, PORT_MIX_INPUT, 4 * PORT_REG_FOG + 3, 0, 0, 0.0f, 0.0f, 1.0f);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture const *t = &plan->textures[stage];
		if (plan->wide_zero & (1u << (PORT_REG_T0 + stage)))
			continue;
		for (part = 0; part < 4; part++)
		{
			int read = modes[stage] != 4 && part && part < t->grey ? 0 : part;
			slot = PORT_REG_T0 + (int)stage;
			if (plan->alike & (1u << stage))
				p->s[slot][part] = port_mix_number(m, plan->alike_value[stage][part]);
			else if (part == 3 && t->alpha_one && (modes[stage] == 1 || modes[stage] == 2 || modes[stage] == 9))
				p->s[slot][part] = port_mix_number(m, 1.0f);
			else
				p->s[slot][part] = port_mix_value_of(m, PORT_MIX_INPUT, 4 * slot + read, 0, 0, 0.0f, 0.0f, 1.0f);
		}
	}
	/* R0 starts with stage 0's alpha */
	p->s[PORT_REG_R0][3] = p->s[PORT_REG_T0][3];
}

/* the draw's program put down in M, its steps in their order; 0 when it is
   left to the four-pixel way */
static int port_mix_put_down(struct port_mix *m, struct port_pixel_plan const *plan, DWORD const *modes)
{
	struct port_mix_program p;
	int out[4], part, i;
	m->count = m->step_count = m->failed = 0;
	m->kept = 0;
	memset(m->table, 0, sizeof(m->table));
	port_mix_number(m, 0.0f);   /* the first: 0 */
	p.m = m;
	p.plan = plan;
	port_mix_inputs(&p, modes);
	for (i = 0; i < (int)plan->count; i++)
		if (!port_mix_stage(&p, &plan->stages[i]))
			return 0;
	if (!port_mix_final(&p, out) || m->failed)
		return 0;
	for (part = 0; part < 4; part++)
	{
		int at = port_mix_whole(m, out[part]) >> 1;
		port_mix_order(m, at);
		m->steps[m->step_count].value = (short)at;
		m->steps[m->step_count++].part = (short)part;
	}
	return !m->failed;
}

/* what a program is besides its bytes: how many there are from the region's
   start, where machine code starts among them, the parts of the textures and
   the colours it reads. BYTES 0: the draw is left to the four-pixel way */
struct port_mix_made
{
	unsigned bytes, start, reads[PORT_TEXTURE_STAGES], colours;
};

/* backwards through the steps: when each value is read next; the inputs'
   places, and which parts of them are read */
static void port_mix_lives(struct port_mix *m, struct port_mix_made *made)
{
	int i, k;
	for (i = m->step_count; i-- > 0; )
	{
		int of[3], operands = port_mix_operands(m, &m->steps[i], of);
		for (k = 0; k < operands; k++)
			m->steps[i].after[k] = m->v[of[k]].next;
		for (k = 0; k < operands; k++)
		{
			struct port_mix_value *v = &m->v[of[k]];
			int slot = v->a >> 2;
			v->next = i;
			if (v->op != PORT_MIX_INPUT || v->home >= 0)
				continue;
			v->home = v->a;
			if (slot >= PORT_REG_T0 && slot < PORT_REG_T0 + PORT_TEXTURE_STAGES)
				made->reads[slot - PORT_REG_T0] |= 1u << (v->a & 3);
			else
				made->colours |= 1u << slot;
		}
	}
}

/* the forms a program is written in: the list, code for eight lanes, code
   for four that runs twice */
enum { PORT_MIX_LIST, PORT_MIX_CODE, PORT_MIX_CODE_TWICE };

/* the draw's program for eight pixels, into REGION; 0 when it is left to the
   four-pixel way */
static int port_mix_make(struct port_pixel_plan const *plan, DWORD const *modes, unsigned char *region, size_t bytes,
	struct port_mix_made *made, int form)
{
	struct port_mix m;
	memset(made, 0, sizeof(*made));
	if (!port_mix_put_down(&m, plan, modes))
		return 0;
	port_mix_lives(&m, made);
#if PORT_CODE_HOST
	if (form != PORT_MIX_LIST)
		made->bytes = port_mix_write_code(&m, region, bytes, &made->start, form == PORT_MIX_CODE_TWICE);
	else
#endif
		made->bytes = port_mix_write_list(&m, (struct port_mix_do *)(void *)region, bytes);
	(void)form;
	if (!made->bytes)
		memset(made, 0, sizeof(*made));
	return made->bytes != 0;
}

/* the programs already written, by all they are made from. A frame of a
   level has a program for each of its hundreds of draws, and most are the
   same as one before. The key holds every number port_mix_make reads (a
   constant by its value), compared in full, so the bytes kept are those it
   would write again; under HALO2_PORT_PIXEL_WIDE=check it does, and the
   two are compared. A place taken by another thread is passed over. */
#define PORT_MIX_KEPT_SETS 128
#define PORT_MIX_KEPT_WAYS 2
#define PORT_MIX_KEY_WORDS 1022
#define PORT_MIX_KEPT_BYTES 8128

struct port_mix_kept
{
	int busy;
	unsigned words, used;
	uint32_t hash;
	struct port_mix_made made;
	uint32_t key[PORT_MIX_KEY_WORDS];
	unsigned char bytes[PORT_MIX_KEPT_BYTES];
};

static struct port_mix_kept port_mix_kept[PORT_MIX_KEPT_SETS][PORT_MIX_KEPT_WAYS];
static unsigned long port_mix_kept_asked, port_mix_kept_found, port_mix_kept_checked, port_mix_kept_different;

struct port_mix_key
{
	uint32_t word[PORT_MIX_KEY_WORDS + 1];
	unsigned count;
};

static inline __attribute__((always_inline)) void port_mix_key_word(struct port_mix_key *k, uint32_t word)
{
	k->word[k->count] = word;
	k->count += k->count < PORT_MIX_KEY_WORDS;
}

static inline __attribute__((always_inline)) void port_mix_key_number(struct port_mix_key *k, float number)
{
	uint32_t word;
	memcpy(&word, &number, sizeof(word));
	port_mix_key_word(k, word);
}

/* a slot's part: its place, and a constant's value */
static inline __attribute__((always_inline)) void port_mix_key_slot(struct port_mix_key *k, struct port_pixel_plan const *plan,
	unsigned slot, unsigned part)
{
	port_mix_key_word(k, slot << 8 | part);
	if (slot >= 16 && slot < PORT_PLAN_SLOTS && part < 4)
		port_mix_key_number(k, plan->constants[slot][part]);
}

static void port_mix_key_of(struct port_mix_key *k, struct port_pixel_plan const *plan, DWORD const *modes)
{
	DWORD i;
	int j, part;
	k->count = 0;
	port_mix_key_word(k, plan->count);
	port_mix_key_word(k, plan->wide_zero);
	port_mix_key_word(k, (uint32_t)!!plan->fog | (uint32_t)!!plan->mux_msb << 1 | (uint32_t)!!plan->needs_ef << 2 |
		(uint32_t)!!plan->needs_sum << 3 | (uint32_t)!!plan->v1_invert << 4 | (uint32_t)!!plan->r0_invert << 5 |
		(uint32_t)!!plan->sum_clamp << 6 | (uint32_t)!!plan->abc_known << 7 | (uint32_t)!!plan->g_invert << 8);
	for (part = 0; part < 4; part++)
		port_mix_key_number(k, plan->fog_color[part]);
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
		if (!(plan->wide_zero & (1u << (PORT_REG_T0 + i))))
		{
			port_mix_key_word(k, modes[i] | (plan->alike & (1u << i) ? 0x100u : 0));
			port_mix_key_word(k, (uint32_t)plan->textures[i].grey << 1 | (uint32_t)!!plan->textures[i].alpha_one);
			for (part = 0; part < 4 && (plan->alike & (1u << i)); part++)
				port_mix_key_number(k, plan->alike_value[i][part]);
		}
	for (i = 0; i < plan->count; i++)
	{
		struct port_plan_stage const *st = &plan->stages[i];
		port_mix_key_word(k, (uint32_t)!!st->need_ab | (uint32_t)!!st->need_cd << 1 | (uint32_t)!!st->need_sum << 2 |
			(uint32_t)!!st->ab_dot << 3 | (uint32_t)!!st->cd_dot << 4 | (uint32_t)!!st->muxes << 5 |
			(uint32_t)!!st->keep_ab << 6 | (uint32_t)!!st->keep_cd << 7 | (uint32_t)!!st->ab_known << 8 |
			(uint32_t)!!st->cd_known << 9 | (uint32_t)!!st->mux[0] << 10 | (uint32_t)!!st->mux[1] << 11 |
			(uint32_t)!!st->mux[2] << 12 | (uint32_t)!!st->mux[3] << 13 | (uint32_t)!!st->known[0] << 14 |
			(uint32_t)!!st->known[1] << 15 | (uint32_t)!!st->known[2] << 16 | (uint32_t)!!st->known[3] << 17 |
			(uint32_t)st->writes << 18);
		for (part = 0; part < 4; part++)
		{
			for (j = 0; j < 4; j++)
				if (st->known[j])
					port_mix_key_number(k, st->span_known[j][part][0]);
				else
				{
					struct port_span_part const *sp = &st->span[j][part];
					port_mix_key_slot(k, plan, sp->slot, sp->part);
					port_mix_key_word(k, (uint32_t)!!sp->clamp | (uint32_t)!!sp->negate << 1);
					port_mix_key_number(k, st->span_factor[j][part][0]);
					port_mix_key_number(k, st->span_bias[j][part][0]);
				}
			if (st->ab_known)
				port_mix_key_number(k, st->span_ab[part][0]);
			if (st->cd_known)
				port_mix_key_number(k, st->span_cd[part][0]);
			port_mix_key_number(k, st->span_scale_bias[part][0]);
			port_mix_key_number(k, st->span_scale_factor[part][0]);
		}
		for (j = 0; j < st->writes; j++)
			port_mix_key_word(k, (uint32_t)st->write[j].slot | (uint32_t)st->write[j].source << 8 |
				(uint32_t)!!st->write[j].lanes[0] << 16 | (uint32_t)!!st->write[j].lanes[1] << 17 |
				(uint32_t)!!st->write[j].lanes[2] << 18 | (uint32_t)!!st->write[j].lanes[3] << 19);
	}
	port_mix_key_slot(k, plan, plan->g_slot, plan->g_lane);
	for (j = 0; j < 6; j++)
	{
		struct port_plan_final_input in = plan->final[j];
		port_mix_key_word(k, (uint32_t)in.kind | (uint32_t)in.slot << 8 | (uint32_t)in.alpha << 16 |
			(uint32_t)!!in.invert << 24 | (uint32_t)!!plan->final_known[j] << 25);
		for (part = 0; part < 3; part++)
			if (plan->final_known[j])
				port_mix_key_number(k, plan->span_final[j][part][0]);
			else if (in.kind == PORT_PLAN_FINAL_SLOT)
				port_mix_key_slot(k, plan, in.slot, in.alpha ? 3u : (unsigned)part);
	}
	if (plan->abc_known)
		for (part = 0; part < 3; part++)
			port_mix_key_number(k, plan->span_abc[part][0]);
}

static void port_mix_kept_report(char const *when)
{
	fprintf(stderr, "graphics: pixel programs kept: %s%lu asked for, %lu found; %lu written again and compared, %lu different\n",
		when, port_mix_kept_asked, port_mix_kept_found, port_mix_kept_checked, port_mix_kept_different);
}

static void port_mix_kept_last_report(void)
{
	if (port_mix_kept_checked)
		port_mix_kept_report("at the end, ");
}

/* the program of a KEY, if it is kept, into REGION; 0 when it is not */
static int port_mix_find(struct port_mix_kept *set, struct port_mix_key const *key, uint32_t hash, unsigned char *region,
	struct port_mix_made *made)
{
	int i, found = 0;
	for (i = 0; i < PORT_MIX_KEPT_WAYS && key->count < PORT_MIX_KEY_WORDS && !found; i++)
	{
		int expected = 0;
		if (!__atomic_compare_exchange_n(&set[i].busy, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
			continue;
		if (set[i].words == key->count && set[i].hash == hash &&
			!memcmp(set[i].key, key->word, key->count * sizeof(key->word[0])))
		{
			*made = set[i].made;
			memcpy(region, set[i].bytes, made->bytes);
			set[i].used = 1;
			set[1 - i].used = 0;
			found = 1;
		}
		__atomic_store_n(&set[i].busy, 0, __ATOMIC_RELEASE);
	}
	return found;
}

/* a program just written kept, in the place that was not used last */
static void port_mix_remember(struct port_mix_kept *set, struct port_mix_key const *key, uint32_t hash,
	unsigned char const *region, struct port_mix_made const *made)
{
	struct port_mix_kept *into = &set[set[0].used ? 1 : 0];
	int expected = 0;
	if (key->count >= PORT_MIX_KEY_WORDS || made->bytes > PORT_MIX_KEPT_BYTES ||
		!__atomic_compare_exchange_n(&into->busy, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
		return;
	into->words = key->count;
	into->hash = hash;
	into->made = *made;
	memcpy(into->key, key->word, key->count * sizeof(key->word[0]));
	memcpy(into->bytes, region, made->bytes);
	into->used = 1;
	set[into == set].used = 0;
	__atomic_store_n(&into->busy, 0, __ATOMIC_RELEASE);
}

/* the check: a kept program written again and compared */
static void port_mix_check(struct port_pixel_plan const *plan, DWORD const *modes, unsigned char *region, size_t bytes,
	struct port_mix_made *made, int form)
{
	struct port_mix_made const kept = *made;
	unsigned char was[PORT_MIX_KEPT_BYTES];
	unsigned long checked;
	memcpy(was, region, kept.bytes);
	port_mix_make(plan, modes, region, bytes, made, form);
	if (memcmp(made, &kept, sizeof(kept)) || memcmp(was, region, kept.bytes))
		__atomic_add_fetch(&port_mix_kept_different, 1, __ATOMIC_RELAXED);
	checked = __atomic_add_fetch(&port_mix_kept_checked, 1, __ATOMIC_RELAXED);
	if (checked == 1)
		atexit(port_mix_kept_last_report);
	if (!(checked & 0xffff))
		port_mix_kept_report("");
}

/* the parts of the textures and the colours that a program reads, told to
   the plan, whose reads leave the others out */
static void port_mix_reads(struct port_pixel_plan *plan, struct port_mix_made const *made)
{
	DWORD stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture *t = &plan->textures[stage];
		t->parts = (int)made->reads[stage] | t->fed;
		t->held = t->parts | (t->alpha_one ? 8 : 0) | (t->grey == 4 ? 15 : t->grey == 3 ? 7 : 0);
		t->own = port_wide_own(t);
	}
	if (!(made->colours & (1u << PORT_REG_V0)))
		plan->wide_reads &= ~PORT_WIDE_READS_V0;
	if (!(made->colours & (1u << PORT_REG_V1)))
		plan->wide_reads &= ~PORT_WIDE_READS_V1;
}

/* the draw's program for eight pixels in REGION, written now or found among
   those kept; where its first byte to run is, or NULL when the draw is left
   to the four-pixel way */
static void *port_mix_of(struct port_pixel_plan *plan, DWORD const *modes, unsigned char *region, size_t bytes, int form)
{
	struct port_mix_key key;
	struct port_mix_kept *set;
	struct port_mix_made made;
	uint32_t hash = 0;
	unsigned i;
	port_mix_key_of(&key, plan, modes);
	for (i = 0; i < key.count; i++)
		hash = (hash << 5 | hash >> 27) * 0x9e3779b1u + key.word[i];
	hash ^= hash >> 15;
	set = port_mix_kept[hash % PORT_MIX_KEPT_SETS];
	__atomic_add_fetch(&port_mix_kept_asked, 1, __ATOMIC_RELAXED);
	if (port_mix_find(set, &key, hash, region, &made))
	{
#if PORT_CODE_HOST
		if (made.bytes && form != PORT_MIX_LIST)
			port_mix_moved(region, made.start);
#endif
		__atomic_add_fetch(&port_mix_kept_found, 1, __ATOMIC_RELAXED);
		if (port_pixel_wide_mode() == 2)
			port_mix_check(plan, modes, region, bytes, &made, form);
	}
	else
	{
		port_mix_make(plan, modes, region, bytes, &made, form);
		port_mix_remember(set, &key, hash, region, &made);
	}
	if (!made.bytes)
		return NULL;
	port_mix_reads(plan, &made);
	return region + made.start;
}

/* the draw's program for eight pixels, where its spans go eight side by side:
   as code or as a list of steps; 0 when the way for four takes it */
int port_plan_eight_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	plan->code_eight = NULL;
	plan->steps = NULL;
	if (!(plan->wide == 1 || plan->wide == 3) || port_form() == PORT_FORM_FOUR || port_pixel_code_mode() == 2)
		return 0;
#if PORT_CODE_HOST
	{
		unsigned char *region = port_pixel_code_mode() ? port_code_region(plan) : NULL;
		if (region)
		{
			plan->code_eight = (void (*)(void *, void *))port_mix_of(plan, state->texture_modes,
				region + PORT_CODE_FOUR_BYTES, PORT_CODE_REGION_BYTES - PORT_CODE_FOUR_BYTES,
				port_form() == PORT_FORM_HALVES ? PORT_MIX_CODE_TWICE : PORT_MIX_CODE);
			if (plan->code_eight && port_pixel_wide_mode() != 2)
				__atomic_add_fetch(&port_code_draws_all, 1, __ATOMIC_RELAXED);
			return plan->code_eight != NULL;
		}
	}
#endif
	plan->steps = port_mix_of(plan, state->texture_modes, (unsigned char *)port_mix_lists[port_plan_place(plan)],
		sizeof(port_mix_lists[0]), PORT_MIX_LIST);
	return plan->steps != NULL;
}
