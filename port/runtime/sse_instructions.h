/* port/runtime/sse_instructions.h decodes x86 SSE instructions for sse_fixup.c.
   Start at port_sse_decode. It finds the memory address without reading it.
   For packed operations, which work on several values in one register,
   port_sse_compute uses a copy of the operand supplied by the caller. */
#ifndef PORT_SSE_INSTRUCTIONS_H
#define PORT_SSE_INSTRUCTIONS_H

/* an instruction to be done: a move, or a packed one that computes */
struct port_sse_instruction
{
	uint32_t address;      /* the memory operand */
	unsigned int length;   /* the instruction's bytes */
	unsigned int xmm;      /* the XMM register, 0 to 7 */
	int store;             /* 1 writes memory, 0 reads it for a load or computation */
	unsigned int packed;   /* 0: a move; else the PORT_SSE_KEY of one that computes */
	unsigned int number;   /* the immediate byte following the operand, if present */
	const char *name;      /* the instruction, for the report */
};

/* Identify the instruction by its prefix (0, 0x66, 0xf3 or 0xf2) and
   the opcode byte following 0x0f. */
#define PORT_SSE_KEY(prefix, code) ((prefix) << 8 | (code))

/* Packed SSE and SSE2 instructions that take an XMM register and a 16-byte
   memory operand, with no trailing immediate byte. Instructions that read
   only eight bytes from memory (cvtps2pd, cvtdq2pd) need no 16-byte
   alignment and are omitted. */
#define PORT_SSE_PACKED(EACH) \
	EACH(0, 0x14, "unpcklps") EACH(0, 0x15, "unpckhps") EACH(0, 0x51, "sqrtps") EACH(0, 0x52, "rsqrtps") EACH(0, 0x53, "rcpps") \
	EACH(0, 0x54, "andps") EACH(0, 0x55, "andnps") EACH(0, 0x56, "orps") EACH(0, 0x57, "xorps") EACH(0, 0x58, "addps") \
	EACH(0, 0x59, "mulps") EACH(0, 0x5b, "cvtdq2ps") EACH(0, 0x5c, "subps") EACH(0, 0x5d, "minps") EACH(0, 0x5e, "divps") \
	EACH(0, 0x5f, "maxps") \
	EACH(0x66, 0x14, "unpcklpd") EACH(0x66, 0x15, "unpckhpd") EACH(0x66, 0x51, "sqrtpd") EACH(0x66, 0x54, "andpd") \
	EACH(0x66, 0x55, "andnpd") EACH(0x66, 0x56, "orpd") EACH(0x66, 0x57, "xorpd") EACH(0x66, 0x58, "addpd") EACH(0x66, 0x59, "mulpd") \
	EACH(0x66, 0x5a, "cvtpd2ps") EACH(0x66, 0x5b, "cvtps2dq") EACH(0x66, 0x5c, "subpd") EACH(0x66, 0x5d, "minpd") \
	EACH(0x66, 0x5e, "divpd") EACH(0x66, 0x5f, "maxpd") EACH(0xf3, 0x5b, "cvttps2dq") EACH(0x66, 0xe6, "cvttpd2dq") \
	EACH(0xf2, 0xe6, "cvtpd2dq") \
	EACH(0x66, 0x60, "punpcklbw") EACH(0x66, 0x61, "punpcklwd") EACH(0x66, 0x62, "punpckldq") EACH(0x66, 0x63, "packsswb") \
	EACH(0x66, 0x64, "pcmpgtb") EACH(0x66, 0x65, "pcmpgtw") EACH(0x66, 0x66, "pcmpgtd") EACH(0x66, 0x67, "packuswb") \
	EACH(0x66, 0x68, "punpckhbw") EACH(0x66, 0x69, "punpckhwd") EACH(0x66, 0x6a, "punpckhdq") EACH(0x66, 0x6b, "packssdw") \
	EACH(0x66, 0x6c, "punpcklqdq") EACH(0x66, 0x6d, "punpckhqdq") EACH(0x66, 0x74, "pcmpeqb") EACH(0x66, 0x75, "pcmpeqw") \
	EACH(0x66, 0x76, "pcmpeqd") EACH(0x66, 0xd1, "psrlw") EACH(0x66, 0xd2, "psrld") EACH(0x66, 0xd3, "psrlq") EACH(0x66, 0xd4, "paddq") \
	EACH(0x66, 0xd5, "pmullw") EACH(0x66, 0xd8, "psubusb") EACH(0x66, 0xd9, "psubusw") EACH(0x66, 0xda, "pminub") EACH(0x66, 0xdb, "pand") \
	EACH(0x66, 0xdc, "paddusb") EACH(0x66, 0xdd, "paddusw") EACH(0x66, 0xde, "pmaxub") EACH(0x66, 0xdf, "pandn") EACH(0x66, 0xe0, "pavgb") \
	EACH(0x66, 0xe1, "psraw") EACH(0x66, 0xe2, "psrad") EACH(0x66, 0xe3, "pavgw") EACH(0x66, 0xe4, "pmulhuw") EACH(0x66, 0xe5, "pmulhw") \
	EACH(0x66, 0xe8, "psubsb") EACH(0x66, 0xe9, "psubsw") EACH(0x66, 0xea, "pminsw") EACH(0x66, 0xeb, "por") EACH(0x66, 0xec, "paddsb") \
	EACH(0x66, 0xed, "paddsw") EACH(0x66, 0xee, "pmaxsw") EACH(0x66, 0xef, "pxor") EACH(0x66, 0xf1, "psllw") EACH(0x66, 0xf2, "pslld") \
	EACH(0x66, 0xf3, "psllq") EACH(0x66, 0xf4, "pmuludq") EACH(0x66, 0xf5, "pmaddwd") EACH(0x66, 0xf6, "psadbw") EACH(0x66, 0xf8, "psubb") \
	EACH(0x66, 0xf9, "psubw") EACH(0x66, 0xfa, "psubd") EACH(0x66, 0xfb, "psubq") EACH(0x66, 0xfc, "paddb") EACH(0x66, 0xfd, "paddw") \
	EACH(0x66, 0xfe, "paddd")

/* The trailing byte selects the comparison or the parts to shuffle. */
#define PORT_SSE_NUMBERED(EACH) \
	EACH(0, 0xc2, "cmpps") EACH(0x66, 0xc2, "cmppd") EACH(0, 0xc6, "shufps") EACH(0x66, 0xc6, "shufpd") \
	EACH(0x66, 0x70, "pshufd") EACH(0xf3, 0x70, "pshufhw") EACH(0xf2, 0x70, "pshuflw")

/* Run the instruction in text with FROM in xmm1 and the destination TO in xmm0. */
#define PORT_SSE_RUN(text, to, from) \
	__asm__ __volatile__("movups (%0), %%xmm0\n\tmovups (%1), %%xmm1\n\t" text " %%xmm1, %%xmm0\n\tmovups %%xmm0, (%0)" \
		: : "r"(to), "r"(from) : "xmm0", "xmm1", "memory")

/* Run the packed instruction KEY (a PORT_SSE_KEY) and store the result in
   the thread's saved register TO. FROM holds the 16 bytes read from memory.
   NUMBER is the immediate byte following the operand. It selects the compare, or the
   parts that a shuffle takes. Other instructions ignore it. Use the thread's
   rounding mode in *MXCSR and add any new exception flags to those already
   set there. Restore the handler's own MXCSR before returning. */
static void port_sse_compute(unsigned int key, unsigned int number, unsigned char *to, const unsigned char *from, uint32_t *mxcsr)
{
	uint32_t own, word = (*mxcsr & ~0x3fu) | 0x1f80; /* the six exception flags (0x3f) cleared, all six exceptions masked (0x1f80) */
	uint32_t to_words[4], from_words[4], result[4];
	unsigned int i;
	memcpy(to_words, to, 16);
	memcpy(from_words, from, 16);
	__asm__ __volatile__("stmxcsr %0" : "=m"(own));
	__asm__ __volatile__("ldmxcsr %0" : : "m"(word));
	switch (key)
	{
#define PORT_SSE_CASE(prefix, code, name) case PORT_SSE_KEY(prefix, code): PORT_SSE_RUN(name, to, from); break;
	PORT_SSE_PACKED(PORT_SSE_CASE)
#undef PORT_SSE_CASE
	case PORT_SSE_KEY(0, 0xc2):    /* cmpps */
	case PORT_SSE_KEY(0x66, 0xc2): /* cmppd */
		/* Only the low three bits select the comparison. The assembler needs a literal for each. */
		switch (number & 7)
		{
#define PORT_SSE_COMPARE(n) \
		case n: \
			if (key == PORT_SSE_KEY(0, 0xc2)) \
				PORT_SSE_RUN("cmpps $" #n ",", to, from); \
			else \
				PORT_SSE_RUN("cmppd $" #n ",", to, from); \
			break;
		PORT_SSE_COMPARE(0) PORT_SSE_COMPARE(1) PORT_SSE_COMPARE(2) PORT_SSE_COMPARE(3)
		PORT_SSE_COMPARE(4) PORT_SSE_COMPARE(5) PORT_SSE_COMPARE(6) PORT_SSE_COMPARE(7)
#undef PORT_SSE_COMPARE
		}
		break;
	case PORT_SSE_KEY(0, 0xc6): /* shufps: two 32-bit parts from the register, two from the operand */
		for (i = 0; i < 4; i++)
			result[i] = (i < 2 ? to_words : from_words)[number >> (2 * i) & 3];
		memcpy(to, result, 16);
		break;
	case PORT_SSE_KEY(0x66, 0xc6): /* shufpd: one 64-bit half from the register, one from the operand */
		if (number & 1)
			memcpy(to, to + 8, 8);
		memcpy(to + 8, number & 2 ? from + 8 : from, 8);
		break;
	case PORT_SSE_KEY(0x66, 0x70): /* pshufd: four 32-bit parts selected from the operand */
		for (i = 0; i < 4; i++)
			result[i] = from_words[number >> (2 * i) & 3];
		memcpy(to, result, 16);
		break;
	case PORT_SSE_KEY(0xf3, 0x70): /* pshufhw: shuffle the high half */
	case PORT_SSE_KEY(0xf2, 0x70): /* pshuflw: shuffle the low half */
	{
		/* Select four 16-bit parts, possibly repeated. Keep the other half intact. */
		memcpy(to, from, 16);
		const unsigned int offset = (key >> 8) == 0xf3 ? 8 : 0;
		for (i = 0; i < 4; i++)
			memcpy(to + offset + 2 * i, from + offset + 2 * (number >> (2 * i) & 3), 2);
		break;
	}
	}
	__asm__ __volatile__("stmxcsr %0" : "=m"(word));
	__asm__ __volatile__("ldmxcsr %0" : : "m"(own));
	*mxcsr |= word & 0x3f;
}

/* the four bytes there as a number, the lowest first */
static uint32_t port_sse_word(const unsigned char *bytes)
{
	return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

/* Moves that require 16-byte alignment, by the byte after 0x0f.
   The two names apply without a prefix and with 0x66, respectively.
   NULL skips an eight-byte MMX move that needs no alignment. */
static const struct
{
	unsigned char second, store;
	const char *name, *name_66;
} port_sse_moves[] = {
	{0x28, 0, "movaps", "movapd"},
	{0x29, 1, "movaps", "movapd"},
	{0x2b, 1, "movntps", "movntpd"},
	{0x6f, 0, NULL, "movdqa"},
	{0x7f, 1, NULL, "movdqa"},
	{0xe7, 1, NULL, "movntdq"},
};

/* Return 1 if the prefix (0 for none) and second byte identify a supported
   instruction. Set store, packed and name in *instruction and set *has_number
   if a comparison or shuffle byte follows the memory operand. */
static int port_sse_kind(unsigned int prefix, unsigned int second, struct port_sse_instruction *instruction, int *has_number)
{
	size_t i;
	instruction->store = instruction->packed = 0;
	*has_number = 0;
	for (i = 0; (prefix == 0 || prefix == 0x66) && i < sizeof(port_sse_moves) / sizeof(port_sse_moves[0]); i++)
		if (port_sse_moves[i].second == second)
		{
			instruction->store = port_sse_moves[i].store;
			instruction->name = prefix ? port_sse_moves[i].name_66 : port_sse_moves[i].name;
			return instruction->name != NULL;
		}
	instruction->packed = PORT_SSE_KEY(prefix, second);
	switch (instruction->packed)
	{
#define PORT_SSE_NAME(prefix, code, text) \
	case PORT_SSE_KEY(prefix, code): instruction->name = text; return 1;
#define PORT_SSE_NUMBERED_NAME(prefix, code, text) \
	case PORT_SSE_KEY(prefix, code): *has_number = 1; instruction->name = text; return 1;
	PORT_SSE_PACKED(PORT_SSE_NAME)
	PORT_SSE_NUMBERED(PORT_SSE_NUMBERED_NAME)
#undef PORT_SSE_NAME
#undef PORT_SSE_NUMBERED_NAME
	default:
		instruction->name = NULL;
		return 0;
	}
}

/* Return the memory operand's 32-bit address and advance *at past its
   encoding. The first byte (ModRM) gives the addressing mode and the
   base register. An rm value of 4 introduces a second byte (SIB) that
   gives the scale, index and base. An index of 4 means no index.
   In mode 0, a base of 5 in either byte means no base register and a
   four-byte displacement. Mode 1 adds a signed one-byte displacement.
   Mode 2 adds a four-byte displacement. */
static uint32_t port_sse_operand(const unsigned char **at, const uint32_t registers[8])
{
	enum { RM_HAS_SIB = 4, SIB_NO_INDEX = 4, MODE_0_NO_BASE = 5 };
	const unsigned char *next = *at;
	const unsigned int mod = *next >> 6, rm = *next & 7;
	uint32_t address = 0;
	int has_disp32 = mod == 2;
	next++;
	if (rm == RM_HAS_SIB)
	{
		const unsigned int scale = *next >> 6, index = (*next >> 3) & 7, base = *next & 7;
		next++;
		if (base == MODE_0_NO_BASE && mod == 0)
			has_disp32 = 1;
		else
			address = registers[base];
		if (index != SIB_NO_INDEX)
			address += registers[index] << scale;
	}
	else if (rm == MODE_0_NO_BASE && mod == 0)
		has_disp32 = 1;
	else
		address = registers[rm];
	if (has_disp32)
	{
		address += port_sse_word(next);
		next += 4;
	}
	else if (mod == 1)
		address += (uint32_t)(int32_t)(signed char)*next++;
	*at = next;
	return address;
}

/* Decodes a supported SSE instruction at code into *instruction. Returns 1 if it
   has a memory operand that is not 16-byte aligned, or 0 otherwise. Pass
   the general registers in x86 encoding order: eax, ecx, edx, ebx, esp,
   ebp, esi, edi. Reads no byte past the end of a supported instruction
   (the processor has just read them all) and stops at the first byte that
   does not match one. */
static int port_sse_decode(const unsigned char *code, const uint32_t registers[8], struct port_sse_instruction *instruction)
{
	const unsigned char *at = code;
	const unsigned int prefix = *at == 0x66 || *at == 0xf3 || *at == 0xf2 ? *at : 0;
	int has_number;
	if (prefix)
		at++;
	if (*at++ != 0x0f)
		return 0;
	if (!port_sse_kind(prefix, *at++, instruction, &has_number))
		return 0;
	instruction->xmm = (*at >> 3) & 7;
	if (*at >> 6 == 3)
		return 0; /* its operand is a register, which never faults so */
	instruction->address = port_sse_operand(&at, registers);
	instruction->number = has_number ? *at++ : 0;
	instruction->length = (unsigned int)(at - code);
	return (instruction->address & 15) != 0;
}

#endif
