/* port/macos/graphics/vertex_code_arm64.h: a vertex program's plan in rows as the Mac's own instructions (ARM64), the
   counterpart of the x86 writer in port/graphics/graphics_program.c, which includes this file in its place.

   As there, the code is straight-line code for one group of four vertices, run for each group of the block in turn. The
   program is first put into a list of values, each made once (a register's part is a name for a value, so moves,
   swizzles and repeated operands cost nothing, and a value nothing reads is not made). The host has 32 vector registers:
   30 hold values, the one needed furthest ahead giving up its place first. Only the output parts a vertex's result
   reads are written back to the rows.

   The values are the loops', bit for bit, wherever no number is "not a number" (NaN): the same single-precision
   operations on the same operands in the same order (no fused multiply-add, no estimate instructions; fdiv and fsqrt,
   compare and select for the minimum and maximum). Where one is, the loops' product of 0 and a NaN or an infinity is 0
   and their NaNs keep x86's bits, so the block must be run again by the loops: every product or sum that anything but
   another product or sum reads is taken into a running maximum (a NaN stays in it), and the code ends with a signalling
   compare of it, which sets the processor's invalid-operation flag; port_row_code_run_whole asks that flag, as on x86.

   Included after the kept-program table and PORT_ROW_* and before port_row_code_find. */

#include <libkern/OSCacheControl.h>
#include <sys/mman.h>
#include <unistd.h>

/* ---- the memory: written, then made runnable, never both at once ---- */

static void *port_row_code_pages(size_t length)
{
	void *at = mmap(NULL, length, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
	return at == MAP_FAILED ? NULL : at;
}

static int port_row_code_pages_run(void *at, size_t length, int run)
{
	uintptr_t const page = (uintptr_t)getpagesize();
	uintptr_t const first = (uintptr_t)at & ~(page - 1), end = ((uintptr_t)at + length + page - 1) & ~(page - 1);
	if (mprotect((void *)first, end - first, run ? PROT_READ | PROT_EXEC : PROT_READ | PROT_WRITE))
		return -1;
	if (run)
		sys_icache_invalidate(at, length);
	return 0;
}

/* ---- the list of values ---- */

enum
{
	PORT_V_LOAD,                        /* a row of the group (imm) */
	PORT_V_ZERO, PORT_V_ONE,
	PORT_V_BITS,                        /* the same 32 bits (imm) in every lane */
	PORT_V_CONSTANT,                    /* a constant's four floats (imm) */
	PORT_V_DUP,                         /* lane imm of a in every lane */
	PORT_V_MUL, PORT_V_MUL_LANE,        /* a * b; a * b's lane imm */
	PORT_V_ADD, PORT_V_NEG, PORT_V_ABS, PORT_V_DIV, PORT_V_SQRT,
	PORT_V_GT, PORT_V_GE,               /* a > b, a >= b, all bits or none */
	PORT_V_AND, PORT_V_XOR,
	PORT_V_SELECT,                      /* a's bits where set: b, else c */
	PORT_V_ROW_AT,                      /* the constant at imm + the address in lane b of a */
	PORT_V_TRN1S, PORT_V_TRN2S, PORT_V_TRN1D, PORT_V_TRN2D,
	PORT_V_CALL,                        /* scalar operation imm (5 to 7) on the parts a, b, c, d; no value of its own */
	PORT_V_RESULT                       /* part imm of the call a's result */
};

#define PORT_V_MOST 12000
#define PORT_V_REGISTERS 30
#define PORT_V_NAN 30                   /* the two running maxima */
#define PORT_V_STORES 64

struct port_value
{
	unsigned char op, live, check, home;    /* check: taken into the maxima; home: its spill slot holds it */
	int a, b, c, d, imm;
	int slot, reg;                          /* -1: none */
	int use_first, use_at;                  /* its uses' places in order: the next one's number */
};

struct port_values
{
	struct port_value v[PORT_V_MOST];
	int count, refused;
	int hash[2 * PORT_V_MOST];
	int store_value[PORT_V_STORES], store_row[PORT_V_STORES], store_after[PORT_V_STORES], stores;
	int uses[6 * PORT_V_MOST], use_end[PORT_V_MOST];
	/* the code */
	uint32_t *at, *end;
	int held[PORT_V_REGISTERS];             /* the value in each register, -1 none */
	int pinned[PORT_V_REGISTERS];
	int slots;
	unsigned checks;
	unsigned char kept_row[PORT_ROWS];      /* rows written back: their first value cannot be loaded again */
};

static struct port_values port_values;

/* what each operation reads */
static int port_value_operands(struct port_value const *v, int operands[4])
{
	switch (v->op)
	{
	case PORT_V_LOAD: case PORT_V_ZERO: case PORT_V_ONE: case PORT_V_BITS: case PORT_V_CONSTANT:
		return 0;
	case PORT_V_DUP: case PORT_V_NEG: case PORT_V_ABS: case PORT_V_SQRT: case PORT_V_ROW_AT: case PORT_V_RESULT:
		operands[0] = v->a;
		return 1;
	case PORT_V_SELECT:
		operands[0] = v->a, operands[1] = v->b, operands[2] = v->c;
		return 3;
	case PORT_V_CALL:
		operands[0] = v->a, operands[1] = v->b, operands[2] = v->c, operands[3] = v->d;
		return 4;
	default:
		operands[0] = v->a, operands[1] = v->b;
		return 2;
	}
}

static int port_value_make(int op, int a, int b, int c, int d, int imm)
{
	struct port_values *p = &port_values;
	unsigned const size = 2 * PORT_V_MOST;
	unsigned at = ((unsigned)op * 0x9e3779b1u + (unsigned)a * 0x85ebca6bu + (unsigned)b * 0xc2b2ae35u +
		(unsigned)c * 0x27d4eb2fu + (unsigned)d * 0x165667b1u + (unsigned)imm * 0x01000193u) % size;
	struct port_value *v;
	for (; p->hash[at]; at = (at + 1) % size)
	{
		v = &p->v[p->hash[at] - 1];
		if (v->op == op && v->a == a && v->b == b && v->c == c && v->d == d && v->imm == imm)
			return p->hash[at] - 1;
	}
	if (p->count == PORT_V_MOST)
	{
		p->refused = 1;
		return 0;
	}
	v = &p->v[p->count];
	memset(v, 0, sizeof(*v));
	v->op = (unsigned char)op;
	v->a = a, v->b = b, v->c = c, v->d = d, v->imm = imm;
	p->hash[at] = p->count + 1;
	return p->count++;
}

static int port_v0(int op, int imm) { return port_value_make(op, 0, 0, 0, 0, imm); }
static int port_v1(int op, int a, int imm) { return port_value_make(op, a, 0, 0, 0, imm); }
static int port_v2(int op, int a, int b) { return port_value_make(op, a, b, 0, 0, 0); }

/* a product: by a lane of a constant where one side is such a lane spread */
static int port_v_mul(int a, int b)
{
	struct port_value const *x = &port_values.v[a], *y = &port_values.v[b];
	if (y->op == PORT_V_DUP)
		return port_value_make(PORT_V_MUL_LANE, a, y->a, 0, 0, y->imm);
	if (x->op == PORT_V_DUP)
		return port_value_make(PORT_V_MUL_LANE, b, x->a, 0, 0, x->imm);
	return port_v2(PORT_V_MUL, a, b);
}

/* ---- the program as values ---- */

/* the rows' values as the steps go: temporaries 0 to 63, outputs 64 to 127 (temporary 12 is output 0), -1 the
   row's first value */
struct port_state
{
	int row[2 * 64];
	int address;
};

static int port_state_row(int row) { return row >= 48 && row < 52 ? PORT_ROW_OUTPUT + row - 48 : row; }

static int port_state_read(struct port_state const *s, int row)
{
	row = port_state_row(row);
	return s->row[row] >= 0 ? s->row[row] : port_v0(PORT_V_LOAD, row);
}

/* an operand's part, its place among the rows as the plan has it (bytes) */
static int port_step_part(struct port_state const *s, unsigned short const place, int const negated,
	int const constant[4])
{
	int const row = place / PORT_ROW_PLACE(1);
	int value;
	if (row < PORT_ROW_INPUT)
		value = port_state_read(s, row);
	else if (row < PORT_ROW_CONSTANT)
		value = port_v0(PORT_V_LOAD, row);
	else if (row < PORT_ROW_ZERO)
		value = constant[row - PORT_ROW_CONSTANT];
	else
		value = port_v0(PORT_V_ZERO, 0);
	return negated ? port_v1(PORT_V_NEG, value, 0) : value;
}

static void port_values_from_plan(struct port_state *s, int count)
{
	int k, i, l;
	for (i = 0; i < 2 * 64; i++)
		s->row[i] = -1;
	s->address = port_v0(PORT_V_ZERO, 0);
	for (k = 0; k < count && !port_values.refused; k++)
	{
		struct port_row_step const *step = &port_row_steps[k];
		int constant[4], a[4], b[4], c[4], vector[4], scalar[4];
		int const negate_a = _mm_movemask_ps(step->sign[0]) != 0, negate_b = _mm_movemask_ps(step->sign[1]) != 0,
			negate_c = _mm_movemask_ps(step->sign[2]) != 0;
		int const zero = port_v0(PORT_V_ZERO, 0), one = port_v0(PORT_V_ONE, 0);
		unsigned const parts = step->vector_parts, want = step->scalar_parts;
		for (i = 0; i < 4; i++)
			constant[i] = vector[i] = scalar[i] = zero;
		if (step->constant == 1 && step->constant_index >= 0 && step->constant_index < PORT_VERTEX_CONSTANTS)
		{
			int const row = port_v0(PORT_V_CONSTANT, (int)step->constant_index);
			for (i = 0; i < 4; i++)
				constant[i] = port_v1(PORT_V_DUP, row, i);
		}
		else if (step->constant == 2)
		{
			int lane[4], t[4];
			for (l = 0; l < 4; l++)
				lane[l] = port_value_make(PORT_V_ROW_AT, s->address, l, 0, 0, (int)step->constant_index);
			t[0] = port_v2(PORT_V_TRN1S, lane[0], lane[1]);
			t[1] = port_v2(PORT_V_TRN2S, lane[0], lane[1]);
			t[2] = port_v2(PORT_V_TRN1S, lane[2], lane[3]);
			t[3] = port_v2(PORT_V_TRN2S, lane[2], lane[3]);
			constant[0] = port_v2(PORT_V_TRN1D, t[0], t[2]);
			constant[1] = port_v2(PORT_V_TRN1D, t[1], t[3]);
			constant[2] = port_v2(PORT_V_TRN2D, t[0], t[2]);
			constant[3] = port_v2(PORT_V_TRN2D, t[1], t[3]);
		}
		/* every operand is read before any write (those not used are never made) */
		for (i = 0; i < 4; i++)
		{
			a[i] = port_step_part(s, step->a[i], negate_a, constant);
			b[i] = port_step_part(s, step->b[i], negate_b, constant);
			c[i] = port_step_part(s, step->c[i], negate_c, constant);
		}
		switch (step->vector_op)
		{
		case 1:
			for (i = 0; i < 4; i++) vector[i] = a[i];
			break;
		case 2:
			for (i = 0; i < 4; i++) if (parts & (8u >> i)) vector[i] = port_v_mul(a[i], b[i]);
			break;
		case 3:
			for (i = 0; i < 4; i++) if (parts & (8u >> i)) vector[i] = port_v2(PORT_V_ADD, a[i], c[i]);
			break;
		case 4:
			for (i = 0; i < 4; i++) if (parts & (8u >> i))
				vector[i] = port_v2(PORT_V_ADD, port_v_mul(a[i], b[i]), c[i]);
			break;
		case 5: case 6: case 7:
			if (parts)
			{
				int d = port_v2(PORT_V_ADD, port_v_mul(a[0], b[0]), port_v_mul(a[1], b[1]));
				d = port_v2(PORT_V_ADD, port_v_mul(a[2], b[2]), d);
				if (step->vector_op == 6)
					d = port_v2(PORT_V_ADD, d, b[3]);
				else if (step->vector_op == 7)
					d = port_v2(PORT_V_ADD, port_v_mul(a[3], b[3]), d);
				for (i = 0; i < 4; i++)
					vector[i] = d;
			}
			break;
		case 8:
			vector[0] = one;
			if (parts & 4)
				vector[1] = port_v_mul(a[1], b[1]);
			vector[2] = a[2];
			vector[3] = b[3];
			break;
		case 9:
			for (i = 0; i < 4; i++) if (parts & (8u >> i))
				vector[i] = port_value_make(PORT_V_SELECT, port_v2(PORT_V_GT, b[i], a[i]), a[i], b[i], 0, 0);
			break;
		case 10:
			for (i = 0; i < 4; i++) if (parts & (8u >> i))
				vector[i] = port_value_make(PORT_V_SELECT, port_v2(PORT_V_GE, a[i], b[i]), a[i], b[i], 0, 0);
			break;
		case 11:
			for (i = 0; i < 4; i++) if (parts & (8u >> i))
				vector[i] = port_v2(PORT_V_AND, port_v2(PORT_V_GT, b[i], a[i]), one);
			break;
		case 12:
			for (i = 0; i < 4; i++) if (parts & (8u >> i))
				vector[i] = port_v2(PORT_V_AND, port_v2(PORT_V_GE, a[i], b[i]), one);
			break;
		case 13:
			s->address = a[0];
			break;
		default:
			break;
		}
		if (step->scalar_op && want)
		{
			if (step->scalar_op == 1)
				for (i = 0; i < 4; i++)
					scalar[i] = c[i];
			else if (step->scalar_op <= 4)
			{
				int r;
				if (step->scalar_op == 2)
					r = port_v2(PORT_V_DIV, one, c[0]);
				else if (step->scalar_op == 3)
				{
					/* port_rows_steps' clamped reciprocal */
					float const least_f = 5.42101e-20f, most_f = 1.884467e19f;
					DWORD bits;
					int least, most, size, negative;
					memcpy(&bits, &least_f, 4);
					least = port_v0(PORT_V_BITS, (int)bits);
					memcpy(&bits, &most_f, 4);
					most = port_v0(PORT_V_BITS, (int)bits);
					r = port_v2(PORT_V_DIV, one, c[0]);
					size = port_v1(PORT_V_ABS, r, 0);
					size = port_value_make(PORT_V_SELECT, port_v2(PORT_V_GT, least, size), least, size, 0, 0);
					size = port_value_make(PORT_V_SELECT, port_v2(PORT_V_GT, size, most), most, size, 0, 0);
					negative = port_v2(PORT_V_GT, zero, r);
					r = port_v2(PORT_V_XOR, size, port_v2(PORT_V_AND, negative,
						port_v0(PORT_V_BITS, (int)0x80000000u)));
				}
				else
					r = port_v2(PORT_V_DIV, one, port_v1(PORT_V_SQRT, port_v1(PORT_V_ABS, c[0], 0), 0));
				for (i = 0; i < 4; i++)
					scalar[i] = r;
			}
			else
			{
				/* (imm keeps each call apart from another with the same parts) */
				int const call = port_value_make(PORT_V_CALL, c[0], c[1], c[2], c[3], step->scalar_op);
				for (i = 0; i < 4; i++)
					scalar[i] = port_v1(PORT_V_RESULT, call, i);
			}
		}
		/* the writes, in the loops' order; temporary 12 is output 0 itself, where an output the step writes there
		   too stays */
		for (i = 0; i < 4; i++)
		{
			unsigned const bit = 8u >> i;
			if (step->vector_mask & bit)
				s->row[port_state_row(step->vector_row + i)] = vector[i];
			if (step->scalar_mask & bit)
				s->row[port_state_row(step->scalar_row + i)] = scalar[i];
		}
		for (i = 0; i < 4; i++)
			if (step->output_mask & (8u >> i))
				s->row[step->output_row + i] = step->output_from_scalar ? scalar[i] : vector[i];
	}
}

/* the output rows a vertex's result reads that the program changes */
static void port_values_stores(struct port_state const *s)
{
	struct port_values *p = &port_values;
	static unsigned char const whole[9] = { 0, 3, 4, 7, 8, 9, 10, 11, 12 };
	int i, k, row;
	p->stores = 0;
	for (i = 0; i < 38; i++)
	{
		row = i < 36 ? PORT_ROW_OUTPUT + 4 * whole[i / 4] + i % 4 : PORT_ROW_OUTPUT + 4 * (i == 36 ? 5 : 6);
		if (s->row[row] < 0 || (p->v[s->row[row]].op == PORT_V_LOAD && p->v[s->row[row]].imm == row))
			continue;
		p->store_row[p->stores] = row;
		p->store_value[p->stores++] = s->row[row];
		p->kept_row[row] = 1;
	}
	/* each written as soon as its value is made (and, where the row's first value is read, after that) */
	for (i = 0; i < p->stores; i++)
	{
		p->store_after[i] = p->store_value[i];
		for (k = 0; k < p->count; k++)
			if (p->v[k].op == PORT_V_LOAD && p->v[k].imm == p->store_row[i] && k > p->store_after[i])
				p->store_after[i] = k;
	}
}

/* which values are read at all, which must be taken into the maxima, and the places of each one's uses */
static void port_values_uses(void)
{
	struct port_values *p = &port_values;
	static unsigned char plain[PORT_V_MOST];  /* read by something a NaN does not pass through */
	static int number[PORT_V_MOST];
	int operands[4], i, k, n, total = 0;
	memset(plain, 0, (size_t)p->count);
	memset(number, 0, sizeof(number[0]) * (size_t)p->count);
	for (i = 0; i < p->stores; i++)
	{
		p->v[p->store_value[i]].live = 1;
		plain[p->store_value[i]] = 1;
		number[p->store_value[i]]++;
	}
	for (k = p->count - 1; k >= 0; k--)
	{
		struct port_value *v = &p->v[k];
		if (!v->live)
			continue;
		if (v->op == PORT_V_MUL || v->op == PORT_V_MUL_LANE || v->op == PORT_V_ADD)
			v->check = plain[k];
		n = port_value_operands(v, operands);
		for (i = 0; i < n; i++)
		{
			p->v[operands[i]].live = 1;
			number[operands[i]]++;
			if (!(v->op == PORT_V_MUL || v->op == PORT_V_MUL_LANE || v->op == PORT_V_ADD ||
				(v->op == PORT_V_NEG && !plain[k])))
				plain[operands[i]] = 1;
		}
	}
	for (k = 0; k < p->count; k++)
	{
		p->v[k].use_first = p->v[k].use_at = total;
		p->v[k].reg = p->v[k].slot = -1;
		total += number[k];
		p->use_end[k] = p->v[k].use_first;
	}
	for (k = 0; k < p->count; k++)
	{
		if (p->v[k].live)
		{
			n = port_value_operands(&p->v[k], operands);
			for (i = 0; i < n; i++)
				p->uses[p->use_end[operands[i]]++] = k;
		}
		for (i = 0; i < p->stores; i++)
			if (p->store_after[i] == k)
				p->uses[p->use_end[p->store_value[i]]++] = k;
	}
}

/* ---- the instructions ---- */

static void port_a64(uint32_t word)
{
	if (port_values.at < port_values.end)
		*port_values.at++ = word;
	else
		port_values.refused = 1;
}

static void port_a64_3(uint32_t op, int d, int n, int m)
{
	port_a64(op | (uint32_t)m << 16 | (uint32_t)n << 5 | (uint32_t)d);
}

static void port_a64_2(uint32_t op, int d, int n) { port_a64(op | (uint32_t)n << 5 | (uint32_t)d); }

#define PORT_A64_LDR_Q 0x3dc00000u
#define PORT_A64_STR_Q 0x3d800000u
#define PORT_A64_SP 31
#define PORT_A64_GROUP 19               /* x19: the group's rows; w20: groups left */
#define PORT_A64_CONSTANTS 9
#define PORT_A64_NOTHING 14             /* four zeros, for a constant outside the file */

static void port_a64_q(uint32_t op, int reg, int base, size_t offset)
{
	if ((offset & 15) || offset / 16 > 4095)
		port_values.refused = 1;
	port_a64(op | (uint32_t)(offset / 16) << 10 | (uint32_t)base << 5 | (uint32_t)reg);
}

static void port_a64_address(int reg, void const *address)
{
	uint64_t const value = (uint64_t)(uintptr_t)address;
	int i;
	port_a64(0xd2800000u | (uint32_t)(value & 0xffff) << 5 | (uint32_t)reg);
	for (i = 1; i < 4; i++)
		port_a64(0xf2800000u | (uint32_t)i << 21 | (uint32_t)((value >> (16 * i)) & 0xffff) << 5 | (uint32_t)reg);
}

static void port_a64_word(int reg, uint32_t value)
{
	port_a64(0x52800000u | (value & 0xffff) << 5 | (uint32_t)reg);
	if (value >> 16)
		port_a64(0x72a00000u | (value >> 16) << 5 | (uint32_t)reg);
}

static float const port_row_code_nothing[4] __attribute__((aligned(16)));

static void port_a64_bases(void)
{
	port_a64_address(PORT_A64_CONSTANTS, port_graphics.vertex_constants);
	port_a64_address(PORT_A64_NOTHING, port_row_code_nothing);
}

/* a scalar operation that calls the C library (5 to 7): the group's scratch rows hold C's parts, and take the
   result's, each lane by port_four_scalar, as the loops have it */
static void port_row_code_library(float *group, unsigned op)
{
	float *const scratch = group + PORT_ROW_SCRATCH * (PORT_ROW_PLACE(1) / 4);
	float result[4][4];
	int i, l;
	for (l = 0; l < 4; l++)
	{
		float lane[4];
		for (i = 0; i < 4; i++)
			lane[i] = scratch[i * (PORT_ROW_PLACE(1) / 4) + l];
		port_four_scalar(op, lane, result[l]);
	}
	for (l = 0; l < 4; l++)
		for (i = 0; i < 4; i++)
			scratch[i * (PORT_ROW_PLACE(1) / 4) + l] = result[l][i];
}

/* ---- the registers ---- */

static int port_value_next_use(int k)
{
	struct port_value const *v = &port_values.v[k];
	return v->use_at < port_values.use_end[k] ? port_values.uses[v->use_at] : 0x7fffffff;
}

/* a value that can be made again with one instruction, needing no other */
static int port_value_again(struct port_value const *v)
{
	return v->op == PORT_V_ZERO || v->op == PORT_V_ONE || v->op == PORT_V_BITS || v->op == PORT_V_CONSTANT ||
		(v->op == PORT_V_LOAD && !port_values.kept_row[v->imm]);
}

static size_t port_value_spill_offset(int slot) { return 16 * (size_t)(slot + 2); } /* 0, 16: the maxima at a call */

static void port_register_give_up(int reg)
{
	struct port_values *p = &port_values;
	int const k = p->held[reg];
	struct port_value *v;
	if (k < 0)
		return;
	v = &p->v[k];
	if (port_value_next_use(k) != 0x7fffffff && !port_value_again(v) && !v->home)
	{
		v->slot = p->slots++;
		v->home = 1;
		port_a64_q(PORT_A64_STR_Q, reg, PORT_A64_SP, port_value_spill_offset(v->slot));
	}
	v->reg = -1;
	p->held[reg] = -1;
}

static int port_register_take(void)
{
	struct port_values *p = &port_values;
	int r, best = -1, far = -1;
	for (r = 0; r < PORT_V_REGISTERS; r++)
	{
		int next;
		if (p->pinned[r])
			continue;
		if (p->held[r] < 0)
			return r;
		next = port_value_next_use(p->held[r]);
		if (next > far)
			far = next, best = r;
	}
	if (best < 0)
	{
		p->refused = 1;
		return 0;
	}
	port_register_give_up(best);
	return best;
}

static void port_register_hold(int reg, int k)
{
	port_values.held[reg] = k;
	port_values.v[k].reg = reg;
}

/* the instructions that make value k in a register, from nothing but the rows and the constants */
static void port_value_emit_leaf(struct port_value const *v, int d)
{
	switch (v->op)
	{
	case PORT_V_LOAD:
		port_a64_q(PORT_A64_LDR_Q, d, PORT_A64_GROUP, (size_t)PORT_ROW_PLACE(v->imm));
		break;
	case PORT_V_ZERO:
		port_a64(0x4f000400u | (uint32_t)d);
		break;
	case PORT_V_ONE:
		port_a64(0x4f03f600u | (uint32_t)d);
		break;
	case PORT_V_CONSTANT:
		port_a64_q(PORT_A64_LDR_Q, d, PORT_A64_CONSTANTS, 16 * (size_t)v->imm);
		break;
	default:
		port_a64_word(10, (uint32_t)v->imm);
		port_a64_2(0x4e040c00u, d, 10);
		break;
	}
}

static int port_value_in_register(int k)
{
	struct port_values *p = &port_values;
	struct port_value *v = &p->v[k];
	int r = v->reg;
	if (r < 0)
	{
		r = port_register_take();
		if (v->home)
			port_a64_q(PORT_A64_LDR_Q, r, PORT_A64_SP, port_value_spill_offset(v->slot));
		else
			port_value_emit_leaf(v, r);
		port_register_hold(r, k);
	}
	p->pinned[r] = 1;
	return r;
}

/* one use of k at place done (a value read twice at a place is told twice); a register with nothing more to read is free */
static void port_value_used(int k, int place)
{
	struct port_values *p = &port_values;
	struct port_value *v = &p->v[k];
	if (v->use_at < p->use_end[k] && p->uses[v->use_at] <= place)
		v->use_at++;
	if (v->use_at == p->use_end[k] && v->reg >= 0)
	{
		p->held[v->reg] = -1;
		v->reg = -1;
	}
}

static void port_value_emit(int k)
{
	struct port_values *p = &port_values;
	struct port_value *v = &p->v[k];
	int operands[4], at[4], n = port_value_operands(v, operands), i, d;
	memset(p->pinned, 0, sizeof(p->pinned));
	if (v->op == PORT_V_CALL)
	{
		for (i = 0; i < 4; i++)
		{
			memset(p->pinned, 0, sizeof(p->pinned));
			at[0] = port_value_in_register(operands[i]);
			port_a64_q(PORT_A64_STR_Q, at[0], PORT_A64_GROUP, (size_t)PORT_ROW_PLACE(PORT_ROW_SCRATCH + i));
		}
		for (i = 0; i < 4; i++)
			port_value_used(operands[i], k);
		/* the call keeps only the low halves of v8 to v15: every value goes to its slot */
		for (i = 0; i < PORT_V_REGISTERS; i++)
			port_register_give_up(i);
		port_a64_q(PORT_A64_STR_Q, PORT_V_NAN, PORT_A64_SP, 0);
		port_a64_q(PORT_A64_STR_Q, PORT_V_NAN + 1, PORT_A64_SP, 16);
		port_a64(0xaa1303e0u);                  /* mov x0, x19 */
		port_a64_word(1, (uint32_t)v->imm);
		port_a64_address(16, (void const *)(uintptr_t)&port_row_code_library);
		port_a64(0xd63f0200u);                  /* blr x16 */
		port_a64_bases();
		port_a64_q(PORT_A64_LDR_Q, PORT_V_NAN, PORT_A64_SP, 0);
		port_a64_q(PORT_A64_LDR_Q, PORT_V_NAN + 1, PORT_A64_SP, 16);
		/* its results are read out at once, the scratch rows being the next call's too */
		for (i = 0; i < 4; i++)
		{
			int const result = port_v1(PORT_V_RESULT, k, i);
			struct port_value *r = &p->v[result];
			if (!r->live)
				continue;
			memset(p->pinned, 0, sizeof(p->pinned));
			d = port_register_take();
			port_a64_q(PORT_A64_LDR_Q, d, PORT_A64_GROUP, (size_t)PORT_ROW_PLACE(PORT_ROW_SCRATCH + i));
			port_register_hold(d, result);
		}
		return;
	}
	if (v->op == PORT_V_RESULT)
		return;                             /* made with its call */
	for (i = 0; i < n; i++)
		at[i] = port_value_in_register(operands[i]);
	/* a register an operand no longer needs may take the result (not the selection's two sides: its register first
	   takes the mask) */
	for (i = 0; i < n; i++)
		if (v->op != PORT_V_SELECT || i == 0)
		{
			port_value_used(operands[i], k);
			if (p->v[operands[i]].reg < 0)
				p->pinned[at[i]] = 0;
		}
	d = port_register_take();
	switch (v->op)
	{
	case PORT_V_DUP:
		port_a64_2(0x4e000400u | (uint32_t)(v->imm << 3 | 4) << 16, d, at[0]);
		break;
	case PORT_V_MUL:
		port_a64_3(0x6e20dc00u, d, at[0], at[1]);
		break;
	case PORT_V_MUL_LANE:
		port_a64_3(0x4f809000u | (uint32_t)(v->imm & 1) << 21 | (uint32_t)(v->imm >> 1) << 11, d, at[0], at[1]);
		break;
	case PORT_V_ADD:
		port_a64_3(0x4e20d400u, d, at[0], at[1]);
		break;
	case PORT_V_DIV:
		port_a64_3(0x6e20fc00u, d, at[0], at[1]);
		break;
	case PORT_V_NEG:
		port_a64_2(0x6ea0f800u, d, at[0]);
		break;
	case PORT_V_ABS:
		port_a64_2(0x4ea0f800u, d, at[0]);
		break;
	case PORT_V_SQRT:
		port_a64_2(0x6ea1f800u, d, at[0]);
		break;
	case PORT_V_GT:
		port_a64_3(0x6ea0e400u, d, at[0], at[1]);
		break;
	case PORT_V_GE:
		port_a64_3(0x6e20e400u, d, at[0], at[1]);
		break;
	case PORT_V_AND:
		port_a64_3(0x4e201c00u, d, at[0], at[1]);
		break;
	case PORT_V_XOR:
		port_a64_3(0x6e201c00u, d, at[0], at[1]);
		break;
	case PORT_V_SELECT:
		if (d != at[0])
			port_a64_3(0x4ea01c00u, d, at[0], at[0]);
		port_a64_3(0x6e601c00u, d, at[1], at[2]);
		port_value_used(operands[1], k);
		port_value_used(operands[2], k);
		break;
	case PORT_V_TRN1S:
		port_a64_3(0x4e802800u, d, at[0], at[1]);
		break;
	case PORT_V_TRN2S:
		port_a64_3(0x4e806800u, d, at[0], at[1]);
		break;
	case PORT_V_TRN1D:
		port_a64_3(0x4ec02800u, d, at[0], at[1]);
		break;
	case PORT_V_TRN2D:
		port_a64_3(0x4ec06800u, d, at[0], at[1]);
		break;
	case PORT_V_ROW_AT:
	{
		/* port_address_step: a size of 256 or more, or no number, is -256; else the whole number not above; the
		   constant there, or zeros outside the file. v->b is the lane, not a value */
		int const lane = v->b;
		port_a64_2(0x5e000400u | (uint32_t)(lane << 3 | 4) << 16, d, at[0]);   /* mov s(d), a.s[lane] */
		port_a64_2(0x1e260000u, 10, d);                 /* fmov w10, s */
		port_a64_2(0x12007800u, 10, 10);                /* and w10, w10, #0x7fffffff */
		port_a64_word(11, 0x43800000u);                 /* 256.0f */
		port_a64(0x6b0b015fu);                          /* cmp w10, w11 */
		port_a64_2(0x1e300000u, 10, d);                 /* fcvtms w10, s */
		port_a64(0x12801febu);                          /* mov w11, #-256 */
		port_a64(0x1a8b314au);                          /* csel w10, w10, w11, lo */
		port_a64(0x11000000u | (uint32_t)v->imm << 10 | 10u << 5 | 10u);       /* add w10, w10, #imm */
		port_a64(0x7100001fu | (uint32_t)PORT_VERTEX_CONSTANTS << 10 | 10u << 5); /* cmp w10, #192 */
		port_a64(0x8b2a5000u | (uint32_t)PORT_A64_CONSTANTS << 5 | 12u);       /* add x12, x9, w10, uxtw #4 */
		port_a64(0x9a800000u | (uint32_t)PORT_A64_NOTHING << 16 | 3u << 12 | 12u << 5 | 12u); /* csel x12, x12, x14, lo */
		port_a64_q(PORT_A64_LDR_Q, d, 12, 0);
		break;
	}
	default:
		port_value_emit_leaf(v, d);
		break;
	}
	port_register_hold(d, k);
	if (v->check)
		port_a64_3(0x4e20f400u, PORT_V_NAN + (int)(p->checks & 1), PORT_V_NAN + (int)(p->checks & 1), d), p->checks++;
	port_value_used(k, k - 1);              /* frees it where nothing reads it */
}

/* the current plan (port_row_steps, count of them) as code at `at`, at most `room` bytes; 0: not taken */
static int port_row_code_write(unsigned char *at, size_t room, int count, unsigned char **end)
{
	static struct port_state state;
	struct port_values *p = &port_values;
	uint32_t *frame_at, *loop;
	size_t frame;
	int k, i;
	p->count = p->refused = 0;
	p->slots = 0;
	p->checks = 0;
	memset(p->hash, 0, sizeof(p->hash));
	memset(p->kept_row, 0, sizeof(p->kept_row));
	port_values_from_plan(&state, count);
	if (p->refused)
		return 0;
	port_values_stores(&state);
	port_values_uses();
	for (i = 0; i < PORT_V_REGISTERS; i++)
		p->held[i] = -1;
	p->at = (uint32_t *)(void *)at;
	p->end = p->at + room / 4;
	port_a64(0xa9ba7bfdu);                  /* stp x29, x30, [sp, #-96]! */
	port_a64(0x6d0127e8u);                  /* stp d8, d9, [sp, #16] */
	port_a64(0x6d022feau);                  /* stp d10, d11, [sp, #32] */
	port_a64(0x6d0337ecu);                  /* stp d12, d13, [sp, #48] */
	port_a64(0x6d043feeu);                  /* stp d14, d15, [sp, #64] */
	port_a64(0xa90553f3u);                  /* stp x19, x20, [sp, #80] */
	port_a64(0x910003fdu);                  /* mov x29, sp */
	frame_at = p->at;
	port_a64(0);                            /* sub sp, sp, #frame: written below */
	port_a64(0);
	port_a64(0xaa0003f3u);                  /* mov x19, x0 */
	port_a64(0x2a0103f4u);                  /* mov w20, w1 */
	port_a64(0x4f000400u | PORT_V_NAN);
	port_a64(0x4f000400u | (PORT_V_NAN + 1));
	port_a64_bases();
	loop = p->at;
	for (k = 0; k < p->count && !p->refused; k++)
	{
		/* (zeros, ones, constants and most rows are made where first read; a row that is written back is read
		   where it stands in the list, before the write) */
		if (p->v[k].live && !port_value_again(&p->v[k]))
			port_value_emit(k);
		for (i = 0; i < p->stores; i++)
			if (p->store_after[i] == k)
			{
				int reg;
				memset(p->pinned, 0, sizeof(p->pinned));
				reg = port_value_in_register(p->store_value[i]);
				port_a64_q(PORT_A64_STR_Q, reg, PORT_A64_GROUP, (size_t)PORT_ROW_PLACE(p->store_row[i]));
				port_value_used(p->store_value[i], k);
			}
	}
	port_a64(0x91000000u | (uint32_t)sizeof(__m128) << 10 | 19u << 5 | 19u);   /* add x19, x19, #16 */
	port_a64(0x71000400u | 20u << 5 | 20u);                                   /* subs w20, w20, #1 */
	port_a64(0x54000001u | ((uint32_t)(loop - p->at) & 0x7ffffu) << 5);       /* b.ne loop */
	/* a NaN among the maxima sets the invalid-operation flag */
	port_a64_2(0x6e30f800u, 0, PORT_V_NAN);                                   /* fmaxv s0, v30.4s */
	port_a64(0x1e202010u);                                                    /* fcmpe s0, s0 */
	port_a64_2(0x6e30f800u, 0, PORT_V_NAN + 1);
	port_a64(0x1e202010u);
	port_a64(0x910003bfu);                  /* mov sp, x29 */
	port_a64(0x6d4127e8u);
	port_a64(0x6d422feau);
	port_a64(0x6d4337ecu);
	port_a64(0x6d443feeu);
	port_a64(0xa94553f3u);
	port_a64(0xa8c67bfdu);                  /* ldp x29, x30, [sp], #96 */
	port_a64(0xd65f03c0u);
	frame = 16 * (size_t)(p->slots + 2);
	if (p->refused || frame >= 1u << 16)
		return 0;
	frame_at[0] = 0xd14003ffu | (uint32_t)(frame >> 12) << 10;     /* sub sp, sp, #hi, lsl #12 */
	frame_at[1] = 0xd10003ffu | (uint32_t)(frame & 0xfff) << 10;   /* sub sp, sp, #lo */
	*end = (unsigned char *)p->at;
	return 1;
}
