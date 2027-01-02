/* port/graphics/graphics_combiners_eight.c: compile a draw's register
   combiners into a color program for eight pixels at once. Start at
   port_plan_eight_of, at the end: it looks for a kept program, and
   port_mix_make builds one where there is none. A draw that gets no
   program is colored four pixels at a time if it uses spans, or one
   pixel at a time otherwise. graphics_plan_color.c
   describes the register combiners. The prefix port_mix_ marks the names
   of this compiler. The parts it includes:

     graphics_combiners_eight_code.h   writes a program as machine code
     graphics_combiners_eight_list.h   writes it as a list of steps, without machine code
     graphics_combiners_eight_kept.h   keeps the programs for later draws

   port_mix_put_down builds the values the four output parts depend on.
   It shares identical calculations across parts and stages and drops
   unused results. It also:
   - tracks each value's range to omit redundant bounds. Texture parts,
     vertex colors and fog start in [0, 1], a pair's signed parts in
     [PORT_MIX_LEAST_SIGNED, 1]. Bounds pass NaNs through.
   - evaluates constant expressions, drops additions of 0 and products
     with 1, and can turn addition of a negated value into subtraction.

   These shortcuts can change the sign of zero or the sign and payload
   of a NaN. Neither affects the remaining arithmetic, the alpha test,
   the blend or the output bytes. A product of 0 and a value that is not
   constant stays, because that value might be infinite or NaN.

   port_mix_write_code emits machine code for 32-bit x86. It keeps values
   needed soon in eight registers and stores the rest beside the span's
   registers. When machine code is unavailable or disabled,
   port_mix_write_list writes steps for PORT_W(steps) in graphics_pixel_lanes.h.
   The list keeps intermediate results between steps beside the span's registers.

   port_mix_reads records which texture parts and vertex colors the
   program needs so the sampler and rasterizer can skip unused inputs. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_combiners.h"

enum
{
	PORT_MIX_NUMBER, PORT_MIX_INPUT, PORT_MIX_ADD, PORT_MIX_SUB, PORT_MIX_MUL, PORT_MIX_LEAST, PORT_MIX_MOST,
	PORT_MIX_BIT, PORT_MIX_PICK
};

#define PORT_MIX_VALUES 700         /* the most values in a program */
#define PORT_MIX_TABLE 1024         /* places in the hash table that finds equal values */
#define PORT_MIX_NEVER 0x7fffffff   /* in next and after: no later step reads the value */
#define PORT_MIX_NUMBERS 60         /* the most constants in a program's machine code */
#define PORT_MIX_LEAST_SIGNED (-256.0f / 255.0f)   /* the byte 0x80 of a pair's signed part (port_pair_part) */

/* A value records its operation, operands and range. The operations are

     NUMBER          a constant
     INPUT           a register's part as the span supplies it. a is
                     4 * slot + part
     ADD, SUB, MUL   a + b, a - b, a * b
     LEAST           the smaller of a and b, where a is the upper bound
     MOST            the larger of a and b, where a is the lower bound
     BIT             a mask: all ones where the whole number a has the bit
                     b clear, else 0. c is the constant 0
     PICK            b where the mask a is all ones, c where it is 0

   NUMBER and INPUT must stay first. The code compares op with
   PORT_MIX_ADD to tell whether a step has to compute the value.

   need estimates the registers required to compute the value. seen marks
   values already ordered into steps.

   While emitting code, held is the register and home the memory slot
   (-1 if absent). Constants live in the number pool, inputs in the
   span's registers and intermediate results in the kept slots.
   next is the next step that reads the value. */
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
	short value, part;     /* the value to make, or (part 0 to 3) the color's part to store */
	int after[3];          /* the step that reads each operand after this one */
};

struct port_mix
{
	struct port_mix_value v[PORT_MIX_VALUES];
	short table[PORT_MIX_TABLE];
	struct port_mix_step steps[PORT_MIX_VALUES + 4];
	int count, step_count, failed;
	unsigned long long kept;                 /* one set bit per occupied slot */
#if PORT_CODE_HOST
	/* machine code writer */
	struct port_code code;
	int now, numbers;
	int twice;                               /* the code is for four lanes, in SSE4.1's steps, and runs twice */
	short in[8];                             /* the value in each register, -1 none */
	float (*pool)[PORT_WIDE_MOST_LANES];     /* the region's numbers, each in eight lanes */
#endif
};

/* Finds or adds a value and returns its index shifted left one bit.
   The result is called a reference. Its low bit means negation. Constants carry their own sign.
   A, B and C are indices of values, not references. For INPUT, A is the register's part.
   Index 0 is always the constant 0, which port_mix_put_down adds first. So reference 0 is 0 too.
   If a new value does not fit, it sets m->failed and returns 0, also a valid reference. */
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

static int port_mix_negate(struct port_mix *m, int x)
{
	return m->v[x >> 1].op == PORT_MIX_NUMBER ? port_mix_number(m, -m->v[x >> 1].number) : x ^ 1;
}

/* Returns a reference to the same result with the negation bit clear.
   If the bit is set, build the negation into a subtraction. Reverse
   the operands of an existing subtraction when possible. */
static int port_mix_resolve_negation(struct port_mix *m, int x)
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

/* Put a constant last, or order two nonconstants by value index so reversed pairs share a result. */
static inline __attribute__((always_inline)) void port_mix_order_operands(struct port_mix const *m, int *x, int *y)
{
	int const a = *x >> 1, b = *y >> 1;
	if (m->v[a].op == PORT_MIX_NUMBER || (m->v[b].op != PORT_MIX_NUMBER && a > b))
	{
		int const first = *x;
		*x = *y;
		*y = first;
	}
}

static int port_mix_add(struct port_mix *m, int x, int y)
{
	struct port_mix_value const *a, *b;
	port_mix_order_operands(m, &x, &y);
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
	int k, negate_product;
	port_mix_order_operands(m, &x, &y);
	a = &m->v[x >> 1];
	b = &m->v[y >> 1];
	negate_product = (x ^ y) & 1;
	if (b->op == PORT_MIX_NUMBER)
	{
		if (a->op == PORT_MIX_NUMBER)
			return port_mix_number(m, a->number * b->number);
		if (b->number < 0.0f)
		{
			negate_product ^= 1;
			y = port_mix_number(m, -b->number);
			b = &m->v[y >> 1];
		}
		if (b->number == 1.0f)
			return (x & ~1) | negate_product;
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
	return port_mix_value_of(m, PORT_MIX_MUL, x >> 1, y >> 1, 0, 0.0f, low, high) | negate_product;
}

/* port_vclamp(x, low, high): the high bound, then the low one */
static int port_mix_clamp(struct port_mix *m, int x, float low, float high)
{
	struct port_mix_value const *v;
	x = port_mix_resolve_negation(m, x);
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

static int port_mix_one_minus(struct port_mix *m, int x)
{
	return port_mix_add(m, port_mix_negate(m, x), port_mix_number(m, 1.0f));
}

enum { PORT_MIX_REGISTERS = PORT_PLAN_C0(0) };  /* constants follow the writable registers */

/* The draw's program while it is built. s has a reference
   (port_mix_value_of) to the value that each part of the span's sixteen
   registers holds at that point. */
struct port_mix_program
{
	struct port_mix *m;
	struct port_pixel_plan const *plan;
	int s[PORT_MIX_REGISTERS][4];
};

static int port_mix_slot(struct port_mix_program *p, unsigned slot, unsigned part)
{
	return slot < PORT_MIX_REGISTERS ? p->s[slot][part] : port_mix_number(p->m, p->plan->constants[slot][part]);
}

/* Return a reference to one component of stage input k.
   Build the same calculation as port_span_input, using a constant
   when the plan already knows the input. */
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
		x = port_mix_negate(m, x);
	x = port_mix_multiply(m, x, port_mix_number(m, st->span_factor[k][part][0]));
	return port_mix_add(m, x, port_mix_number(m, st->span_bias[k][part][0]));
}

/* Build the four products of corresponding components of inputs k and k + 1.
   For a dot product, put the sum of the red, green and blue products
   in all three color components. Keep the alpha product separate.
   This follows port_span_input and port_span_product. */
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

/* Build the unscaled products, using the plan's constants where both inputs are known. */
static inline __attribute__((always_inline)) void port_mix_build_products(struct port_mix_program *p,
	struct port_plan_stage const *st, int ab[4], int cd[4])
{
	struct port_mix *m = p->m;
	int part;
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
}

/* Clamp the incoming R0 alpha to [0, 1], multiply by 255 and round by adding and subtracting 2^23. */
static inline __attribute__((always_inline)) int port_mix_round_alpha(struct port_mix_program *p)
{
	struct port_mix *m = p->m;
	int alpha = port_mix_multiply(m, port_mix_clamp(m, p->s[PORT_REG_R0][3], 0.0f, 1.0f),
		port_mix_number(m, 255.0f));
	alpha = port_mix_add(m, alpha, port_mix_number(m, 8388608.0f));
	return port_mix_resolve_negation(m, port_mix_add(m, alpha, port_mix_number(m, -8388608.0f)));
}

/* Build the mask that selects AB where the chosen alpha bit is clear and CD where it is set. */
static inline __attribute__((always_inline)) int port_mix_alpha_mask(struct port_mix *m, int alpha, uint32_t bit)
{
	float number;
	int mask;
	memcpy(&number, &bit, sizeof(number));
	mask = port_mix_value_of(m, PORT_MIX_NUMBER, 0, 0, 0, number, number, number);
	return port_mix_value_of(m, PORT_MIX_BIT, alpha >> 1, mask >> 1, 0, 0.0f, 0.0f, 0.0f);
}

/* Select one product for a color or alpha component, resolving constant alpha immediately. */
static inline __attribute__((always_inline)) int port_mix_choose(struct port_mix_program *p, int alpha, int ab, int cd)
{
	struct port_mix *m = p->m;
	uint32_t const bit = p->plan->mux_msb ? 0x80 : 1;
	struct port_mix_value const *a, *b;
	int x, y, mask;
	if (m->v[alpha >> 1].op == PORT_MIX_NUMBER)
		return ((unsigned)(int)m->v[alpha >> 1].number & bit) ? cd : ab;
	x = port_mix_resolve_negation(m, ab);
	y = port_mix_resolve_negation(m, cd);
	a = &m->v[x >> 1];
	b = &m->v[y >> 1];
	mask = port_mix_alpha_mask(m, alpha, bit);
	return x == y ? x : port_mix_value_of(m, PORT_MIX_PICK, mask >> 1, x >> 1, y >> 1, 0.0f,
		a->low < b->low ? a->low : b->low, a->high > b->high ? a->high : b->high);
}

/* Scale each component after adding the products or selecting one by R0 alpha. */
static inline __attribute__((always_inline)) void port_mix_build_sum(struct port_mix_program *p,
	struct port_plan_stage const *st, int const ab[4], int const cd[4], int sum[4])
{
	int const alpha = st->muxes ? port_mix_round_alpha(p) : 0;
	int part;
	for (part = 0; part < 4; part++)
	{
		int const value = st->mux[part] ? port_mix_choose(p, alpha, ab[part], cd[part]) :
			port_mix_add(p->m, ab[part], cd[part]);
		sum[part] = port_mix_scale(p->m, st, part, value);
	}
}

/* Write only the enabled components, in the stage's register order. */
static inline __attribute__((always_inline)) void port_mix_write_results(struct port_mix_program *p,
	struct port_plan_stage const *st, int const ab[4], int const cd[4], int const sum[4])
{
	int w, part;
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
}

/* Build one combiner stage's products, sum or selection and update the
   registers it writes. Return 1 if the stage passes the input and output
   checks. Return 0 if the draw needs the four-pixel combiners.
   The caller also checks m->failed for lack of space. */
static int port_mix_stage(struct port_mix_program *p, struct port_plan_stage const *st)
{
	struct port_mix *m = p->m;
	int ab[4] = { 0 }, cd[4] = { 0 }, sum[4] = { 0 }, part;
	if (!port_code_stage_valid(st, PORT_MIX_REGISTERS))
		return 0;
	port_mix_build_products(p, st, ab, cd);
	if (st->need_sum)
		port_mix_build_sum(p, st, ab, cd, sum);
	for (part = 0; part < 4; part++)
	{
		if (st->need_ab && st->keep_ab)
			ab[part] = port_mix_scale(m, st, part, ab[part]);
		if (st->need_cd && st->keep_cd)
			cd[part] = port_mix_scale(m, st, part, cd[part]);
	}
	port_mix_write_results(p, st, ab, cd, sum);
	return 1;
}

/* Return a reference to one component of final combiner input k.
   The input can use the supplied sum of V1 and R0 or the product ef
   of inputs E and F. Follow port_span_final_input for the bounds
   and inversion. */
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
	return in.invert ? port_mix_one_minus(m, x) : x;
}

/* Builds references to the final red, green, blue and alpha values in out.
   It follows the final combiner in port_span_combine.
   Returns 1 for valid inputs and 0 for an invalid slot or alpha lane.
   The caller also checks m->failed for lack of space. */
static int port_mix_final(struct port_mix_program *p, int out[4])
{
	struct port_pixel_plan const *plan = p->plan;
	struct port_mix *m = p->m;
	int part, x;
	if (!port_code_final_inputs_valid(plan))
		return 0;
	for (part = 0; part < 3; part++)
	{
		int sum = 0, ef = 0;
		if (plan->needs_ef)
			ef = port_mix_multiply(m, port_mix_final_input(p, PORT_FINAL_E, part, 0, 0),
				port_mix_final_input(p, PORT_FINAL_F, part, 0, 0));
		if (plan->needs_sum)
		{
			int v1 = port_mix_clamp(m, p->s[PORT_REG_V1][part], 0.0f, 1.0f);
			int r0 = port_mix_clamp(m, p->s[PORT_REG_R0][part], 0.0f, 1.0f);
			if (plan->v1_invert)
				v1 = port_mix_one_minus(m, v1);
			if (plan->r0_invert)
				r0 = port_mix_one_minus(m, r0);
			sum = port_mix_add(m, v1, r0);
			if (plan->sum_clamp)
				sum = port_mix_clamp(m, sum, 0.0f, 1.0f);
		}
		x = port_mix_final_input(p, PORT_FINAL_D, part, sum, ef);
		if (plan->abc_known)
			x = port_mix_add(m, x, port_mix_number(m, plan->span_abc[part][0]));
		else
		{
			int a = port_mix_final_input(p, PORT_FINAL_A, part, sum, ef);
			int b = port_mix_final_input(p, PORT_FINAL_B, part, sum, ef);
			int c = port_mix_final_input(p, PORT_FINAL_C, part, sum, ef);
			x = port_mix_add(m, x, port_mix_add(m, port_mix_multiply(m, a, b),
				port_mix_multiply(m, port_mix_one_minus(m, a), c)));
		}
		out[part] = port_mix_clamp(m, x, 0.0f, 1.0f);
	}
	x = port_mix_clamp(m, port_mix_slot(p, plan->g_slot, plan->g_lane), 0.0f, 1.0f);
	if (plan->g_invert)
		x = port_mix_one_minus(m, x);
	out[3] = port_mix_clamp(m, x, 0.0f, 1.0f);
	return 1;
}

/* Appends the steps that make value AT and all it needs, each value after
   those it is made from. Of a and b the one that needs more registers comes
   first, then c for PICK. Constants, inputs and values that already have a
   step add none. */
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

/* Record the indices of the values this step reads in operand_indices
   and return their count. An output step reads one value. BIT reads the rounded
   alpha, the bit mask and zero for the comparison. PICK reads the
   mask and both products. Other calculations read two values. */
static int port_mix_operands(struct port_mix const *m, struct port_mix_step const *step, int operand_indices[3])
{
	struct port_mix_value const *v = &m->v[step->value];
	if (step->part >= 0)
	{
		operand_indices[0] = step->value;
		return 1;
	}
	operand_indices[0] = v->a;
	operand_indices[1] = v->b;
	operand_indices[2] = v->c;
	return v->op == PORT_MIX_BIT || v->op == PORT_MIX_PICK ? 3 : 2;
}

/* Reserves a free slot for a kept value. If all slots are taken, it sets
   m->failed and returns 0. Slot 0 is also a valid result. */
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

/* Sets the next reader of each of STEP's operands.
   The list writer calls this function before writing a calculation
   and after writing an output instruction. The machine code writer
   calls it after each step, which can take several instructions.
   An operand that no later step reads gives up its register and its kept
   slot. */
static void port_mix_let_go(struct port_mix *m, struct port_mix_step const *step,
	int const operand_indices[3], int operands)
{
	int k;
	for (k = 0; k < operands; k++)
	{
		struct port_mix_value *o = &m->v[operand_indices[k]];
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

#include "graphics_combiners_eight_list.h"
#if PORT_CODE_HOST
#include "graphics_combiners_eight_code.h"
#endif

/* Build references to the initial register values. Use constants where
   the plan knows the values and inputs for the components that
   PORT_W(shade_of) in graphics_pixel_lanes.h supplies at run time.
   Start the other components at zero and take R0's alpha from texture
   stage 0. The ranges tell port_mix_clamp which bounds it can omit.
   Texture components come from bytes or shadow comparisons with weights
   from 0 to 1, from coordinates limited to that range, or from zero
   outside a cube map. A pair's signed components can fall below zero. */
static void port_mix_inputs(struct port_mix_program *p, DWORD const *modes)
{
	struct port_mix *m = p->m;
	struct port_pixel_plan const *plan = p->plan;
	int slot, part;
	DWORD stage;
	for (slot = 0; slot < PORT_MIX_REGISTERS; slot++)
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
			int const texel = modes[stage] != PORT_MODE_COORDINATES;
			int read = texel && part && part < t->gray ? 0 : part;
			float const low = texel && (t->signs >> read & 1) ? PORT_MIX_LEAST_SIGNED : 0.0f;
			slot = PORT_REG_T0 + (int)stage;
			if (plan->alike & (1u << stage))
				p->s[slot][part] = port_mix_number(m, plan->alike_value[stage][part]);
			else if (part == 3 && t->alpha_one && (modes[stage] == PORT_MODE_FLAT ||
				modes[stage] == PORT_MODE_VOLUME || modes[stage] == PORT_MODE_DOT_FLAT))
				p->s[slot][part] = port_mix_number(m, 1.0f);
			else
				p->s[slot][part] = port_mix_value_of(m, PORT_MIX_INPUT, 4 * slot + read, 0, 0, 0.0f, low, 1.0f);
		}
	}
	p->s[PORT_REG_R0][3] = p->s[PORT_REG_T0][3];
}

/* Builds the draw's program in M: its values, and the steps that make and
   store the four output parts, in order. Returns 1, or 0 when the draw is
   left to the four-pixel combiners. */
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
		int at = port_mix_resolve_negation(m, out[part]) >> 1;
		port_mix_order(m, at);
		m->steps[m->step_count].value = (short)at;
		m->steps[m->step_count++].part = (short)part;
	}
	return !m->failed;
}

/* what a program is besides its bytes: how many there are from the region's
   start, where machine code starts among them, the parts of the textures and
   the colors it reads. BYTES 0: the draw is left to the four-pixel way */
struct port_mix_made
{
	unsigned bytes, start, reads[PORT_TEXTURE_STAGES], vertex_color_mask;
};

/* Record when each value is read so the writers can reuse registers
   and memory slots. Walk backward so each step's after[k] names the
   next step that reads operand k. At the end, each value's next names
   its first use. PORT_MIX_NEVER means there is no such use.
   Set the home of each input the steps read and record which texture components and
   color registers the program reads. */
static void port_mix_lives(struct port_mix *m, struct port_mix_made *made)
{
	int i, k;
	for (i = m->step_count; i-- > 0; )
	{
		int operand_indices[3], operands = port_mix_operands(m, &m->steps[i], operand_indices);
		for (k = 0; k < operands; k++)
			m->steps[i].after[k] = m->v[operand_indices[k]].next;
		for (k = 0; k < operands; k++)
		{
			struct port_mix_value *v = &m->v[operand_indices[k]];
			int slot = v->a >> 2;
			v->next = i;
			if (v->op != PORT_MIX_INPUT || v->home >= 0)
				continue;
			v->home = v->a;
			if (slot >= PORT_REG_T0 && slot < PORT_REG_T0 + PORT_TEXTURE_STAGES)
				made->reads[slot - PORT_REG_T0] |= 1u << (v->a & 3);
			else
				made->vertex_color_mask |= 1u << slot;
		}
	}
}

/* the forms a program is written in: the list, code for eight lanes, code
   for four that runs twice */
enum { PORT_MIX_LIST, PORT_MIX_CODE, PORT_MIX_CODE_TWICE };

/* Write the eight-pixel program into region, leaving made->bytes zero for a four-pixel fallback. */
static void port_mix_make(struct port_pixel_plan const *plan, DWORD const *modes, unsigned char *region, size_t bytes,
	struct port_mix_made *made, int form)
{
	struct port_mix m;
	memset(made, 0, sizeof(*made));
	if (!port_mix_put_down(&m, plan, modes))
		return;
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
}

#include "graphics_combiners_eight_kept.h"

enum { PORT_MIX_RGB = 7, PORT_MIX_ALPHA = 8, PORT_MIX_RGBA = PORT_MIX_RGB | PORT_MIX_ALPHA };

/* Tells the plan which parts of the textures and which vertex colors the
   program reads. Keep texture parts needed by other stages or alpha kill too. */
static void port_mix_reads(struct port_pixel_plan *plan, struct port_mix_made const *made)
{
	DWORD stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture *t = &plan->textures[stage];
		int const gray = t->gray == 4 ? PORT_MIX_RGBA : t->gray == 3 ? PORT_MIX_RGB : 0;
		t->parts = (int)made->reads[stage] | t->fed;
		t->held = t->parts | (t->alpha_one ? PORT_MIX_ALPHA : 0);
		/* A bump can need green and blue alone. Copy red only when a reader needs the gray. */
		if (t->parts & gray)
		{
			t->parts |= 1;
			t->held |= gray;
		}
		else
			t->gray = 0;
		t->own = port_wide_own(t);
	}
	if (!(made->vertex_color_mask & (1u << PORT_REG_V0)))
		plan->wide_reads &= ~PORT_WIDE_READS_V0;
	if (!(made->vertex_color_mask & (1u << PORT_REG_V1)))
		plan->wide_reads &= ~PORT_WIDE_READS_V1;
}

/* Puts the draw's program for eight pixels into REGION, copied from the kept
   ones or written now. Returns the address of its first instruction or list
   step, or NULL when the draw is left to the four-pixel combiners. */
static void *port_mix_of(struct port_pixel_plan *plan, DWORD const *modes, unsigned char *region, size_t bytes, int form)
{
	struct port_mix_key key;
	struct port_mix_set *set;
	struct port_mix_made made;
	uint32_t hash = 0;
	unsigned i;
	port_mix_key_of(&key, plan, modes, form);
	for (i = 0; i < key.count; i++)
		hash = (hash << 5 | hash >> 27) * 0x9e3779b1u + key.word[i];
	hash ^= hash >> 15;
	set = &port_mix_kept[hash % PORT_MIX_KEPT_SETS];
	__atomic_add_fetch(&port_mix_kept_asked, 1, __ATOMIC_RELAXED);
	if (port_mix_find(set, &key, hash, region, &made))
	{
#if PORT_CODE_HOST
		if (made.bytes && form != PORT_MIX_LIST)
			port_mix_moved(region, made.start);
#endif
		__atomic_add_fetch(&port_mix_kept_found, 1, __ATOMIC_RELAXED);
		if (port_pixel_wide_mode() == PORT_PIXEL_WIDE_CHECK)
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

/* Install the draw's eight-pixel program in plan->code_eight as machine
   code or in plan->steps as a list of instructions. Return 1 if either
   is ready. Otherwise return 0 with both pointers NULL. The draw uses
   the four-pixel combiners if it uses spans, or shades one pixel at a time. */
int port_plan_eight_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	plan->code_eight = NULL;
	plan->steps = NULL;
	if (!plan->wide || port_form() == PORT_FORM_FOUR || port_pixel_code_mode() == PORT_PIXEL_CODE_CHECK)
		return 0;
#if PORT_CODE_HOST
	{
		unsigned char *region = port_pixel_code_mode() ? port_code_region(plan) : NULL;
		if (region)
		{
			plan->code_eight = (void (*)(void *, void *))port_mix_of(plan, state->texture_modes,
				region + PORT_CODE_FOUR_BYTES, PORT_CODE_REGION_BYTES - PORT_CODE_FOUR_BYTES,
				port_form() == PORT_FORM_HALVES ? PORT_MIX_CODE_TWICE : PORT_MIX_CODE);
			if (plan->code_eight && port_pixel_wide_mode() != PORT_PIXEL_WIDE_CHECK)
				__atomic_add_fetch(&port_code_draws_all, 1, __ATOMIC_RELAXED);
			return plan->code_eight != NULL;
		}
	}
#endif
	plan->steps = port_mix_of(plan, state->texture_modes, (unsigned char *)port_mix_lists[port_plan_place(plan)],
		sizeof(port_mix_lists[0]), PORT_MIX_LIST);
	return plan->steps != NULL;
}
