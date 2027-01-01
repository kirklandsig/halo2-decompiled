/* port/graphics/vertex_code_arm64.h turns a vertex program's plan in rows into ARM64 instructions, by Scarlet-Noble.
   The plan says which rows each step reads and writes (struct port_row_step in graphics_program_internal.h).
   The loops named below are those in graphics_program_rows.c, which run the same plan without generated code.
   Included by graphics_program_code.c, as vertex_code_x86.h is for 32-bit x86.

   The code is straight-line code for one group of four vertices, run for each group of the block in turn. The
   program is first put into a list with one entry per value (a register's part names a value, so moves,
   swizzles and repeated operands cost nothing, and a value nothing reads is not made). The host has 32 vector registers:
   30 hold values, the one needed furthest ahead giving up its place first. The code writes back the output parts
   a vertex's result can read, including back colors even when two-sided lighting is off.

   The results match the loops bit for bit when no value is NaN. The code keeps the loops' order of
   single-precision operations. It can swap the operands of a product to multiply by one lane of a constant.
   It uses fdiv and fsqrt, with no estimates or fused multiply-add. It compares and selects for minimum and maximum.

   The loops give 0 for 0 times a NaN or infinity and keep x86's NaN bits. If the generated code sets the
   invalid-operation flag, the caller uses the loops' results. Each product or sum used outside a chain
   of products, sums and negations goes into one of two running maxima. A NaN stays in the maximum.
   A signaling comparison of each maximum at the end sets the processor's invalid-operation flag for a NaN.
   port_row_code_run checks that flag, as on x86.

   Start at port_row_code_write at the end of this file. port_values_from_plan builds the list of values.
   port_values_stores selects the output rows. port_values_uses finds the values they need and records
   where each is read. port_value_emit assigns registers and writes instructions for those values.

   Included after the kept-program table and PORT_ROW_* and before port_row_code_find. */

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
	/* a call for a scalar operation past PORT_SCALAR_OVER_ROOT on the parts a, b, c and d. It has no value of its
	   own: PORT_V_RESULT takes each part of its result. imm holds the operation. For a power or logarithm whose z
	   is unused, imm also has PORT_V_EXPONENT set and the mask of the needed parts from bit 4 on */
	PORT_V_CALL,
	PORT_V_RESULT                       /* part imm of the call a's result */
};

#define PORT_V_EXPONENT 8
#define PORT_V_MOST 12000
#define PORT_V_NO_NEXT_USE 0x7fffffff   /* farther away than any use, so its register goes first */
#define PORT_V_REGISTERS 30
#define PORT_V_NAN 30                   /* the two running maxima */
#define PORT_V_STORES 64

struct port_value
{
	unsigned char op, live, check, home;    /* check: taken into the maxima; home: its spill slot holds it */
	int a, b, c, d, imm;
	int slot, reg;                          /* -1: none */
	int use_at;                             /* index of the next use in port_values.uses */
};

struct port_values
{
	struct port_value v[PORT_V_MOST];
	int count, refused;
	int hash[2 * PORT_V_MOST];
	int store_value[PORT_V_STORES], store_row[PORT_V_STORES], stores;
	int uses[6 * PORT_V_MOST], use_end[PORT_V_MOST];
	/* the code */
	uint32_t *at, *end;
	int held[PORT_V_REGISTERS];             /* the value in each register, -1 none */
	int pinned[PORT_V_REGISTERS];
	int slots;
	unsigned checks;
};

static struct port_values port_values;

/* Puts the numbers of the values that v reads into operands and returns how many there are. */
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

/* Returns the number of the value that op makes from a, b, c, d and imm. An equal value already in the list
   is used again. Only a new value needs room. If it will not fit, sets refused and returns 0.
   port_v0, port_v1 and port_v2 do the same for operations on no, one and two values. */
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
   row as yet unused */
struct port_state
{
	int row[PORT_ROW_INPUT];
	int address;
};

/* Returns the value number for one part of an operand, with its sign reversed if requested.
   The plan gives the part's location as a byte offset from the start of the rows. */
static int port_step_part(struct port_state const *s, unsigned short const place, int const negated,
	int const constant[4])
{
	int const row = place / PORT_ROW_PLACE(1);
	int value;
	if (row < PORT_ROW_INPUT)
		value = s->row[port_row_holding(row)];
	else if (row < PORT_ROW_CONSTANT)
		value = port_v0(PORT_V_LOAD, row);
	else if (row < PORT_ROW_ZERO)
		value = constant[row - PORT_ROW_CONSTANT];
	else
		value = port_v0(PORT_V_ZERO, 0);
	return negated ? port_v1(PORT_V_NEG, value, 0) : value;
}

/* the step's constant, a value a part: one for every lane, or each lane's by the address register; zeros for a step
   that reads none */
static void port_step_constant(struct port_state const *s, struct port_row_step const *step, int constant[4])
{
	int const index = (int)step->constant_index;
	int lane[4], pair[4], i;
	for (i = 0; i < 4; i++)
		constant[i] = port_v0(PORT_V_ZERO, 0);
	if (step->constant == PORT_STEP_CONSTANT_OWN && step->constant_index >= 0 && step->constant_index < PORT_VERTEX_CONSTANTS)
	{
		int const row = port_v0(PORT_V_CONSTANT, index);
		for (i = 0; i < 4; i++)
			constant[i] = port_v1(PORT_V_DUP, row, i);
	}
	else if (step->constant == PORT_STEP_CONSTANT_INDEXED)
	{
		for (i = 0; i < 4; i++)
			lane[i] = port_value_make(PORT_V_ROW_AT, s->address, i, 0, 0, index);
		/* (four lanes' constants turned to four parts) */
		pair[0] = port_v2(PORT_V_TRN1S, lane[0], lane[1]);
		pair[1] = port_v2(PORT_V_TRN2S, lane[0], lane[1]);
		pair[2] = port_v2(PORT_V_TRN1S, lane[2], lane[3]);
		pair[3] = port_v2(PORT_V_TRN2S, lane[2], lane[3]);
		constant[0] = port_v2(PORT_V_TRN1D, pair[0], pair[2]);
		constant[1] = port_v2(PORT_V_TRN1D, pair[1], pair[3]);
		constant[2] = port_v2(PORT_V_TRN2D, pair[0], pair[2]);
		constant[3] = port_v2(PORT_V_TRN2D, pair[1], pair[3]);
	}
}

/* a dot product, in the loops' order (port_rows_dot) */
static int port_step_dot(int vector_op, int const a[4], int const b[4])
{
	int sum = port_v2(PORT_V_ADD, port_v_mul(a[0], b[0]), port_v_mul(a[1], b[1]));
	sum = port_v2(PORT_V_ADD, port_v_mul(a[2], b[2]), sum);
	if (vector_op == PORT_VECTOR_DOT_POINT)
		return port_v2(PORT_V_ADD, sum, b[3]);
	return vector_op == PORT_VECTOR_DOT4 ? port_v2(PORT_V_ADD, port_v_mul(a[3], b[3]), sum) : sum;
}

/* Returns one part of the vector result, for an operation that makes each part from the same part of its operands.
   Any other operation gives zero. */
static int port_step_part_alone(int vector_op, int a, int b, int c, int one, int zero)
{
	switch (vector_op)
	{
	case PORT_VECTOR_MOVE: return a;
	case PORT_VECTOR_MULTIPLY: return port_v_mul(a, b);
	case PORT_VECTOR_ADD: return port_v2(PORT_V_ADD, a, c);
	case PORT_VECTOR_MULTIPLY_ADD: return port_v2(PORT_V_ADD, port_v_mul(a, b), c);
	case PORT_VECTOR_LEAST: return port_value_make(PORT_V_SELECT, port_v2(PORT_V_GT, b, a), a, b, 0, 0);
	case PORT_VECTOR_MOST: return port_value_make(PORT_V_SELECT, port_v2(PORT_V_GE, a, b), a, b, 0, 0);
	case PORT_VECTOR_BELOW: return port_v2(PORT_V_AND, port_v2(PORT_V_GT, b, a), one);
	case PORT_VECTOR_NOT_BELOW: return port_v2(PORT_V_AND, port_v2(PORT_V_GE, a, b), one);
	default: return zero;
	}
}

/* Records a value number for each requested part of the vector result.
   The entries start at zero's value number. A requested dot product fills all four.
   Distance always fills x, z and w. The caller uses only the requested parts.
   The address operation updates the address register instead. */
static void port_step_vector(struct port_state *s, struct port_row_step const *step, int const a[4], int const b[4],
	int const c[4], int vector[4])
{
	int const zero = port_v0(PORT_V_ZERO, 0), one = port_v0(PORT_V_ONE, 0), op = step->vector_op;
	unsigned const parts = step->vector_parts;
	int i;
	for (i = 0; i < 4; i++)
		vector[i] = zero;
	switch (op)
	{
	case PORT_VECTOR_DOT3: case PORT_VECTOR_DOT_POINT: case PORT_VECTOR_DOT4:
		if (parts)
			vector[0] = vector[1] = vector[2] = vector[3] = port_step_dot(op, a, b);
		break;
	case PORT_VECTOR_DISTANCE:
		vector[0] = one;
		if (parts & 4)
			vector[1] = port_v_mul(a[1], b[1]);
		vector[2] = a[2];
		vector[3] = b[3];
		break;
	case PORT_VECTOR_ADDRESS:
		s->address = a[0];
		break;
	default:
		for (i = 0; i < 4; i++)
			if (parts & (8u >> i))
				vector[i] = port_step_part_alone(op, a[i], b[i], c[i], one, zero);
	}
}

static int port_v_float(float value)
{
	DWORD bits;
	memcpy(&bits, &value, sizeof(bits));
	return port_v0(PORT_V_BITS, (int)bits);
}

/* one over X held within the console's range (port_row_rcc) */
static int port_step_over_held(int x)
{
	int const least = port_v_float(5.42101e-20f), most = port_v_float(1.884467e19f);
	int const over = port_v2(PORT_V_DIV, port_v0(PORT_V_ONE, 0), x);
	int size = port_v1(PORT_V_ABS, over, 0), negative;
	size = port_value_make(PORT_V_SELECT, port_v2(PORT_V_GT, least, size), least, size, 0, 0);
	size = port_value_make(PORT_V_SELECT, port_v2(PORT_V_GT, size, most), most, size, 0, 0);
	negative = port_v2(PORT_V_GT, port_v0(PORT_V_ZERO, 0), over);
	return port_v2(PORT_V_XOR, size, port_v2(PORT_V_AND, negative, port_v_float(-0.0f)));
}

/* Fills scalar with the four result values of the step's scalar operation.
   An unused operation gives four zeros. For a call, each value names one part of the same call's result. */
static void port_step_scalar(struct port_row_step const *step, int const c[4], int scalar[4])
{
	int const one = port_v0(PORT_V_ONE, 0);
	int value = port_v0(PORT_V_ZERO, 0), imm = step->scalar_op, i;
	switch (step->scalar_parts ? step->scalar_op : PORT_SCALAR_NONE)
	{
	case PORT_SCALAR_NONE:
		break;
	case PORT_SCALAR_MOVE:
		memcpy(scalar, c, 4 * sizeof(int));
		return;
	case PORT_SCALAR_OVER:
		value = port_v2(PORT_V_DIV, one, c[0]);
		break;
	case PORT_SCALAR_OVER_HELD:
		value = port_step_over_held(c[0]);
		break;
	case PORT_SCALAR_OVER_ROOT:
		value = port_v2(PORT_V_DIV, one, port_v1(PORT_V_SQRT, port_v1(PORT_V_ABS, c[0], 0), 0));
		break;
	default:
		if (port_row_exponent_only(step->scalar_op, step->scalar_parts))
			imm |= PORT_V_EXPONENT | step->scalar_parts << 4;
		/* Calls with the same four arguments share a result only when imm also matches.
		   It identifies the operation and, for the exponent shortcut, the requested parts. */
		value = port_value_make(PORT_V_CALL, c[0], c[1], c[2], c[3], imm);
		for (i = 0; i < 4; i++)
			scalar[i] = port_v1(PORT_V_RESULT, value, i);
		return;
	}
	for (i = 0; i < 4; i++)
		scalar[i] = value;
}

/* Records the step's writes to each part in the same order as the loops.
   The scalar write follows the vector write. Explicit output writes come last.
   Temporary 12 shares its rows with output 0, so an explicit write to output 0 wins for that part. */
static void port_step_writes(struct port_state *s, struct port_row_step const *step, int const vector[4],
	int const scalar[4])
{
	int const *output = step->output_from_scalar ? scalar : vector;
	int i;
	for (i = 0; i < 4; i++)
	{
		if (step->vector_mask & (8u >> i))
			s->row[port_row_holding(step->vector_row + i)] = vector[i];
		if (step->scalar_mask & (8u >> i))
			s->row[port_row_holding(step->scalar_row + i)] = scalar[i];
	}
	for (i = 0; i < 4; i++)
		if (step->output_mask & (8u >> i))
			s->row[step->output_row + i] = output[i];
}

/* The plan's steps as values. The plan knows every part read before its first write: it gets its value here, so that a
   block need only fill the inputs */
static void port_values_from_plan(struct port_state *s, int count)
{
	int const zero = port_v0(PORT_V_ZERO, 0), one = port_v0(PORT_V_ONE, 0);
	int k, i;
	for (i = 0; i < PORT_ROW_INPUT; i++)
		s->row[i] = -1;
	s->address = zero;
	for (i = 0; i < port_row_shape.zero_count; i++)
		s->row[port_row_shape.zeros[i]] = zero;
	for (i = 0; i < port_row_shape.one_count; i++)
		s->row[port_row_shape.ones[i]] = one;
	for (k = 0; k < count && !port_values.refused; k++)
	{
		struct port_row_step const *step = &port_row_steps[k];
		int const negate_a = _mm_movemask_ps(step->sign[0]) != 0, negate_b = _mm_movemask_ps(step->sign[1]) != 0,
			negate_c = _mm_movemask_ps(step->sign[2]) != 0;
		int constant[4], a[4], b[4], c[4], vector[4], scalar[4];
		port_step_constant(s, step, constant);
		/* every operand is read before any write (unused values generate no instructions) */
		for (i = 0; i < 4; i++)
		{
			a[i] = port_step_part(s, step->a[i], negate_a, constant);
			b[i] = port_step_part(s, step->b[i], negate_b, constant);
			c[i] = port_step_part(s, step->c[i], negate_c, constant);
		}
		port_step_vector(s, step, a, b, c, vector);
		port_step_scalar(step, c, scalar);
		port_step_writes(s, step, vector, scalar);
	}
}

/* Record a store if the plan supplies a value for this output row. */
static inline void port_value_store_row(struct port_state const *s, int row)
{
	struct port_values *p = &port_values;
	if (s->row[row] < 0)
		return;
	p->store_row[p->stores] = row;
	p->store_value[p->stores++] = s->row[row];
}

/* Record stores for the outputs that port_row_results in graphics_program_rows.c lists.
   Take all four parts of the whole outputs in register order, then fog and point size.
   This order determines the order of stores for outputs that share a value.
   The ARM64 writer selects rows by value availability, including initial values.
   The x86 NaN check covers position except in REST and other written results except in PLACE. */
static void port_values_stores(struct port_state const *s)
{
	static unsigned char const whole[] = { 0, 3, 4, PORT_OUTPUT_BACK_COLOR, PORT_OUTPUT_BACK_SPECULAR, 9, 10, 11, 12 };
	int const first = port_row_shape.part == PORT_PROGRAM_REST ? 1 : 0;
	int i, part;
	port_values.stores = 0;
	/* Under PORT_PROGRAM_REST the position, whole[0], is left out: the steps may read it, but it is no result of theirs.
	   PORT_PROGRAM_PLACE needs no test: its plan gives the other outputs no value. */
	for (i = first; i < (int)(sizeof(whole) / sizeof(whole[0])); i++)
		for (part = 0; part < 4; part++)
			port_value_store_row(s, PORT_ROW_OUTPUT + 4 * whole[i] + part);
	port_value_store_row(s, PORT_ROW_OUTPUT + 4 * PORT_OUTPUT_FOG);
	port_value_store_row(s, PORT_ROW_OUTPUT + 4 * PORT_OUTPUT_POINT_SIZE);
}

/* Mark live values and record their uses in order. A product or sum needs a NaN check only
   where it leaves a chain of products, sums and negations. Negation passes that need back
   to its operand. A store or any other operation ends the chain. */
static void port_values_uses(void)
{
	struct port_values *p = &port_values;
	static unsigned char used_outside_arithmetic[PORT_V_MOST];
	static int number[PORT_V_MOST];
	int operands[4], i, k, n, total = 0;
	memset(used_outside_arithmetic, 0, (size_t)p->count);
	memset(number, 0, sizeof(number[0]) * (size_t)p->count);
	for (i = 0; i < p->stores; i++)
	{
		p->v[p->store_value[i]].live = 1;
		used_outside_arithmetic[p->store_value[i]] = 1;
		number[p->store_value[i]]++;
	}
	for (k = p->count - 1; k >= 0; k--)
	{
		struct port_value *v = &p->v[k];
		int const product_or_sum = v->op == PORT_V_MUL || v->op == PORT_V_MUL_LANE || v->op == PORT_V_ADD;
		if (!v->live)
			continue;
		if (product_or_sum)
			v->check = used_outside_arithmetic[k];
		n = port_value_operands(v, operands);
		for (i = 0; i < n; i++)
		{
			p->v[operands[i]].live = 1;
			number[operands[i]]++;
			if (!product_or_sum && (v->op != PORT_V_NEG || used_outside_arithmetic[k]))
				used_outside_arithmetic[operands[i]] = 1;
		}
	}
	for (k = 0; k < p->count; k++)
	{
		p->v[k].use_at = p->use_end[k] = total;
		p->v[k].reg = p->v[k].slot = -1;
		total += number[k];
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
			if (p->store_value[i] == k)
				p->uses[p->use_end[k]++] = k;
	}
}

/* ---- the instructions ----

   port_a64 writes one instruction. port_a64_3 and port_a64_2 write one with three and two registers.
   port_a64_q loads or stores a whole vector register at a byte offset from a base register.
   port_a64_address and port_a64_word write the instructions that put an address or a 32-bit number
   into a general register. No room for an instruction, or an offset it cannot hold, sets refused. */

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
#define PORT_A64_NOTHING 14             /* x14: the address of four zeros, read where no constant has the number */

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

/* a scalar operation that may call the C library: the group's scratch rows hold C's parts, and take the
   result's, each lane by port_program_scalar, as the loops have it */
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
		port_program_scalar(op, lane, result[l]);
	}
	for (l = 0; l < 4; l++)
		for (i = 0; i < 4; i++)
			scratch[i * (PORT_ROW_PLACE(1) / 4) + l] = result[l][i];
}

/* Computes the requested parts of a power or logarithm for four vertices in the scratch rows.
   The caller must ignore z. If any lane needs the C library, all four use it.
   Bits 0 to 2 of step hold the operation. Bits 4 and above hold the parts mask. */
static void port_row_code_exponent(float *group, unsigned step)
{
	float *const scratch = group + PORT_ROW_SCRATCH * (PORT_ROW_PLACE(1) / 4);
	__m128 result[4];
	int i;
	if (!port_row_exponent((int)(step & 7), step >> 4, _mm_loadu_ps(scratch), result))
		port_row_code_library(group, step & 7);
	else
		for (i = 0; i < 4; i++)
			_mm_storeu_ps(scratch + i * (PORT_ROW_PLACE(1) / 4), result[i]);
}

/* ---- the registers ----

   port_value_in_register returns the register that holds a value. If none does, it loads the value or makes it
   again. It pins the register until the caller clears pinned. port_register_take returns a register that is not
   pinned: a free one, or else the one whose value is needed furthest ahead. port_register_give_up empties a
   register. It first saves a value that is still needed, cannot be made again and has no saved copy. */

static int port_value_next_use(int k)
{
	struct port_value const *v = &port_values.v[k];
	return v->use_at < port_values.use_end[k] ? port_values.uses[v->use_at] : PORT_V_NO_NEXT_USE;
}

/* a value that can be made again without another value or a spill slot */
static int port_value_again(struct port_value const *v)
{
	return v->op == PORT_V_ZERO || v->op == PORT_V_ONE || v->op == PORT_V_BITS || v->op == PORT_V_CONSTANT ||
		v->op == PORT_V_LOAD;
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
	if (port_value_next_use(k) != PORT_V_NO_NEXT_USE && !port_value_again(v) && !v->home)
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

/* the instructions that make value v in a register, from nothing but the rows and the constants */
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

/* Records one use of value k if its next use is at or before place.
   Call twice if the same instruction reads k twice. The last use frees its register. */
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

/* Writes instructions to call a scalar operation for four vertices and load its live results.
   The call uses port_row_code_library, or port_row_code_exponent for a power or logarithm
   whose z is unused. The results must leave the scratch rows before the next call reuses them. */
static void port_value_emit_call(int k, struct port_value const *v, int const operands[4])
{
	struct port_values *p = &port_values;
	int i, from, to, result;
	for (i = 0; i < 4; i++)
	{
		memset(p->pinned, 0, sizeof(p->pinned));
		from = port_value_in_register(operands[i]);
		port_a64_q(PORT_A64_STR_Q, from, PORT_A64_GROUP, (size_t)PORT_ROW_PLACE(PORT_ROW_SCRATCH + i));
	}
	for (i = 0; i < 4; i++)
		port_value_used(operands[i], k);
	/* the call keeps only the low halves of v8 to v15: save live values that cannot be made again */
	for (i = 0; i < PORT_V_REGISTERS; i++)
		port_register_give_up(i);
	port_a64_q(PORT_A64_STR_Q, PORT_V_NAN, PORT_A64_SP, 0);
	port_a64_q(PORT_A64_STR_Q, PORT_V_NAN + 1, PORT_A64_SP, 16);
	port_a64(0xaa1303e0u);                  /* mov x0, x19 */
	port_a64_word(1, (uint32_t)v->imm);
	port_a64_address(16, (void const *)(uintptr_t)(v->imm & PORT_V_EXPONENT ? &port_row_code_exponent :
		&port_row_code_library));
	port_a64(0xd63f0200u);                  /* blr x16 */
	port_a64_bases();
	port_a64_q(PORT_A64_LDR_Q, PORT_V_NAN, PORT_A64_SP, 0);
	port_a64_q(PORT_A64_LDR_Q, PORT_V_NAN + 1, PORT_A64_SP, 16);
	for (i = 0; i < 4; i++)
	{
		result = port_v1(PORT_V_RESULT, k, i);
		if (!p->v[result].live)
			continue;
		memset(p->pinned, 0, sizeof(p->pinned));
		to = port_register_take();
		port_a64_q(PORT_A64_LDR_Q, to, PORT_A64_GROUP, (size_t)PORT_ROW_PLACE(PORT_ROW_SCRATCH + i));
		port_register_hold(to, result);
	}
}

/* Writes the instructions that load a constant's four floats into register TO. The constant's number is imm plus
   the address in one lane of register A, rounded down. As in port_address_step, an address of magnitude 256 or
   more, or NaN, counts as -256. A number that no constant has gives four zeros. */
static void port_value_emit_row_at(int lane, int imm, int to, int a)
{
	port_a64_2(0x5e000400u | (uint32_t)(lane << 3 | 4) << 16, to, a);      /* mov s(to), a.s[lane] */
	port_a64_2(0x1e260000u, 10, to);                /* fmov w10, s */
	port_a64_2(0x12007800u, 10, 10);                /* and w10, w10, #0x7fffffff */
	port_a64_word(11, 0x43800000u);                 /* 256.0f */
	port_a64(0x6b0b015fu);                          /* cmp w10, w11 */
	port_a64_2(0x1e300000u, 10, to);                /* fcvtms w10, s */
	port_a64(0x12801febu);                          /* mov w11, #-256 */
	port_a64(0x1a8b314au);                          /* csel w10, w10, w11, lo */
	port_a64(0x11000000u | (uint32_t)imm << 10 | 10u << 5 | 10u);             /* add w10, w10, #imm */
	port_a64(0x7100001fu | (uint32_t)PORT_VERTEX_CONSTANTS << 10 | 10u << 5); /* cmp w10, #192 */
	port_a64(0x8b2a5000u | (uint32_t)PORT_A64_CONSTANTS << 5 | 12u);          /* add x12, x9, w10, uxtw #4 */
	port_a64(0x9a800000u | (uint32_t)PORT_A64_NOTHING << 16 | 3u << 12 | 12u << 5 | 12u);   /* csel x12, x12, x14, lo */
	port_a64_q(PORT_A64_LDR_Q, to, 12, 0);
}

/* Returns the instruction word, its register fields empty, for an operation on four floats that needs only its
   operands' registers. Returns 0 for an operation that port_value_emit handles in another way. */
static uint32_t port_a64_of(int op)
{
	switch (op)
	{
	case PORT_V_MUL: return 0x6e20dc00u;            /* fmul */
	case PORT_V_ADD: return 0x4e20d400u;            /* fadd */
	case PORT_V_DIV: return 0x6e20fc00u;            /* fdiv */
	case PORT_V_NEG: return 0x6ea0f800u;            /* fneg */
	case PORT_V_ABS: return 0x4ea0f800u;            /* fabs */
	case PORT_V_SQRT: return 0x6ea1f800u;           /* fsqrt */
	case PORT_V_GT: return 0x6ea0e400u;             /* fcmgt */
	case PORT_V_GE: return 0x6e20e400u;             /* fcmge */
	case PORT_V_AND: return 0x4e201c00u;            /* and */
	case PORT_V_XOR: return 0x6e201c00u;            /* eor */
	case PORT_V_TRN1S: return 0x4e802800u;          /* trn1, by single floats */
	case PORT_V_TRN2S: return 0x4e806800u;          /* trn2 */
	case PORT_V_TRN1D: return 0x4ec02800u;          /* trn1, by pairs */
	case PORT_V_TRN2D: return 0x4ec06800u;          /* trn2 */
	default: return 0;
	}
}

/* Writes the instructions for value k and records which register holds it.
   Each operand stays in a register until the instruction can safely reuse it.
   A call loads all its live results, so the result entries need no instructions of their own. */
static void port_value_emit(int k)
{
	struct port_values *p = &port_values;
	struct port_value *v = &p->v[k];
	int operands[4], at[4] = { 0, 0, 0, 0 }, n = port_value_operands(v, operands), i, d;
	uint32_t const plain = port_a64_of(v->op);
	memset(p->pinned, 0, sizeof(p->pinned));
	if (v->op == PORT_V_CALL)
		port_value_emit_call(k, v, operands);
	if (v->op == PORT_V_CALL || v->op == PORT_V_RESULT)
		return;                             /* (a result is made with its call) */
	for (i = 0; i < n; i++)
		at[i] = port_value_in_register(operands[i]);
	/* An operand's register can hold the result after its last use.
	   DUP copies one lane and FMUL can multiply by one lane directly.
	   Selection must keep both alternatives in their registers. If the destination
	   does not already hold the mask, ORR copies it there. BSL then uses the mask
	   in the destination to select bits from the two alternatives. */
	for (i = 0; i < n; i++)
		if (v->op != PORT_V_SELECT || i == 0)
		{
			port_value_used(operands[i], k);
			if (p->v[operands[i]].reg < 0)
				p->pinned[at[i]] = 0;
		}
	d = port_register_take();
	if (plain)
		port_a64_3(plain, d, at[0], at[1]);
	else if (v->op == PORT_V_DUP)
		port_a64_2(0x4e000400u | (uint32_t)(v->imm << 3 | 4) << 16, d, at[0]);
	else if (v->op == PORT_V_MUL_LANE)
		port_a64_3(0x4f809000u | (uint32_t)(v->imm & 1) << 21 | (uint32_t)(v->imm >> 1) << 11, d, at[0], at[1]);
	else if (v->op == PORT_V_SELECT)
	{
		if (d != at[0])
			port_a64_3(0x4ea01c00u, d, at[0], at[0]);
		port_a64_3(0x6e601c00u, d, at[1], at[2]);
		port_value_used(operands[1], k);
		port_value_used(operands[2], k);
	}
	else if (v->op == PORT_V_ROW_AT)
		port_value_emit_row_at(v->b, v->imm, d, at[0]);
	else
		port_value_emit_leaf(v, d);
	port_register_hold(d, k);
	if (v->check)
	{
		int const maximum = PORT_V_NAN + (int)(p->checks++ & 1);
		port_a64_3(0x4e20f400u, maximum, maximum, d);   /* fmax */
	}
}

/* Writes ARM64 code for count steps of port_row_steps at `at`, using at most `room` bytes.
   Returns 1 and sets *end to the first byte after the code on success.
   Returns 0 if the writer cannot produce usable code. In that case *end stays unchanged. */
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
	port_a64(0x4f000400u | PORT_V_NAN);     /* movi v30.4s, #0 */
	port_a64(0x4f000400u | (PORT_V_NAN + 1)); /* movi v31.4s, #0 */
	port_a64_bases();
	loop = p->at;
	for (k = 0; k < p->count && !p->refused; k++)
	{
		/* No output row is read. Each result can go straight to
		   its row as soon as its value is made. */
		if (p->v[k].live && !port_value_again(&p->v[k]))
			port_value_emit(k);
		for (i = 0; i < p->stores; i++)
			if (p->store_value[i] == k)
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
	port_a64_2(0x6e30f800u, 0, PORT_V_NAN + 1);                               /* fmaxv s0, v31.4s */
	port_a64(0x1e202010u);                                                    /* fcmpe s0, s0 */
	port_a64(0x910003bfu);                  /* mov sp, x29 */
	port_a64(0x6d4127e8u);                  /* ldp d8, d9, [sp, #16] */
	port_a64(0x6d422feau);                  /* ldp d10, d11, [sp, #32] */
	port_a64(0x6d4337ecu);                  /* ldp d12, d13, [sp, #48] */
	port_a64(0x6d443feeu);                  /* ldp d14, d15, [sp, #64] */
	port_a64(0xa94553f3u);                  /* ldp x19, x20, [sp, #80] */
	port_a64(0xa8c67bfdu);                  /* ldp x29, x30, [sp], #96 */
	port_a64(0xd65f03c0u);                  /* ret */
	frame = 16 * (size_t)(p->slots + 2);
	if (p->refused || frame >= 1u << 16)
		return 0;
	frame_at[0] = 0xd14003ffu | (uint32_t)(frame >> 12) << 10;     /* sub sp, sp, #hi, lsl #12 */
	frame_at[1] = 0xd10003ffu | (uint32_t)(frame & 0xfff) << 10;   /* sub sp, sp, #lo */
	*end = (unsigned char *)p->at;
	return 1;
}
