/* This part of graphics_combiners_eight.c writes a draw's eight-pixel
   program as machine code for 32-bit x86.
   Start at port_mix_write_code. It stores the constants and writes the
   instructions that set up the registers. port_mix_write then walks the
   steps, chooses registers for their values and writes each step's bytes. */

/* Emits an AVX or SSE instruction's prefix and opcode. The caller emits the operands
   next, with port_mix_place or as a byte.
   PREFIX stands for the byte that SSE has ahead of 0x0f: 0 for none, 1 for 0x66, 2 for 0xf3.
   FIRST is the first source register, which AVX encodes in its prefix, or -1 when it is absent.
   With twice, SSE operations with two sources use the destination as their first source.
   0xc5 begins AVX's prefix of two bytes. 0x84 in the second says that the register operand
   is one of 0 to 7 and that the vectors have 256 bits. */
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

/* Emits an instruction's operands: register INTO, and value AT where it is now. AT may be
   in a register, in the number pool (relative to ecx), or in the span's registers
   and the kept slots that follow them (relative to eax). For a store, INTO is the register that is stored. */
static void port_mix_place(struct port_mix *m, int into, int at)
{
	struct port_mix_value const *v = &m->v[at];
	unsigned r = (unsigned)into << 3;
	if (v->held >= 0)
		port_code_register_byte(&m->code, (unsigned)into, (unsigned)v->held);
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

/* Returns a register for a new value outside the keep mask, preferably an empty one.
   Otherwise it takes the register whose next use is farthest away, counting
   the distance three times for a value already in memory. If memory does not have the
   value that was there, the function first emits a store to a kept slot.
   The mask must leave out at least one of the eight registers. */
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
		port_mix_put(m, PORT_CODE_STORE, 0, -1);
		v->held = -1;
		v->home = (short)place;
		port_mix_place(m, best, m->in[best]);
	}
	v->held = -1;
	m->in[best] = -1;
	return best;
}

/* Returns the register that holds value AT. If none does, it first emits a load
   into a register outside the keep mask. For zero it clears the register with XOR instead. */
static int port_mix_load(struct port_mix *m, int at, unsigned keep)
{
	struct port_mix_value *v = &m->v[at];
	int r = v->held;
	if (r >= 0)
		return r;
	r = port_mix_register(m, keep);
	if (at == 0)
	{
		/* 0: vxorps r, r, r for AVX or xorps r, r for SSE */
		port_mix_put(m, PORT_CODE_XOR, 0, r);
		port_code_register_byte(&m->code, (unsigned)r, (unsigned)r);
	}
	else
	{
		port_mix_put(m, PORT_CODE_LOAD, 0, -1);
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
	port_mix_put(m, PORT_CODE_LOAD, 0, -1);
	port_code_register_byte(&m->code, (unsigned)into, (unsigned)from);
}

/* the registers that hold any of three operands, one bit each */
static unsigned port_mix_held_of(struct port_mix const *m, int const operand_indices[3])
{
	return port_mix_held(m, operand_indices[0]) | port_mix_held(m, operand_indices[1]) |
		port_mix_held(m, operand_indices[2]);
}

/* Each of the next three functions emits one step and returns its result register. */

/* All ones where the bit is clear. AVX uses vcvttps2dq, vpand, vpcmpeqd.
   SSE uses cvttps2dq, pand, pcmpeqd. */
static int port_mix_write_bit(struct port_mix *m, int const operand_indices[3])
{
	int const into = port_mix_register(m, port_mix_held_of(m, operand_indices));
	port_mix_put(m, PORT_CODE_TRUNCATE & 0xff, 2, -1);
	port_mix_place(m, into, operand_indices[0]);
	port_mix_put(m, PORT_CODE_INT_AND & 0xff, 1, into);
	port_mix_place(m, into, operand_indices[1]);
	port_mix_put(m, PORT_CODE_INT_EQUAL & 0xff, 1, into);
	port_mix_place(m, into, operand_indices[2]);
	return into;
}

/* Select AB where the first operand is all ones and CD where it is zero.
   AVX uses vblendvps into, CD, AB, mask. */
static int port_mix_write_pick(struct port_mix *m, int const operand_indices[3])
{
	unsigned keep = port_mix_held_of(m, operand_indices);
	int const mask = port_mix_load(m, operand_indices[0], keep);
	int other, into, rest;
	keep |= 1u << mask;
	other = port_mix_load(m, operand_indices[2], keep);
	keep |= 1u << other;
	into = port_mix_register(m, keep);
	if (!m->twice)
	{
		port_code_byte(&m->code, 0xc4);
		port_code_byte(&m->code, 0xe3);
		port_code_byte(&m->code, 0x05 | ((~(unsigned)other & 15u) << 3));
		port_code_byte(&m->code, 0x4a);
		port_mix_place(m, into, operand_indices[1]);
		port_code_byte(&m->code, (unsigned)mask << 4);
		return into;
	}
	/* (the mask is all ones or 0, port_mix_write_bit's: its part of AB, and CD's
	   where it is clear) */
	rest = port_mix_register(m, keep | 1u << into);
	port_mix_copy(m, into, mask);
	port_mix_copy(m, rest, into);
	port_mix_put(m, PORT_CODE_AND_NOT, 0, -1);
	port_code_register_byte(&m->code, (unsigned)rest, (unsigned)other);
	port_mix_put(m, PORT_CODE_AND, 0, -1);
	port_mix_place(m, into, operand_indices[1]);
	port_mix_put(m, PORT_CODE_OR, 0, -1);
	port_code_register_byte(&m->code, (unsigned)into, (unsigned)rest);
	return into;
}

/* Emit a sum, difference, product or bound and return its result register.
   The result can reuse a register that this instruction reads for the
   last time. Save the second operand's original register in before so
   port_mix_place can still encode the read. Restore the new assignment
   from after once the instruction is complete. */
static int port_mix_write_arithmetic(struct port_mix *m, struct port_mix_step const *step, unsigned op,
	int const operand_indices[3])
{
	static unsigned char const codes[] = {
		[PORT_MIX_ADD] = PORT_CODE_ADD, [PORT_MIX_SUB] = PORT_CODE_SUB, [PORT_MIX_MUL] = PORT_CODE_MUL,
		[PORT_MIX_LEAST] = PORT_CODE_MIN, [PORT_MIX_MOST] = PORT_CODE_MAX
	};
	signed char before, after;
	unsigned keep;
	int x = operand_indices[0], y = operand_indices[1], first, into, k;
	if ((op == PORT_MIX_ADD || op == PORT_MIX_MUL) && m->v[x].held < 0 && m->v[y].held >= 0)
	{
		x = operand_indices[1];
		y = operand_indices[0];
	}
	first = port_mix_load(m, x, port_mix_held(m, y));
	/* the operands no later step reads give their registers up
	   before the result takes one. Their kept slots wait for
	   port_mix_let_go, since this step may still read an operand there */
	before = m->v[y].held;
	keep = (1u << first) | port_mix_held(m, y);
	for (k = 0; k < 2; k++)
	{
		struct port_mix_value *o = &m->v[operand_indices[k]];
		o->next = step->after[k];
		if (o->next == PORT_MIX_NEVER && o->held >= 0)
		{
			keep &= ~(1u << o->held);
			m->in[o->held] = -1;
			o->held = -1;
		}
	}
	/* In four lanes keep the copy of the first operand, if needed,
	   from overwriting the second before it is read. */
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

/* Writes the code of each step in order. Stops early once m->failed is set. */
static void port_mix_write(struct port_mix *m)
{
	int i;
	for (i = 0; i < m->step_count && !m->failed; i++)
	{
		struct port_mix_step const *step = &m->steps[i];
		struct port_mix_value *v = &m->v[step->value];
		int operand_indices[3], operands = port_mix_operands(m, step, operand_indices);
		m->now = i;
		if (step->part >= 0)
		{
			/* vmovaps [edx + 32 * part], first for AVX or movaps for SSE */
			int const first = port_mix_load(m, operand_indices[0], 0);
			port_mix_put(m, PORT_CODE_STORE, 0, -1);
			port_code_byte(&m->code, 0x42 | ((unsigned)first << 3));
			port_code_byte(&m->code, 32u * (unsigned)step->part);
		}
		else
		{
			int const into = v->op == PORT_MIX_BIT ? port_mix_write_bit(m, operand_indices) :
				v->op == PORT_MIX_PICK ? port_mix_write_pick(m, operand_indices) :
				port_mix_write_arithmetic(m, step, v->op, operand_indices);
			v->held = (signed char)into;
			m->in[into] = step->value;
		}
		port_mix_let_go(m, step, operand_indices, operands);
	}
}

/* port_mix_moved updates the address of the number pool after a cached
   program moves to another region. The pool starts at the new region.
   The first two instructions load pointers from the stack. The pointer
   at [esp + 4] goes into eax and points to the span's registers.
   The pointer at [esp + 8] goes into edx and points to the output colors.
   The next instruction loads ecx with the pool address. Its address
   field starts 9 bytes from the first instruction. */
#define PORT_MIX_ECX 9

static void port_mix_moved(unsigned char *region, unsigned start)
{
	uint32_t numbers = (uint32_t)(uintptr_t)region;
	memcpy(region + start + PORT_MIX_ECX, &numbers, sizeof(numbers));
}

/* Writes the constants that the steps read to the region's start, each in
   eight lanes, and sets each one's home to its place there. Returns 1, or 0
   when there are more than PORT_MIX_NUMBERS. */
static int port_mix_pool(struct port_mix *m, unsigned char *region)
{
	int i, k, lane;
	m->numbers = 0;
	m->pool = (float (*)[PORT_WIDE_MOST_LANES])(void *)region;
	for (i = m->step_count; i-- > 0; )
	{
		int operand_indices[3], operands = port_mix_operands(m, &m->steps[i], operand_indices);
		for (k = 0; k < operands; k++)
		{
			struct port_mix_value *v = &m->v[operand_indices[k]];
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

/* Write the constants and machine code into region. The caller must
   provide room for PORT_MIX_NUMBERS vectors of eight floats each,
   rounded up to a multiple of 64 bytes. The writer fills the constant
   pool and its padding before it checks the space for instructions.
   Set *start to the byte offset of the first instruction. Return the
   total bytes used, including the constants and padding, or 0 if the
   program does not fit.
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
	/* Clear the padding so the same program has the same bytes at the same address. */
	memset(region + (size_t)m->numbers * sizeof(m->pool[0]), 0, *start - (size_t)m->numbers * sizeof(m->pool[0]));
	m->code.at = region + *start;
	m->code.end = region + bytes;
	m->code.failed = 0;
	port_code_u32_le(&m->code, PORT_CODE_LOAD_SPAN);   /* mov eax, [esp + 4]: the span's registers */
	port_code_u32_le(&m->code, 0x0824548bu);   /* mov edx, [esp + 8]: the output colors */
	port_code_byte(&m->code, 0xb9);            /* mov ecx, the pool's address (PORT_MIX_ECX) */
	port_code_u32_le(&m->code, (uint32_t)(uintptr_t)region);
	port_mix_write(m);
	/* ret, with vzeroupper first for AVX */
	if (twice)
		port_code_byte(&m->code, PORT_CODE_RET);
	else
		port_code_u32_le(&m->code, 0xc377f8c5u);
	return m->failed || m->code.failed ? 0 : (unsigned)(m->code.at - region);
}
