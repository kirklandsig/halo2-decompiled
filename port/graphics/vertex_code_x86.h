/* port/graphics/vertex_code_x86.h turns a vertex program's plan in rows into 32-bit x86 instructions.
   Start at port_row_code_write at the end of this file. It writes the loop over groups of vertices.
   Follow port_rc_step to see how it writes the instructions for one step of the plan.
   graphics_program_code.c includes this file on x86 and vertex_code_arm64.h on ARM64.

   The code is straight-line code for one group of four vertices, run for each group of the block in turn (ebx: the
   group's rows; esi: the groups left). Each product and sum takes its operands in the loops' order
   (graphics_program_rows.c), the first operand the one in the result's register. Where a product with zero
   may give a NaN instead of zero, port_row_code_run can send the block back through the loops.
   How the code reads, makes and stores the parts:
   - an operand is read where it lies: its row, or the constant's own memory made four-wide (the constants change
     between draws, their places do not), or no memory for a part that is always 0; its sign flipped only where the step
     negates it;
   - each vector part goes to its rows as soon as it is made if the check finds no possible conflict in the vector.
     Otherwise all needed parts wait in registers. The scalar result, read before any write, waits in a register
     or in scratch rows (for a move of several different parts or a call).
   - the position's temporary is output 0 itself: the loops copy output 0 into it before a step that names it and back
     after one that writes it, except for the parts the step writes to output 0 itself.
   - the scalar operations that may need the C library go through a call, a group at a time, with the loops' own
     arithmetic.
   A group is one after another rather than each step over every group: no lane reads another's numbers, and the address
   register is a row of the group's own. */

/* Each constant has the same value in all four lanes.
   The two limits clamp the reciprocal's magnitude as in port_row_rcc. */
#define PORT_RC_LANES(value) { { value, value, value, value } }
static union { DWORD words[4]; __m128 v; } const port_row_code_sign = PORT_RC_LANES(0x80000000u);
static union { float f[4]; __m128 v; } const port_row_code_one = PORT_RC_LANES(1.0f),
	port_row_code_least = PORT_RC_LANES(5.42101e-20f),
	port_row_code_most = PORT_RC_LANES(1.884467e19f);
#undef PORT_RC_LANES

/* the packed operations (the byte after 0x0f) */
enum
{
	PORT_RC_LOAD = 0x28, PORT_RC_STORE = 0x29, PORT_RC_SQRT = 0x51, PORT_RC_AND = 0x54, PORT_RC_AND_NOT = 0x55,
	PORT_RC_OR = 0x56, PORT_RC_XOR = 0x57, PORT_RC_ADD = 0x58, PORT_RC_MUL = 0x59, PORT_RC_MIN = 0x5d,
	PORT_RC_DIV = 0x5e, PORT_RC_MAX = 0x5f, PORT_RC_COMPARE = 0xc2, PORT_RC_SHUFFLE = 0xc6
};
#define PORT_RC_LESS 1        /* the compare's kinds: first < second, first <= second */
#define PORT_RC_LESS_EQUAL 2

struct port_row_writer
{
	unsigned char *at;
	struct port_row_step const *step;
	int refused;
};

static inline void port_rc_byte(struct port_row_writer *c, unsigned value)
{
	*c->at++ = (unsigned char)value;
}

static inline void port_rc_word(struct port_row_writer *c, DWORD value)
{
	memcpy(c->at, &value, 4);
	c->at += 4;
}

/* operation xmm, from (two registers). The third byte names the operands (x86 calls it ModRM), with xmm in bits
   3 to 5: 0xc0 is for two registers, 0x83 for ebx plus an offset (port_rc_row), 0x05 for an address alone
   (port_rc_address) */
static void port_rc_registers(struct port_row_writer *c, unsigned op, unsigned xmm, unsigned from)
{
	port_rc_byte(c, 0x0f);
	port_rc_byte(c, op);
	port_rc_byte(c, 0xc0 | (xmm << 3) | from);
}

/* operation xmm with a row of the group, addressed from ebx. A store writes xmm to the row.
   port_rc_address does the same with the memory at a fixed address */
static void port_rc_row(struct port_row_writer *c, unsigned op, unsigned xmm, int row)
{
	port_rc_byte(c, 0x0f);
	port_rc_byte(c, op);
	port_rc_byte(c, 0x83 | (xmm << 3));
	port_rc_word(c, (DWORD)PORT_ROW_PLACE(row));
}

static void port_rc_address(struct port_row_writer *c, unsigned op, unsigned xmm, void const *address)
{
	port_rc_byte(c, 0x0f);
	port_rc_byte(c, op);
	port_rc_byte(c, 0x05 | (xmm << 3));
	port_rc_word(c, (DWORD)(uintptr_t)address);
}

static void port_rc_zero(struct port_row_writer *c, unsigned xmm)
{
	port_rc_registers(c, PORT_RC_XOR, xmm, xmm);
}

/* where part i of operand k (0 A, 1 B, 2 C) of the step lies: the group's
   row; or a constant's own memory; or neither, a part that is 0 */
struct port_rc_source
{
	int row;
	float const *constant;
	int negate;
};

static struct port_rc_source port_rc_operand(struct port_row_writer *c, int k, int i)
{
	struct port_row_step const *s = c->step;
	unsigned short const *places = k == 0 ? s->a : k == 1 ? s->b : s->c;
	struct port_rc_source source;
	int row = places[i] / PORT_ROW_PLACE(1);
	source.row = -1;
	source.constant = NULL;
	source.negate = _mm_movemask_ps(s->sign[k]) != 0;
	if (row >= PORT_ROW_ZERO && row < PORT_ROW_ZERO + 4)
		return source;
	if (row >= PORT_ROW_CONSTANT && row < PORT_ROW_CONSTANT + 4 && s->constant == PORT_STEP_CONSTANT_OWN)
	{
		if (s->constant_index >= 0 && s->constant_index < PORT_VERTEX_CONSTANTS)
			source.constant = &port_graphics.vertex_constants[s->constant_index][row - PORT_ROW_CONSTANT];
		return source;
	}
	if (row >= PORT_ROW_POSITION && row < PORT_ROW_POSITION + 4)
	{
		/* temporary 12: output 0 itself, at a step that says so */
		if (!s->position)
			c->refused = 1;
		row = port_row_holding(row);
	}
	source.row = row;
	return source;
}

static void port_rc_load(struct port_row_writer *c, unsigned xmm, int k, int i)
{
	struct port_rc_source const source = port_rc_operand(c, k, i);
	if (source.row >= 0)
		port_rc_row(c, PORT_RC_LOAD, xmm, source.row);
	else if (source.constant)
	{
		/* one float (f3), then in every lane */
		port_rc_byte(c, 0xf3);
		port_rc_address(c, 0x10, xmm, source.constant);
		port_rc_registers(c, PORT_RC_SHUFFLE, xmm, xmm);
		port_rc_byte(c, 0);
	}
	else
		port_rc_zero(c, xmm);
	if (source.negate)
		port_rc_address(c, PORT_RC_XOR, xmm, &port_row_code_sign);
}

/* Writes an instruction that combines xmm with part i of operand k.
   The instruction reads an unnegated row directly. For any other source,
   the code first loads the value into the spare register. */
static void port_rc_with(struct port_row_writer *c, unsigned op, unsigned xmm, int k, int i, unsigned spare)
{
	struct port_rc_source const source = port_rc_operand(c, k, i);
	if (source.row >= 0 && !source.negate)
		port_rc_row(c, op, xmm, source.row);
	else
	{
		port_rc_load(c, spare, k, i);
		port_rc_registers(c, op, xmm, spare);
	}
}

/* part i of the step's vector result into xmm (not 1, 2 or 7); 1 and 2
   are used. Not the dot products */
static void port_rc_vector(struct port_row_writer *c, unsigned xmm, int i)
{
	switch (c->step->vector_op)
	{
	case PORT_VECTOR_MOVE:
		port_rc_load(c, xmm, 0, i);
		break;
	case PORT_VECTOR_MULTIPLY:
		port_rc_load(c, xmm, 0, i);
		port_rc_with(c, PORT_RC_MUL, xmm, 1, i, 1);
		break;
	case PORT_VECTOR_ADD:
		port_rc_load(c, xmm, 0, i);
		port_rc_with(c, PORT_RC_ADD, xmm, 2, i, 1);
		break;
	case PORT_VECTOR_MULTIPLY_ADD:
		port_rc_load(c, xmm, 0, i);
		port_rc_with(c, PORT_RC_MUL, xmm, 1, i, 1);
		port_rc_with(c, PORT_RC_ADD, xmm, 2, i, 1);
		break;
	case PORT_VECTOR_DISTANCE:
		if (i == 0)
			port_rc_address(c, PORT_RC_LOAD, xmm, &port_row_code_one);
		else
			port_rc_load(c, xmm, i == 3 ? 1 : 0, i);
		if (i == 1)
			port_rc_with(c, PORT_RC_MUL, xmm, 1, 1, 1);
		break;
	case PORT_VECTOR_LEAST:
		port_rc_load(c, xmm, 0, i);
		port_rc_with(c, PORT_RC_MIN, xmm, 1, i, 1);
		break;
	case PORT_VECTOR_MOST:
		/* a >= b ? a : b, as b <= a: not the host's maximum, which takes
		   the second of two zeros */
		port_rc_load(c, xmm, 0, i);
		port_rc_load(c, 1, 1, i);
		port_rc_registers(c, PORT_RC_LOAD, 2, 1);
		port_rc_registers(c, PORT_RC_COMPARE, 2, xmm);
		port_rc_byte(c, PORT_RC_LESS_EQUAL);
		port_rc_registers(c, PORT_RC_AND, xmm, 2);
		port_rc_registers(c, PORT_RC_AND_NOT, 2, 1);
		port_rc_registers(c, PORT_RC_OR, xmm, 2);
		break;
	case PORT_VECTOR_BELOW: case PORT_VECTOR_NOT_BELOW:
	{
		int const less = c->step->vector_op == PORT_VECTOR_BELOW;
		port_rc_load(c, xmm, less ? 0 : 1, i);
		port_rc_load(c, 1, less ? 1 : 0, i);
		port_rc_registers(c, PORT_RC_COMPARE, xmm, 1);
		port_rc_byte(c, less ? PORT_RC_LESS : PORT_RC_LESS_EQUAL);
		port_rc_address(c, PORT_RC_AND, xmm, &port_row_code_one);
		break;
	}
	case PORT_VECTOR_ADDRESS:
		/* an output of the address register's step takes zeros */
		port_rc_zero(c, xmm);
		break;
	default:
		c->refused = 1;
		break;
	}
}

/* the dot products, in the loops' order; the register the sum is
   in (0 to 3 are used) */
static unsigned port_rc_dot(struct port_row_writer *c)
{
	port_rc_load(c, 0, 0, 0);
	port_rc_with(c, PORT_RC_MUL, 0, 1, 0, 3);
	port_rc_load(c, 1, 0, 1);
	port_rc_with(c, PORT_RC_MUL, 1, 1, 1, 3);
	port_rc_registers(c, PORT_RC_ADD, 0, 1);
	port_rc_load(c, 2, 0, 2);
	port_rc_with(c, PORT_RC_MUL, 2, 1, 2, 3);
	port_rc_registers(c, PORT_RC_ADD, 2, 0);
	if (c->step->vector_op == PORT_VECTOR_DOT3)
		return 2;
	if (c->step->vector_op == PORT_VECTOR_DOT_POINT)
	{
		port_rc_with(c, PORT_RC_ADD, 2, 1, 3, 3);
		return 2;
	}
	port_rc_load(c, 1, 0, 3);
	port_rc_with(c, PORT_RC_MUL, 1, 1, 3, 3);
	port_rc_registers(c, PORT_RC_ADD, 1, 2);
	return 1;
}

/* Runs the scalar operation on each of four vertices and puts the results
   back in the group's scratch rows.

   The generated code calls these helpers with the C calling convention
   (cdecl). Only ebx and esi need to keep their values across a call.
   The generated code does not keep the stack aligned for calls.
   Each host function aligns its own stack with -mstackrealign. */
static void port_row_code_scalar(__m128 *group, int scalar_op)
{
	float parts[4][4], lane[4], result[4][4];
	int i, l;
	for (i = 0; i < 4; i++)
	{
		__m128 part = group[(PORT_ROW_SCRATCH + i) * PORT_PROGRAM_GROUPS];
		_mm_storeu_ps(parts[i], part);
		/* Set the invalid-operation flag for port_row_code_run if an input is NaN.
		   Lighting can turn a NaN into zero before the output check sees it.
		   The loops can give a different result for the original input. */
		__asm__ volatile("minps %0, %0" : "+x"(part));
	}
	for (l = 0; l < 4; l++)
	{
		for (i = 0; i < 4; i++)
			lane[i] = parts[i][l];
		port_program_scalar((DWORD)scalar_op, lane, result[l]);
	}
	for (i = 0; i < 4; i++)
		group[(PORT_ROW_SCRATCH + i) * PORT_PROGRAM_GROUPS] =
			_mm_setr_ps(result[0][i], result[1][i], result[2][i], result[3][i]);
}

/* Computes the requested parts of a power or logarithm for four vertices in the scratch rows.
   The caller must ignore z. A power can still supply its whole power of two and its fraction.
   A logarithm can supply its exponent and mantissa. Both give 1 in w.
   If any lane needs the C library, all four use port_program_scalar.
   The low four bits of step hold the operation. The remaining bits hold the parts mask. */
static void port_row_code_exponent(__m128 *group, int step)
{
	__m128 result[4];
	int i;
	if (!port_row_exponent(step & 15, (unsigned)step >> 4, group[PORT_ROW_SCRATCH * PORT_PROGRAM_GROUPS], result))
		port_row_code_scalar(group, step & 15);
	else
		for (i = 0; i < 4; i++)
			group[(PORT_ROW_SCRATCH + i) * PORT_PROGRAM_GROUPS] = result[i];
}

static void port_row_code_indexed(__m128 *group, int constant)
{
	float address[4];
	__m128 part[4];
	int i;
	_mm_storeu_ps(address, group[PORT_ROW_ADDRESS * PORT_PROGRAM_GROUPS]);
	for (i = 0; i < 4; i++)
		part[i] = _mm_loadu_ps(port_program_constant(constant + port_address_step(address[i])));
	_MM_TRANSPOSE4_PS(part[0], part[1], part[2], part[3]);
	for (i = 0; i < 4; i++)
		group[(PORT_ROW_CONSTANT + i) * PORT_PROGRAM_GROUPS] = part[i];
}

/* Emit a call to the given function with the group and number as arguments. */
static void port_rc_call(struct port_row_writer *c, void (*to)(__m128 *group, int number), int number)
{
	port_rc_byte(c, 0x68);                  /* push number */
	port_rc_word(c, (DWORD)number);
	port_rc_byte(c, 0x53);                  /* push ebx */
	port_rc_byte(c, 0xe8);                  /* call to */
	port_rc_word(c, (DWORD)((uintptr_t)to - ((uintptr_t)c->at + 4)));
	port_rc_byte(c, 0x83);                  /* add esp, 8 */
	port_rc_byte(c, 0xc4);
	port_rc_byte(c, 8);
}

/* Returns 1 if port_rc_indexed may write instructions to read a constant through the address register.
   HALO2_PORT_VERTEX_INDEXED=0 makes it return 0. The generated code then calls port_row_code_indexed
   once per group. */
static int port_rc_indexed_inline(void)
{
	static int on = -1;
	if (on < 0)
	{
		char const *asked = getenv("HALO2_PORT_VERTEX_INDEXED");
		on = !(asked && !strcmp(asked, "0"));
	}
	return on;
}

/* Writes instructions to round each address down to an integer and save it in PORT_ROW_WHOLE.
   The step that writes the address register does this once so inline reads can reuse the integers.
   Register 0 holds the original floats. The code uses registers 0 to 2.

   Each lane converts to an integer toward zero and back to a float. If that float exceeds the original,
   the comparison gives all ones, which adds -1 to the integer. For a NaN the comparison gives zero. */
static void port_rc_whole(struct port_row_writer *c)
{
	port_rc_byte(c, 0xf3);                  /* cvttps2dq xmm1, xmm0 */
	port_rc_registers(c, 0x5b, 1, 0);
	port_rc_registers(c, 0x5b, 2, 1);       /* cvtdq2ps xmm2, xmm1 */
	port_rc_registers(c, PORT_RC_COMPARE, 0, 2);
	port_rc_byte(c, PORT_RC_LESS);
	port_rc_byte(c, 0x66);                  /* paddd xmm1, xmm0 */
	port_rc_registers(c, 0xfe, 1, 0);
	port_rc_byte(c, 0x66);                  /* movdqa [ebx + whole], xmm1 */
	port_rc_row(c, 0x7f, 1, PORT_ROW_WHOLE);
}

/* Writes code to read one constant per lane through the address register and put
   the four x values in one row, the four y values in the next, and so on.
   The step supplies an eight-bit constant number. When inline reads are off,
   the code calls port_row_code_indexed.

   For inline reads, port_rc_whole rounds each address down once when the step
   writes the address register. It converts toward zero and subtracts 1 if the
   result exceeds the address. This matches port_floorf for every float the
   conversion can hold. Each lane adds the step's constant number to that integer.
   An unsigned comparison rejects negative indices as well as indices above 191.
   The lane gets four zeros for a rejected index.

   A NaN, a number below -2^31 or a number at least 2^31 gives zeros either way.
   The call uses an offset of -256. The inline code uses -2^31 and subtracts 1
   for a number below -2^31. Adding any constant number from 0 to 255 leaves
   both results outside 0 to 191.

   The inline code transposes the four lanes with unpack and move instructions.
   It uses xmm0 through xmm5 and eax. No register holds a value from this step yet. */
static void port_rc_indexed(struct port_row_writer *c, int constant)
{
	DWORD const whole = (DWORD)PORT_ROW_PLACE(PORT_ROW_WHOLE);
	unsigned l;
	if (!port_rc_indexed_inline())
	{
		port_rc_call(c, port_row_code_indexed, constant);
		return;
	}
	for (l = 0; l < 4; l++)
	{
		port_rc_byte(c, 0x8b);              /* mov eax, [ebx + whole + 4 l] */
		port_rc_byte(c, 0x83);
		port_rc_word(c, whole + 4 * l);
		port_rc_byte(c, 0x05);              /* add eax, the step's constant number */
		port_rc_word(c, (DWORD)constant);
		port_rc_byte(c, 0x3d);              /* cmp eax, the constants' count */
		port_rc_word(c, (DWORD)PORT_VERTEX_CONSTANTS);
		port_rc_byte(c, 0x73);              /* jae: no constant's number, to the zeros (over 3 + 7 + 2 bytes) */
		port_rc_byte(c, 12);
		port_rc_byte(c, 0xc1);              /* shl eax, 4: a constant is four floats */
		port_rc_byte(c, 0xe0);
		port_rc_byte(c, 4);
		port_rc_byte(c, 0x0f);              /* movups xmm l, [eax + the constants] */
		port_rc_byte(c, 0x10);
		port_rc_byte(c, 0x80 | (l << 3));
		port_rc_word(c, (DWORD)(uintptr_t)&port_graphics.vertex_constants[0][0]);
		port_rc_byte(c, 0xeb);              /* jmp over the zeros (3 bytes) */
		port_rc_byte(c, 3);
		port_rc_zero(c, l);
	}
	/* lanes 0 to 3 in registers 0 to 3, each a constant's (x, y, z, w):
	   the rows of the first parts, the second, the third and the fourth */
	port_rc_registers(c, PORT_RC_LOAD, 4, 0);
	port_rc_registers(c, 0x14, 0, 1);            /* unpcklps: x0 x1 y0 y1 */
	port_rc_registers(c, 0x15, 4, 1);            /* unpckhps: z0 z1 w0 w1 */
	port_rc_registers(c, PORT_RC_LOAD, 5, 2);
	port_rc_registers(c, 0x14, 2, 3);            /* x2 x3 y2 y3 */
	port_rc_registers(c, 0x15, 5, 3);            /* z2 z3 w2 w3 */
	port_rc_registers(c, PORT_RC_LOAD, 1, 0);
	port_rc_registers(c, 0x16, 0, 2);            /* movlhps: x0 x1 x2 x3 */
	port_rc_registers(c, 0x12, 2, 1);            /* movhlps: y0 y1 y2 y3 */
	port_rc_registers(c, PORT_RC_LOAD, 3, 4);
	port_rc_registers(c, 0x16, 4, 5);            /* z0 z1 z2 z3 */
	port_rc_registers(c, 0x12, 5, 3);            /* w0 w1 w2 w3 */
	port_rc_row(c, PORT_RC_STORE, 0, PORT_ROW_CONSTANT + 0);
	port_rc_row(c, PORT_RC_STORE, 2, PORT_ROW_CONSTANT + 1);
	port_rc_row(c, PORT_RC_STORE, 4, PORT_ROW_CONSTANT + 2);
	port_rc_row(c, PORT_RC_STORE, 5, PORT_ROW_CONSTANT + 3);
}

/* the rows each part of a result goes to: its temporary's (the position's is output 0) and the output's, -1 where it goes
   nowhere */
struct port_rc_rows
{
	int temporary[4], output[4];
};

static struct port_rc_rows port_rc_rows_of(struct port_row_step const *s, int is_scalar)
{
	unsigned const mask = is_scalar ? s->scalar_mask : s->vector_mask;
	struct port_rc_rows to;
	int const first = port_row_holding(is_scalar ? s->scalar_row : s->vector_row);
	int i;
	for (i = 0; i < 4; i++)
	{
		unsigned const bit = 8u >> i;
		to.temporary[i] = mask & bit ? first + i : -1;
		to.output[i] = s->output_from_scalar == is_scalar && (s->output_mask & bit) ? s->output_row + i : -1;
	}
	return to;
}

/* part i of a result to its rows, the output's after the temporary's: an output 0 that the step writes stands, as in the
   words' interpreter */
static void port_rc_store(struct port_row_writer *c, unsigned xmm, struct port_rc_rows const *to, int i)
{
	if (to->temporary[i] >= 0)
		port_rc_row(c, PORT_RC_STORE, xmm, to->temporary[i]);
	if (to->output[i] >= 0)
		port_rc_row(c, PORT_RC_STORE, xmm, to->output[i]);
}

/* the parts of C that the mask names into the scratch rows, by way of xmm */
static void port_rc_scratch(struct port_row_writer *c, unsigned xmm, unsigned mask)
{
	int i;
	for (i = 0; i < 4; i++)
		if (mask & (8u >> i))
		{
			port_rc_load(c, xmm, 2, i);
			port_rc_row(c, PORT_RC_STORE, xmm, PORT_ROW_SCRATCH + i);
		}
}

/* the move of C (scalar operation 1): 1 where its parts wait in the scratch rows, 0 where they are one value, in xmm */
static int port_rc_scalar_move(struct port_row_writer *c, unsigned xmm)
{
	struct port_row_step const *s = c->step;
	int i, first = -1, several = 0;
	for (i = 0; i < 4; i++)
		if (s->scalar_parts & (8u >> i))
		{
			if (first < 0)
				first = i;
			several |= s->c[i] != s->c[first];
		}
	if (several)
		port_rc_scratch(c, xmm, s->scalar_parts);
	else
		port_rc_load(c, xmm, 2, first);
	return several;
}

/* Writes instructions to put the clamped reciprocal of C's first part in xmm.
   The instructions use registers 1 through 3. They clamp the magnitude with a maximum
   against the lower bound and a minimum against the upper bound. Each bound comes
   first because both instructions keep the second operand for a NaN or a tie.
   The result gets a negative sign only where the reciprocal is below zero. */
static void port_rc_scalar_rcc(struct port_row_writer *c, unsigned xmm)
{
	port_rc_address(c, PORT_RC_LOAD, 1, &port_row_code_one);
	port_rc_with(c, PORT_RC_DIV, 1, 2, 0, 2);               /* 1: the reciprocal */
	port_rc_address(c, PORT_RC_LOAD, 2, &port_row_code_sign);
	port_rc_registers(c, PORT_RC_AND_NOT, 2, 1);            /* 2: its size */
	port_rc_address(c, PORT_RC_LOAD, 3, &port_row_code_least);
	port_rc_registers(c, PORT_RC_MAX, 3, 2);
	port_rc_address(c, PORT_RC_LOAD, xmm, &port_row_code_most);
	port_rc_registers(c, PORT_RC_MIN, xmm, 3);
	port_rc_zero(c, 2);
	port_rc_registers(c, PORT_RC_COMPARE, 1, 2);
	port_rc_byte(c, PORT_RC_LESS);
	port_rc_address(c, PORT_RC_AND, 1, &port_row_code_sign);
	port_rc_registers(c, PORT_RC_XOR, xmm, 1);
}

/* the scalar result: one value for every part in xmm (0 returned), or each needed part in its scratch row (1).
   Registers 1 to 3 are used */
static int port_rc_scalar(struct port_row_writer *c, unsigned xmm)
{
	switch (c->step->scalar_op)
	{
	case PORT_SCALAR_MOVE:
		return port_rc_scalar_move(c, xmm);
	case PORT_SCALAR_OVER:
		port_rc_address(c, PORT_RC_LOAD, xmm, &port_row_code_one);
		port_rc_with(c, PORT_RC_DIV, xmm, 2, 0, 1);
		return 0;
	case PORT_SCALAR_OVER_HELD:
		port_rc_scalar_rcc(c, xmm);
		return 0;
	case PORT_SCALAR_OVER_ROOT:
		port_rc_address(c, PORT_RC_LOAD, 1, &port_row_code_sign);
		port_rc_with(c, PORT_RC_AND_NOT, 1, 2, 0, 2);
		port_rc_registers(c, PORT_RC_SQRT, 1, 1);
		port_rc_address(c, PORT_RC_LOAD, xmm, &port_row_code_one);
		port_rc_registers(c, PORT_RC_DIV, xmm, 1);
		return 0;
	default:
		port_rc_scratch(c, xmm, 15u);
		if (port_row_exponent_only(c->step->scalar_op, c->step->scalar_parts))
			port_rc_call(c, port_row_code_exponent, c->step->scalar_op | c->step->scalar_parts << 4);
		else
			port_rc_call(c, port_row_code_scalar, c->step->scalar_op);
		return 1;
	}
}

/* whether each part of the vector result can go to its rows as soon as it is made: no later part reads them */
static int port_rc_straight(struct port_row_writer *c, struct port_rc_rows const *to)
{
	unsigned const parts = c->step->vector_parts;
	int i, j, k;
	for (i = 0; i < 4; i++)
		for (j = i + 1; j < 4; j++)
			for (k = 0; k < 3 && (parts & (8u >> i)) && (parts & (8u >> j)); k++)
			{
				int const row = port_rc_operand(c, k, j).row;
				if (row >= 0 && (row == to->temporary[i] || row == to->output[i]))
					return 0;
			}
	return 1;
}

/* Writes instructions to compute the vector result and store its parts in their rows.
   Store each part immediately if the check finds no possible row conflict anywhere in the vector.
   A dot product always allows this because the sum is complete before the first store.
   Otherwise, keep parts x through w in xmm3 through xmm6 until all reads are done.
   This leaves xmm7 free to hold the scalar result. */
static void port_rc_vector_result(struct port_row_writer *c)
{
	struct port_row_step const *s = c->step;
	struct port_rc_rows const to = port_rc_rows_of(s, 0);
	int const dot = s->vector_op >= PORT_VECTOR_DOT3 && s->vector_op <= PORT_VECTOR_DOT4;
	int const straight = dot || port_rc_straight(c, &to);
	unsigned const sum = dot ? port_rc_dot(c) : 0;
	int i;
	for (i = 0; i < 4; i++)
		if (s->vector_parts & (8u >> i))
		{
			if (!dot)
				port_rc_vector(c, straight ? 0 : 3 + (unsigned)i, i);
			if (straight)
				port_rc_store(c, sum, &to, i);
		}
	for (i = 0; i < 4 && !straight; i++)
		if (s->vector_parts & (8u >> i))
			port_rc_store(c, 3 + (unsigned)i, &to, i);
}

/* one step. The scalar result is made first, as it reads before anything is written, and stored last */
static void port_rc_step(struct port_row_writer *c)
{
	struct port_row_step const *s = c->step;
	struct port_rc_rows const to = port_rc_rows_of(s, 1);
	unsigned const scalar = 7;
	int i, in_scratch = 0;
	if (s->constant == PORT_STEP_CONSTANT_INDEXED)
		port_rc_indexed(c, (int)s->constant_index);
	if (s->scalar_parts)
		in_scratch = port_rc_scalar(c, scalar);
	if (s->vector_op == PORT_VECTOR_ADDRESS)
	{
		port_rc_load(c, 0, 0, 0);
		port_rc_row(c, PORT_RC_STORE, 0, PORT_ROW_ADDRESS);
		port_rc_whole(c);
	}
	if (s->vector_parts)
		port_rc_vector_result(c);
	for (i = 0; i < 4; i++)
		if (s->scalar_parts & (8u >> i))
		{
			if (in_scratch)
				port_rc_row(c, PORT_RC_LOAD, scalar, PORT_ROW_SCRATCH + i);
			port_rc_store(c, scalar, &to, i);
		}
}

/* Writes instructions to check the output parts a vertex uses for NaNs.
   A minimum with a NaN in either operand sets the processor's invalid-operation
   flag. port_row_code_run checks that flag to decide whether to rerun the block
   in the loops. Successive pairs cycle through eight registers so checks on
   different registers can run independently. */
static void port_rc_look(struct port_row_writer *c)
{
	/* Follow port_row_results in graphics_program_rows.c. Only fog and point size use a single part. */
	static unsigned char const results[] = { 0, 3, 4, 9, 10, 11, 12, PORT_OUTPUT_BACK_COLOR, PORT_OUTPUT_BACK_SPECULAR,
		PORT_OUTPUT_FOG, PORT_OUTPUT_POINT_SIZE };
	enum { RESULTS = sizeof(results) / sizeof(results[0]), WHOLE = RESULTS - 2 };
	/* PORT_PROGRAM_PLACE has one result, the position (results[0]). PORT_PROGRAM_REST has all the others. */
	int const first = port_row_shape.part == PORT_PROGRAM_REST ? 1 : 0;
	int const end = port_row_shape.part == PORT_PROGRAM_PLACE ? 1 : RESULTS;
	int k, i, n = 0;
	for (k = first; k < end; k++)
	{
		if (results[k] && !(port_row_shape.outputs & (1u << results[k])))
			continue;
		for (i = 0; i < (k < WHOLE ? 4 : 1); i++, n++)
			port_rc_row(c, n & 1 ? PORT_RC_MIN : PORT_RC_LOAD, (unsigned)(n >> 1) & 7,
				PORT_ROW_OUTPUT + 4 * results[k] + i);
	}
	if (n & 1)
		port_rc_registers(c, PORT_RC_MIN, (unsigned)(n >> 1) & 7, (unsigned)(n >> 1) & 7);
}

/* Writes x86 code for count steps of port_row_steps at `at`.
   Returns 1 if the code can run. Returns 0 if the writer rejects any step.
   In either case, *end points to the first byte after the code written.
   The caller must reserve PORT_ROW_CODE_STEP bytes per step and one extra
   share for entry and exit together. The writer does not check room. */
static int port_row_code_write(unsigned char *at, size_t room, int count, unsigned char **end)
{
	struct port_row_writer c;
	unsigned char *loop;
	int k;
	(void)room;
	c.at = at;
	c.refused = 0;
	port_rc_byte(&c, 0x53);                 /* push ebx */
	port_rc_byte(&c, 0x56);                 /* push esi */
	port_rc_byte(&c, 0x8b);                 /* mov ebx, [esp + 12]: the group's rows */
	port_rc_byte(&c, 0x5c);
	port_rc_byte(&c, 0x24);
	port_rc_byte(&c, 12);
	port_rc_byte(&c, 0x8b);                 /* mov esi, [esp + 16]: the groups */
	port_rc_byte(&c, 0x74);
	port_rc_byte(&c, 0x24);
	port_rc_byte(&c, 16);
	loop = c.at;
	for (k = 0; k < count && !c.refused; k++)
	{
		c.step = &port_row_steps[k];
		port_rc_step(&c);
	}
	port_rc_look(&c);
	port_rc_byte(&c, 0x83);                 /* add ebx, 16: the next group */
	port_rc_byte(&c, 0xc3);
	port_rc_byte(&c, (unsigned)sizeof(__m128));
	port_rc_byte(&c, 0x4e);                 /* dec esi */
	port_rc_byte(&c, 0x0f);                 /* jnz loop */
	port_rc_byte(&c, 0x85);
	port_rc_word(&c, (DWORD)((uintptr_t)loop - ((uintptr_t)c.at + 4)));
	port_rc_byte(&c, 0x5e);                 /* pop esi */
	port_rc_byte(&c, 0x5b);                 /* pop ebx */
	port_rc_byte(&c, 0xc3);                 /* ret */
	*end = c.at;
	return !c.refused;
}
