/* port/graphics/graphics_combiners.c: compile a draw's register combiners
   into machine code that computes the colors of four pixels at once.
   This file also allocates code memory for both combiner compilers.

   Start at port_plan_code_of. It calls port_code_stage for each stage
   in order and port_code_final for the output color.

   The four-pixel code serves processors without SSE4.1 and draws that
   graphics_combiners_eight.c cannot handle. If neither compiler can
   handle a draw, port_span_combine in graphics_plan_colour.c runs
   the combiners in C. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_combiners.h"

/* ---- the plan's combiners as machine code ----

   port_plan_code_of decides once per draw which instructions to run
   for every span. The draw's description stays the same throughout
   the draw. The C function port_span_combine reads it for each span.
   It checks which slot and part supply each input, whether to clamp
   or negate it, and which products, sums and writes the stage needs.
   The generated code goes straight through those steps without
   repeating the tests.

   To get the same bits as the C code, the compiler uses the same
   packed SSE operations on the same values in the same order.
   It multiplies, adds, subtracts and uses exclusive OR to change
   the sign. For port_vclamp it takes the minimum with the upper
   bound first, then the maximum with the lower bound first.
   This operand order preserves the C results for NaNs and zeros.

   The generated code takes one address for the span's registers
   (b->s) and the working values that follow them (b->span_work).
   It reads factors, addends, scales and known values directly from
   the plan. Each plan has static storage, so those addresses stay valid.

   The four-pixel compiler runs only on 32-bit x86. Other hosts use
   port_span_combine, as does a host that cannot supply executable
   memory. A draw also uses port_span_combine if a stage chooses
   between products by R0's alpha and the plan does not round to
   nearest. That choice is the multiplexer. In this case lrintf
   uses the x87 unit's rounding mode.

   The code for a draw goes into its plan's own region of one mapping, so a
   region is written again only when its plan is given to another draw
   (each draw's bands have all finished before that: port_pixel_plan_end).

   port_pixel_code_mode returns the mode selected by HALO2_PORT_PIXEL_CODE.
   It reads the setting once.

   0 ("0") disables machine code. Four pixels go through port_span_combine.
   Eight pixels may use a list of steps.
   1 (unset, "1" or any other unrecognized value) allows machine code.
   2 ("check") runs the generated code and port_span_combine from the
   same registers for each span with generated code. It keeps the C
   results and counts spans whose results differ. Like the plan's check,
   it reports differences and prints totals every 500 draws on the
   error output. */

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

/* a region for each plan, its own (the pool's plans in order, then the one
   plan of a draw drawn at once): a plan's code is written only while the
   draw is set up, after the draw that had the plan before is done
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

/* Emit the optional prefix and the two opcode bytes before the operands. */
static inline __attribute__((always_inline)) void port_code_opcode(struct port_code *c, unsigned op)
{
	if (op > 0xff)
		port_code_byte(c, op >> 8);
	port_code_byte(c, 0x0f);
	port_code_byte(c, op & 0xff);
}

/* operation xmm, place (a store: place, xmm). An address of its own is
   given whole (mod 00, r/m 101); an offset is from eax (mod 10, r/m 000) */
static void port_code_op(struct port_code *c, unsigned op, unsigned xmm, struct port_code_place place)
{
	port_code_opcode(c, op);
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
	port_code_opcode(c, op);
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

/* The first working slot of each four-part result within a stage. */
enum { PORT_CODE_AB = 0, PORT_CODE_CD = 4, PORT_CODE_SUM = 8 };

/* Check that the stage can use the plan's rounding mode and all its inputs and outputs are available. */
static int port_code_can_emit_stage(struct port_pixel_plan const *plan, struct port_plan_stage const *st)
{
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
	return 1;
}

/* Emit the loads and stores for a product already known when the draw began. */
static void port_code_load_product(struct port_code *c, port_vec const product[4], unsigned first)
{
	int part;
	for (part = 0; part < 4; part++)
	{
		port_code_op(c, PORT_CODE_LOAD, 0, port_code_at(&product[part]));
		port_code_op(c, PORT_CODE_STORE, 0, port_code_work(first + part));
	}
}

/* Emit the stage's two products before either is scaled. */
static void port_code_emit_products(struct port_code *c, struct port_plan_stage const *st)
{
	if (st->need_ab)
	{
		if (st->ab_known)
			port_code_load_product(c, st->span_ab, PORT_CODE_AB);
		else
			port_code_product(c, st, 0, st->ab_dot, PORT_CODE_AB);
	}
	if (st->need_cd)
	{
		if (st->cd_known)
			port_code_load_product(c, st->span_cd, PORT_CODE_CD);
		else
			port_code_product(c, st, 2, st->cd_dot, PORT_CODE_CD);
	}
}

/* Emit the choice of AB or CD from each pixel's R0 alpha for the parts that replace the sum.
   With rounding to nearest, adding and subtracting 2^23 before truncation rounds the clamped
   alpha times 255 as port_span_stage_run does. A not-a-number gives 0x80000000 both ways.
   xmm0 is all ones where the bit is clear (AB) and zero where it is set (CD). */
static void port_code_emit_mux(struct port_code *c, struct port_pixel_plan const *plan, struct port_plan_stage const *st)
{
	int part;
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
		port_code_op(c, PORT_CODE_AND, 1, port_code_work(PORT_CODE_AB + part));
		port_code_ops(c, PORT_CODE_LOAD, 2, 0);
		port_code_op(c, PORT_CODE_AND_NOT, 2, port_code_work(PORT_CODE_CD + part));
		port_code_ops(c, PORT_CODE_OR, 1, 2);
		port_code_op(c, PORT_CODE_STORE, 1, port_code_work(PORT_CODE_SUM + part));
	}
}

/* Emit AB + CD, replace the parts selected by the multiplexer and scale the result. */
static void port_code_emit_sum(struct port_code *c, struct port_pixel_plan const *plan, struct port_plan_stage const *st)
{
	int part;
	for (part = 0; part < 4; part++)
	{
		port_code_op(c, PORT_CODE_LOAD, 0, port_code_work(PORT_CODE_AB + part));
		port_code_op(c, PORT_CODE_ADD, 0, port_code_work(PORT_CODE_CD + part));
		port_code_op(c, PORT_CODE_STORE, 0, port_code_work(PORT_CODE_SUM + part));
	}
	if (st->muxes)
		port_code_emit_mux(c, plan, st);
	port_code_scale(c, st, PORT_CODE_SUM);
}

/* Emit the writes of the selected parts to the span's registers in stage order. */
static void port_code_emit_writes(struct port_code *c, struct port_plan_stage const *st)
{
	int w, part;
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
			case PORT_PLAN_AB: from = PORT_CODE_AB + part; break;
			case PORT_PLAN_CD: from = PORT_CODE_CD + part; break;
			case PORT_PLAN_SUM: from = PORT_CODE_SUM + part; break;
			case PORT_PLAN_AB_BLUE: from = PORT_CODE_AB + 2; break;
			default: from = PORT_CODE_CD + 2; break;
			}
			port_code_op(c, PORT_CODE_LOAD, 0, port_code_work(from));
			port_code_op(c, PORT_CODE_STORE, 0, port_code_slot(write->slot, part));
		}
	}
}

/* Emits machine code for one combiner stage following port_span_stage_run's steps.
   Returns 0 for a stage that leaves the whole program to port_span_combine. */
static int port_code_stage(struct port_code *c, struct port_pixel_plan const *plan, struct port_plan_stage const *st)
{
	if (!port_code_can_emit_stage(plan, st))
		return 0;
	port_code_emit_products(c, st);
	if (st->need_sum)
		port_code_emit_sum(c, plan, st);
	if (st->need_ab && st->keep_ab)
		port_code_scale(c, st, PORT_CODE_AB);
	if (st->need_cd && st->keep_cd)
		port_code_scale(c, st, PORT_CODE_CD);
	port_code_emit_writes(c, st);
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

/* Emits the final combiner from port_span_combine into working slots 12 to 15.
   Each color part is D + (B * A + (1 - A) * C). G supplies alpha.
   The code clamps all four results to [0, 1].
   Returns 1 if the inputs are valid and 0 if the draw needs the C combiners. */
static int port_code_final(struct port_code *c, struct port_pixel_plan const *plan)
{
	enum { E, F, A, B, C, D };  /* order in plan->final */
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
			port_code_final_input(c, plan, E, part, zero, zero, 0, 1);
			port_code_final_input(c, plan, F, part, zero, zero, 2, 3);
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
		port_code_final_input(c, plan, D, part, sum, ef, 6, 7);
		if (plan->abc_known)
		{
			port_code_op(c, PORT_CODE_LOAD, 0, port_code_at(&plan->span_abc[part]));
			port_code_ops(c, PORT_CODE_ADD, 6, 0);
		}
		else
		{
			port_code_final_input(c, plan, A, part, sum, ef, 0, 1);
			port_code_final_input(c, plan, B, part, sum, ef, 2, 3);
			port_code_final_input(c, plan, C, part, sum, ef, 4, 5);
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
size_t port_plan_place(struct port_pixel_plan const *plan)
{
	return plan >= port_plan_pool && plan < port_plan_pool + PORT_PLAN_POOL ? (size_t)(plan - port_plan_pool) :
		PORT_PLAN_POOL;
}

#if PORT_CODE_HOST
/* the plan's own region (above), or NULL when the host gives no memory */
unsigned char *port_code_region(struct port_pixel_plan const *plan)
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

/* Compiles the draw's four-pixel combiners and sets plan->code to their
   entry point. Leaves it NULL when the C combiners must run instead.
   Sets plan->code_check when each span must also run through the C code. */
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
