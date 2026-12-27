/* port/graphics/graphics_combiners_eight.c: compile a draw's register
   combiners into a colour program for eight pixels at once. Cache the
   program for later draws.

   port_mix_put_down builds the values the four output parts depend on.
   It shares identical calculations across parts and stages and drops
   unused results. It also:
   - tracks each value's range to omit redundant bounds. Texture parts,
     vertex colors and fog start in [0, 1], a pair's signed parts in
     [PORT_MIX_LEAST_SIGNED, 1]. Bounds pass NaNs through.
   - evaluates constant expressions, drops additions of 0 and products
     with 1, and turns addition of a negated value into subtraction.

   These shortcuts can change the sign of zero or the sign and payload
   of a NaN. Neither affects the remaining arithmetic, the alpha test,
   the blend or the output bytes. Multiplication by 0 stays when the
   other factor might be infinite or NaN.

   port_mix_write_code emits machine code for 32-bit x86. It keeps values
   needed soon in eight registers and stores the rest beside the span's
   registers. When machine code is unavailable or disabled,
   port_mix_write_list writes steps for PORT_W(steps) in graphics_pixel_lanes.h.
   The list keeps intermediate results between steps beside the span's registers.

   port_mix_reads records which texture parts and vertex colours the
   program needs so the sampler and rasteriser can skip unused inputs. */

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

#define PORT_MIX_VALUES 700
#define PORT_MIX_TABLE 1024
#define PORT_MIX_NEVER 0x7fffffff
#define PORT_MIX_NUMBERS 60
#define PORT_MIX_LEAST_SIGNED (-256.0f / 255.0f)   /* the byte 0x80 of a pair's signed part (port_pair_part) */

/* A value records its operation, operands and range. Operand a holds
   the bound for LEAST and MOST. need estimates the registers required
   to compute the value. seen marks values already ordered into steps.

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
	short value, part;     /* the value to make, or (part 0 to 3) the colour's part to store */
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
   The low bit of a reference means negation. Constants carry their own sign.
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
	int k, turn;
	port_mix_order_operands(m, &x, &y);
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
static int port_mix_one_minus(struct port_mix *m, int x)
{
	return port_mix_add(m, port_mix_negate(m, x), port_mix_number(m, 1.0f));
}

enum { PORT_MIX_REGISTERS = PORT_PLAN_C0(0) };  /* constants follow the writable registers */

/* the draw's program while it is put down: the values in the span's
   sixteen registers */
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

/* Round the incoming R0 alpha times 255 by adding and subtracting 2^23. */
static inline __attribute__((always_inline)) int port_mix_round_alpha(struct port_mix_program *p)
{
	struct port_mix *m = p->m;
	int alpha = port_mix_multiply(m, port_mix_clamp(m, p->s[PORT_REG_R0][3], 0.0f, 1.0f),
		port_mix_number(m, 255.0f));
	alpha = port_mix_add(m, alpha, port_mix_number(m, 8388608.0f));
	return port_mix_whole(m, port_mix_add(m, alpha, port_mix_number(m, -8388608.0f)));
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

/* Select one product for a colour or alpha component, resolving constant alpha immediately. */
static inline __attribute__((always_inline)) int port_mix_choose(struct port_mix_program *p, int alpha, int ab, int cd)
{
	struct port_mix *m = p->m;
	uint32_t const bit = p->plan->mux_msb ? 0x80 : 1;
	struct port_mix_value const *a, *b;
	int x, y, mask;
	if (m->v[alpha >> 1].op == PORT_MIX_NUMBER)
		return ((unsigned)(int)m->v[alpha >> 1].number & bit) ? cd : ab;
	x = port_mix_whole(m, ab);
	y = port_mix_whole(m, cd);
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

/* Builds one combiner stage's products, sum or selection and updates the registers
   it writes. Returns 0 if the draw needs the four-pixel combiners. */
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
	enum { E, F, A, B, C, D };  /* order in plan->final */
	int part, x;
	if (!port_code_final_inputs_valid(plan))
		return 0;
	for (part = 0; part < 3; part++)
	{
		int sum = 0, ef = 0;
		if (plan->needs_ef)
			ef = port_mix_multiply(m, port_mix_final_input(p, E, part, 0, 0), port_mix_final_input(p, F, part, 0, 0));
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
		x = port_mix_final_input(p, D, part, sum, ef);
		if (plan->abc_known)
			x = port_mix_add(m, x, port_mix_number(m, plan->span_abc[part][0]));
		else
		{
			int a = port_mix_final_input(p, A, part, sum, ef), b = port_mix_final_input(p, B, part, sum, ef);
			int c = port_mix_final_input(p, C, part, sum, ef);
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

/* the values an output needs, each after those it is made from, the one
   of a and b that needs more registers first, then c for PICK */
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

/* Write the indices of the values this step reads into of and return
   their count. An output step reads one value. BIT reads the rounded
   alpha, the bit mask and zero for the comparison. PICK reads the
   mask and both products. Other calculations read two values. */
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

/* Appends a step for work and returns it with its other fields cleared.
   If the list is full, sets m->failed and returns the last step in the list. */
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

/* whether step I's value is read just once, by the next step, and that one makes a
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

/* Select a single instruction and locate its operands before considering a pair. */
static inline __attribute__((always_inline)) void port_mix_select_work(struct port_mix_list *list,
	struct port_mix_value const *v, struct port_mix_do *made)
{
	struct port_mix *m = list->m;
	int const first_number = m->v[v->a].op == PORT_MIX_NUMBER, second_number = m->v[v->b].op == PORT_MIX_NUMBER;
	switch (v->op)
	{
	case PORT_MIX_ADD:
	case PORT_MIX_MUL:
		if (v->op == PORT_MIX_ADD)
			made->work = second_number ? PORT_DO_ADD_NUMBER : PORT_DO_ADD;
		else
			made->work = second_number ? PORT_DO_MUL_NUMBER : PORT_DO_MUL;
		made->a = port_mix_vector(list, v->a);
		if (second_number)
			made->number = m->v[v->b].number;
		else
			made->b = port_mix_vector(list, v->b);
		break;
	case PORT_MIX_SUB:
		made->work = first_number ? PORT_DO_NUMBER_SUB : PORT_DO_SUB;
		made->a = port_mix_vector(list, first_number ? v->b : v->a);
		if (first_number)
			made->number = m->v[v->a].number;
		else
			made->b = port_mix_vector(list, v->b);
		break;
	case PORT_MIX_LEAST:
	case PORT_MIX_MOST:
		/* (the bound is the first of the two) */
		made->work = v->op == PORT_MIX_LEAST ? PORT_DO_LEAST : PORT_DO_MOST;
		made->a = port_mix_vector(list, v->b);
		made->number = m->v[v->a].number;
		break;
	case PORT_MIX_BIT:
		made->work = PORT_DO_BIT;
		made->a = port_mix_vector(list, v->a);
		made->number = m->v[v->b].number;
		break;
	default:
		made->work = PORT_DO_PICK;
		made->a = port_mix_vector(list, v->a);
		made->b = port_mix_vector(list, v->b);
		made->c = port_mix_vector(list, v->c);
		break;
	}
}

/* Fold a following add into the multiply if both use constants or both use vectors. */
static inline __attribute__((always_inline)) int port_mix_pair_add(struct port_mix_list *list,
	int i, struct port_mix_do *made)
{
	struct port_mix *m = list->m;
	struct port_mix_step const *step = &m->steps[i];
	struct port_mix_value const *sum;
	int const number = made->work == PORT_DO_MUL_NUMBER;
	int addend;
	if (!port_mix_leads_to(m, i, PORT_MIX_ADD))
		return 0;
	sum = &m->v[step[1].value];
	addend = sum->a == step->value ? sum->b : sum->a;
	if (number != (m->v[addend].op == PORT_MIX_NUMBER))
		return 0;
	made->work = number ? PORT_DO_MUL_ADD_NUMBER : PORT_DO_MUL_ADD;
	if (number)
		made->second = m->v[addend].number;
	else
		made->c = port_mix_vector(list, addend);
	return 1;
}

/* Combine an upper bound and the following lower bound when no other step needs the first result. */
static inline __attribute__((always_inline)) int port_mix_pair_bounds(struct port_mix const *m,
	int i, struct port_mix_do *made)
{
	struct port_mix_value const *lower;
	if (!port_mix_leads_to(m, i, PORT_MIX_MOST))
		return 0;
	lower = &m->v[m->steps[i + 1].value];
	made->work = PORT_DO_BOUNDS;
	made->second = m->v[lower->a].number;
	return 1;
}

/* Free the slots of inputs that this step reads for the last time. */
static inline __attribute__((always_inline)) void port_mix_release_inputs(struct port_mix *m,
	struct port_mix_step const *step)
{
	int of[3], operands = port_mix_operands(m, step, of);
	port_mix_let_go(m, step, of, operands);
}

/* A single instruction or a pair may reuse its inputs' slots for the result. */
static inline __attribute__((always_inline)) unsigned short port_mix_reuse_slots(struct port_mix_list *list, int i, int count)
{
	struct port_mix *m = list->m;
	struct port_mix_value *result = &m->v[m->steps[i + count - 1].value];
	port_mix_release_inputs(m, &m->steps[i]);
	if (count == 2)
		port_mix_release_inputs(m, &m->steps[i + 1]);
	m->kept &= ~list->lent;
	result->home = (short)port_mix_keep(m);
	return (unsigned short)(PORT_WIDE_REGISTERS + result->home);
}

/* Append one instruction and return the number of program steps it covers. */
static int port_mix_list_value(struct port_mix_list *list, int i)
{
	struct port_mix *m = list->m;
	struct port_mix_value const *v = &m->v[m->steps[i].value];
	struct port_mix_do made;
	int count = 1;
	memset(&made, 0, sizeof(made));
	port_mix_select_work(list, v, &made);
	if (v->op == PORT_MIX_MUL)
		count += port_mix_pair_add(list, i, &made);
	else if (v->op == PORT_MIX_LEAST)
		count += port_mix_pair_bounds(m, i, &made);
	made.into = port_mix_reuse_slots(list, i, count);
	*port_mix_do(list, made.work) = made;
	return count;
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

/* Each plan has its own instruction list. port_plan_place selects the
   list by the same index as the machine code region. The pool's plans
   come first. The last list serves a draw outside the queue. */
static struct port_mix_do port_mix_lists[PORT_PLAN_POOL + 1][PORT_MIX_DO_MOST];

#if PORT_CODE_HOST

/* ---- the program as machine code ---- */

/* Emits an AVX or SSE instruction's prefix and opcode. AVX encodes the first source
   register in the prefix when present. The caller passes -1 when it is absent.
   With twice, SSE operations with two sources use the destination as their first source.
   port_mix_place encodes the other operand relative to ecx for constants or eax for the span, or as a register. */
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
		port_code_u32_le(&m->code, (uint32_t)((size_t)v->home * sizeof(m->pool[0])));
	}
	else
	{
		port_code_byte(&m->code, 0x80 | r);
		port_code_u32_le(&m->code, (uint32_t)(v->op == PORT_MIX_INPUT ? (size_t)v->home * sizeof(m->pool[0]) :
			offsetof(struct port_wide_register, kept) + (size_t)v->home * sizeof(m->pool[0])));
	}
}

/* Chooses a register for a new value outside the keep mask, preferably an empty one.
   Otherwise it takes the register whose next use is farthest away, counting
   the distance three times for a value already in memory. */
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
		/* store best in kept[place] relative to eax */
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

/* a move from register FROM to register INTO, for the form whose operations write
   their first operand */
static void port_mix_copy(struct port_mix *m, int into, int from)
{
	port_mix_put(m, 0x28, 0, -1);
	port_code_byte(&m->code, 0xc0 | ((unsigned)into << 3) | (unsigned)from);
}

/* The next three write one step whose operands are the values OF; each gives the
   register its result is in. */

/* all ones where the bit is clear: vcvttps2dq, vpand, vpcmpeqd */
static int port_mix_write_bit(struct port_mix *m, int const of[3])
{
	int const into = port_mix_register(m, port_mix_held(m, of[0]) | port_mix_held(m, of[1]) | port_mix_held(m, of[2]));
	port_mix_put(m, 0x5b, 2, -1);
	port_mix_place(m, into, of[0]);
	port_mix_put(m, 0xdb, 1, into);
	port_mix_place(m, into, of[1]);
	port_mix_put(m, 0x76, 1, into);
	port_mix_place(m, into, of[2]);
	return into;
}

/* Select AB where the mask of[0] is all ones and CD where it is zero.
   AVX uses vblendvps into, CD, AB, mask. */
static int port_mix_write_pick(struct port_mix *m, int const of[3])
{
	unsigned keep = port_mix_held(m, of[0]) | port_mix_held(m, of[1]) | port_mix_held(m, of[2]);
	int const mask = port_mix_load(m, of[0], keep);
	int other, into, rest;
	keep |= 1u << mask;
	other = port_mix_load(m, of[2], keep);
	keep |= 1u << other;
	into = port_mix_register(m, keep);
	if (!m->twice)
	{
		port_code_byte(&m->code, 0xc4);
		port_code_byte(&m->code, 0xe3);
		port_code_byte(&m->code, 0x05 | ((~(unsigned)other & 15u) << 3));
		port_code_byte(&m->code, 0x4a);
		port_mix_place(m, into, of[1]);
		port_code_byte(&m->code, (unsigned)mask << 4);
		return into;
	}
	/* (the mask is all ones or 0, port_mix_write_bit's: its part of AB, and CD's
	   where it is clear) */
	rest = port_mix_register(m, keep | 1u << into);
	port_mix_copy(m, into, mask);
	port_mix_copy(m, rest, into);
	port_mix_put(m, 0x55, 0, -1);
	port_code_byte(&m->code, 0xc0 | (unsigned)rest << 3 | (unsigned)other);
	port_mix_put(m, 0x54, 0, -1);
	port_mix_place(m, into, of[1]);
	port_mix_put(m, 0x56, 0, -1);
	port_code_byte(&m->code, 0xc0 | (unsigned)into << 3 | (unsigned)rest);
	return into;
}

/* a sum, a difference, a product or a bound */
static int port_mix_write_arithmetic(struct port_mix *m, struct port_mix_step const *step, unsigned op, int const of[3])
{
	static unsigned char const codes[] = {
		[PORT_MIX_ADD] = 0x58, [PORT_MIX_SUB] = 0x5c, [PORT_MIX_MUL] = 0x59,
		[PORT_MIX_LEAST] = 0x5d, [PORT_MIX_MOST] = 0x5f
	};
	signed char before, after;
	unsigned keep;
	int x = of[0], y = of[1], first, into, k;
	if ((op == PORT_MIX_ADD || op == PORT_MIX_MUL) && m->v[x].held < 0 && m->v[y].held >= 0)
	{
		x = of[1];
		y = of[0];
	}
	first = port_mix_load(m, x, port_mix_held(m, y));
	/* the operands no later step reads give their registers up
	   before the result takes one */
	before = m->v[y].held;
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
	if (m->twice && before >= 0 && before != first)
		keep |= 1u << before;
	into = port_mix_register(m, keep);
	if (m->twice && into != first)
		port_mix_copy(m, into, first);
	after = m->v[y].held;
	port_mix_put(m, codes[op], 0, first);
	m->v[y].held = before;
	port_mix_place(m, into, y);
	m->v[y].held = after;
	return into;
}

/* the steps' code */
static void port_mix_write(struct port_mix *m)
{
	int i;
	for (i = 0; i < m->step_count && !m->failed; i++)
	{
		struct port_mix_step const *step = &m->steps[i];
		struct port_mix_value *v = &m->v[step->value];
		int of[3], operands = port_mix_operands(m, step, of);
		m->now = i;
		if (step->part >= 0)
		{
			/* vmovaps [edx + 32 * part], first */
			int const first = port_mix_load(m, of[0], 0);
			port_mix_put(m, 0x29, 0, -1);
			port_code_byte(&m->code, 0x42 | ((unsigned)first << 3));
			port_code_byte(&m->code, 32u * (unsigned)step->part);
		}
		else
		{
			int const into = v->op == PORT_MIX_BIT ? port_mix_write_bit(m, of) :
				v->op == PORT_MIX_PICK ? port_mix_write_pick(m, of) : port_mix_write_arithmetic(m, step, v->op, of);
			v->held = (signed char)into;
			m->in[into] = step->value;
		}
		port_mix_let_go(m, step, of, operands);
	}
}

/* port_mix_moved updates the address of the number pool after a cached
   program moves to another region. The pool starts at the new region.
   The first two instructions load the span's registers from [esp + 4]
   into eax and the output colors from [esp + 8] into edx. The next
   instruction loads ecx with the pool address. Its address field starts
   9 bytes from the first instruction. */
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

/* Write the constants and machine code into region. Set *start to the
   byte offset of the first instruction. Return the total bytes used,
   including the constants and padding, or 0 if the program does not fit.
   When twice is set, emit SSE4.1 code for four pixels. The caller runs
   it on the first half of each register and then on the second half. */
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
	port_code_u32_le(&m->code, 0x0424448bu);
	port_code_u32_le(&m->code, 0x0824548bu);
	port_code_byte(&m->code, 0xb9);
	port_code_u32_le(&m->code, (uint32_t)(uintptr_t)region);
	port_mix_write(m);
	/* ret, with vzeroupper first for AVX */
	if (twice)
		port_code_byte(&m->code, 0xc3);
	else
		port_code_u32_le(&m->code, 0xc377f8c5u);
	return m->failed || m->code.failed ? 0 : (unsigned)(m->code.at - region);
}

#endif

/* Texture modes that affect which components the program needs (port_pixel_run_stage). */
enum
{
	PORT_MIX_PROJECT_2D = 1,
	PORT_MIX_VOLUME = 2,
	PORT_MIX_COORDINATES = 4,
	PORT_MIX_DOT_2D = 9
};

/* Build references to the initial register values that port_wide8_span
   supplies. Their ranges tell port_mix_clamp which bounds it can omit.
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
			int const texel = modes[stage] != PORT_MIX_COORDINATES;
			int read = texel && part && part < t->grey ? 0 : part;
			float const low = texel && (t->signs >> read & 1) ? PORT_MIX_LEAST_SIGNED : 0.0f;
			slot = PORT_REG_T0 + (int)stage;
			if (plan->alike & (1u << stage))
				p->s[slot][part] = port_mix_number(m, plan->alike_value[stage][part]);
			else if (part == 3 && t->alpha_one && (modes[stage] == PORT_MIX_PROJECT_2D ||
				modes[stage] == PORT_MIX_VOLUME || modes[stage] == PORT_MIX_DOT_2D))
				p->s[slot][part] = port_mix_number(m, 1.0f);
			else
				p->s[slot][part] = port_mix_value_of(m, PORT_MIX_INPUT, 4 * slot + read, 0, 0, 0.0f, low, 1.0f);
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

/* Record when each value is read so the writers can reuse registers
   and memory slots. Walk backward so each step's after[k] names the
   next step that reads operand k. At the end, each value's next names
   its first use. PORT_MIX_NEVER means there is no such use.
   Set each input's home and record which texture components and
   color registers the program reads. */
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

/* Cache compiled programs across draws. The key records the draw's inputs to
   port_mix_make, including constants by value, but omits the program form
   and region size. A lookup compares the full key and skips entries
   another thread holds.

   An entry with zero bytes records a draw that needs the four-pixel
   combiners. HALO2_PORT_PIXEL_WIDE=check rebuilds each cache hit and
   compares both the program bytes and the description in port_mix_made. */
#define PORT_MIX_KEPT_SETS 128
#define PORT_MIX_KEPT_WAYS 2
#define PORT_MIX_KEY_WORDS 1022
#define PORT_MIX_KEPT_BYTES 8128

struct port_mix_kept
{
	int busy;
	unsigned words;
	uint32_t hash;
	struct port_mix_made made;
	uint32_t key[PORT_MIX_KEY_WORDS];
	unsigned char bytes[PORT_MIX_KEPT_BYTES];
};

struct port_mix_set
{
	struct port_mix_kept entries[PORT_MIX_KEPT_WAYS];
	/* Replace the entry opposite the last hit or insertion, starting with entry zero.
	   Threads holding different entries can update this hint concurrently. */
	unsigned replace;
};

static struct port_mix_set port_mix_kept[PORT_MIX_KEPT_SETS];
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
static inline __attribute__((always_inline)) void port_mix_key_slot(struct port_mix_key *k,
	struct port_pixel_plan const *plan, unsigned slot, unsigned part)
{
	port_mix_key_word(k, slot << 8 | part);
	if (slot >= PORT_MIX_REGISTERS && slot < PORT_PLAN_SLOTS && part < 4)
		port_mix_key_number(k, plan->constants[slot][part]);
}

/* Append the stage count, draw flags and fog colour. */
static inline __attribute__((always_inline)) void port_mix_append_draw_flags(struct port_mix_key *k,
	struct port_pixel_plan const *plan)
{
	int part;
	port_mix_key_word(k, plan->count);
	port_mix_key_word(k, plan->wide_zero);
	port_mix_key_word(k, (uint32_t)!!plan->fog | (uint32_t)!!plan->mux_msb << 1 | (uint32_t)!!plan->needs_ef << 2 |
		(uint32_t)!!plan->needs_sum << 3 | (uint32_t)!!plan->v1_invert << 4 | (uint32_t)!!plan->r0_invert << 5 |
		(uint32_t)!!plan->sum_clamp << 6 | (uint32_t)!!plan->abc_known << 7 | (uint32_t)!!plan->g_invert << 8);
	for (part = 0; part < 4; part++)
		port_mix_key_number(k, plan->fog_color[part]);
}

/* Append the modes and sample properties of textures the program may read. */
static inline __attribute__((always_inline)) void port_mix_append_textures(struct port_mix_key *k,
	struct port_pixel_plan const *plan, DWORD const *modes)
{
	DWORD i;
	int part;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
		if (!(plan->wide_zero & (1u << (PORT_REG_T0 + i))))
		{
			port_mix_key_word(k, modes[i] | (plan->alike & (1u << i) ? 0x100u : 0));
			port_mix_key_word(k, (uint32_t)plan->textures[i].grey << 1 | (uint32_t)!!plan->textures[i].alpha_one |
				(uint32_t)plan->textures[i].signs << 4);
			for (part = 0; part < 4 && (plan->alike & (1u << i)); part++)
				port_mix_key_number(k, plan->alike_value[i][part]);
		}
}

/* Append the inputs, products, scales and writes of each stage in order. */
static inline __attribute__((always_inline)) void port_mix_append_stages(struct port_mix_key *k,
	struct port_pixel_plan const *plan)
{
	DWORD i;
	int j, part;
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
}

/* Append the alpha source and the final combiner inputs, including known colours. */
static inline __attribute__((always_inline)) void port_mix_append_final(struct port_mix_key *k,
	struct port_pixel_plan const *plan)
{
	int j, part;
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

/* Build the key in the order used to hash and compare cached programs. */
static void port_mix_key_of(struct port_mix_key *k, struct port_pixel_plan const *plan, DWORD const *modes)
{
	k->count = 0;
	port_mix_append_draw_flags(k, plan);
	port_mix_append_textures(k, plan, modes);
	port_mix_append_stages(k, plan);
	port_mix_append_final(k, plan);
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

/* Looks up the key and copies the saved description into made and any
   program bytes into region. Returns 1 for a hit and 0 for a miss.
   A hit with made->bytes equal to 0 means the draw needs the four-pixel
   combiners. */
static int port_mix_find(struct port_mix_set *set, struct port_mix_key const *key, uint32_t hash, unsigned char *region,
	struct port_mix_made *made)
{
	int i, found = 0;
	for (i = 0; i < PORT_MIX_KEPT_WAYS && key->count < PORT_MIX_KEY_WORDS && !found; i++)
	{
		struct port_mix_kept *entry = &set->entries[i];
		int expected = 0;
		if (!__atomic_compare_exchange_n(&entry->busy, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
			continue;
		if (entry->words == key->count && entry->hash == hash &&
			!memcmp(entry->key, key->word, key->count * sizeof(key->word[0])))
		{
			*made = entry->made;
			memcpy(region, entry->bytes, made->bytes);
			__atomic_store_n(&set->replace, 1 - i, __ATOMIC_RELAXED);
			found = 1;
		}
		__atomic_store_n(&entry->busy, 0, __ATOMIC_RELEASE);
	}
	return found;
}

/* Keep the new program if it fits and the replacement entry is free. */
static void port_mix_remember(struct port_mix_set *set, struct port_mix_key const *key, uint32_t hash,
	unsigned char const *region, struct port_mix_made const *made)
{
	unsigned const index = __atomic_load_n(&set->replace, __ATOMIC_RELAXED);
	struct port_mix_kept *into = &set->entries[index];
	int expected = 0;
	if (key->count >= PORT_MIX_KEY_WORDS || made->bytes > PORT_MIX_KEPT_BYTES ||
		!__atomic_compare_exchange_n(&into->busy, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
		return;
	into->words = key->count;
	into->hash = hash;
	into->made = *made;
	memcpy(into->key, key->word, key->count * sizeof(key->word[0]));
	memcpy(into->bytes, region, made->bytes);
	__atomic_store_n(&set->replace, 1 - index, __ATOMIC_RELAXED);
	__atomic_store_n(&into->busy, 0, __ATOMIC_RELEASE);
}

/* the check: a kept program written again and compared, leaving the new
   program and description in place */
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

enum { PORT_MIX_RGB = 7, PORT_MIX_ALPHA = 8, PORT_MIX_RGBA = PORT_MIX_RGB | PORT_MIX_ALPHA };

/* the parts of the textures and the colours that a program reads, told to
   the plan, whose reads leave the others out */
static void port_mix_reads(struct port_pixel_plan *plan, struct port_mix_made const *made)
{
	DWORD stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture *t = &plan->textures[stage];
		t->parts = (int)made->reads[stage] | t->fed;
		t->held = t->parts | (t->alpha_one ? PORT_MIX_ALPHA : 0) |
			(t->grey == 4 ? PORT_MIX_RGBA : t->grey == 3 ? PORT_MIX_RGB : 0);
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
	struct port_mix_set *set;
	struct port_mix_made made;
	uint32_t hash = 0;
	unsigned i;
	port_mix_key_of(&key, plan, modes);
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
   is ready. Return 0 with both pointers NULL when the draw uses the
   four-pixel combiners. */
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
