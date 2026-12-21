/* port/graphics/host/stream_test.c: the vertex streams' attributes read
   straight into the vertex stage's rows (graphics_draw.c's
   port_stream_rows_fill, round 368), a host C test of test.py's (one
   folder down, so port/link.py, which links every C file one level under
   port/, never takes it into the game). Two parts:

   - random attribute tables (every type the device reads, every count,
     vertex sizes one or several, any indices) over random bytes, NaNs
     among the floats, each block of 4 to 16 vertices read into the rows
     and a vertex at a time (port_stream_rows_try): every part of every
     register must be the same bits, those no attribute gives too. Half of
     the attributes end, at their last vertex, on the last byte before
     memory that cannot be read, so a read past an attribute's own bytes
     stops the test;
   - random vertex programs run in blocks of 1 to 16 vertices whose inputs
     the test fills into the rows itself (port_program_run_filled), only
     the registers asked for, the others' rows spoiled, against the same
     block given as registers (port_program_run_block): every vertex must
     be the same bits.

   Each check prints "PASS stream <what>" or "FAIL stream <what>"; the
   counts follow on a line of their own. */

#define _GNU_SOURCE
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "../graphics.h"

/* blocks of random attributes, and random programs (a fixed seed: every
   run the same) */
#define TEST_BLOCKS 100000
#define TEST_PROGRAMS 3000
#define TEST_ROUNDS 6
/* the random bytes, a whole number of pages, before a page that cannot be
   read */
#define TEST_BYTES (256u * 1024u)

static unsigned long long test_state = 0x9e3779b97f4a7c15ull;

static DWORD test_next(void)
{
	test_state ^= test_state << 13;
	test_state ^= test_state >> 7;
	test_state ^= test_state << 17;
	return (DWORD)(test_state >> 11);
}

static int test_failures;

static void test_check(char const *what, int good)
{
	printf("%s stream %s\n", good ? "PASS" : "FAIL", what);
	if (!good)
		test_failures++;
}

/* a value for a register: whole numbers, fractions, zeros of both signs,
   infinities, numbers that are not, and any bits */
static float test_value(void)
{
	DWORD w = test_next();
	float f;
	switch (test_next() % 8)
	{
	case 0: return (float)(int)(w % 17) - 8.0f;
	case 1: return w & 1 ? 0.0f : -0.0f;
	case 2: return w & 1 ? INFINITY : -INFINITY;
	case 3: return w & 1 ? NAN : -NAN;
	case 4: memcpy(&f, &w, sizeof(f)); return f;
	default: return ((float)(w & 0xffffu) - 32768.0f) / 1024.0f;
	}
}

/* the inputs of a block as registers, and the fill of the same into rows */
struct test_inputs
{
	float registers[PORT_PROGRAM_BLOCK][PORT_VERTEX_REGISTERS][4];
	unsigned long filled, asked;
};

static void test_fill(void const *what, int lanes, DWORD wanted, float *rows)
{
	struct test_inputs *inputs = (struct test_inputs *)(uintptr_t)what;
	int r, i, l;
	for (r = 0; r < PORT_VERTEX_REGISTERS; r++)
		for (i = 0; i < 4; i++)
			for (l = 0; l < lanes; l++)
			{
				float *to = &rows[(4 * r + i) * PORT_PROGRAM_BLOCK + l];
				/* a register the program does not read: spoiled */
				if (wanted & (1u << r))
					*to = inputs->registers[l][r][i];
				else
					*to = 12345.0f + (float)l;
			}
	inputs->filled++;
	inputs->asked += (unsigned long)__builtin_popcount(wanted);
}

int main(void)
{
	static DWORD const types[6] = { 0, 1, 2, 4, 5, 6 };
	static struct test_inputs inputs;
	static DWORD words[1 + 4 * 24];
	unsigned long lanes_read = 0, attributes = 0, at_end = 0, different = 0, kinds[6][5];
	unsigned long programs = 0, vertices = 0, out_different = 0;
	int b, p, round, all_kinds = 1, i, l, k;
	BYTE *bytes = mmap(NULL, TEST_BYTES + 4096u, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (bytes == MAP_FAILED || mprotect(bytes + TEST_BYTES, 4096u, PROT_NONE) != 0)
	{
		printf("FAIL stream the test's memory\n");
		return 1;
	}
	memset(kinds, 0, sizeof(kinds));
	for (i = 0; i + 4 <= (int)TEST_BYTES; i += 4)
	{
		DWORD w = test_next();
		if (test_next() % 16 == 0)
			w |= 0x7fc00000u;   /* a float that is not a number */
		memcpy(bytes + i, &w, 4);
	}
	for (b = 0; b < TEST_BLOCKS; b++)
	{
		BYTE const *first[16];
		DWORD stride[16], format[16], one_stride = 16 + test_next() % 41;
		UINT index[PORT_PROGRAM_BLOCK], most = 0;
		int lanes = 4 * (1 + (int)(test_next() % (PORT_PROGRAM_BLOCK / 4))), r;
		DWORD span = 1u << (test_next() % 12), base = test_next() % 1024;
		for (l = 0; l < lanes; l++)
		{
			index[l] = base + test_next() % span;
			if (index[l] > most)
				most = index[l];
		}
		/* the registers no attribute gives */
		for (r = 0; r < PORT_VERTEX_REGISTERS; r++)
			for (i = 0; i < 4; i++)
				port_graphics.vertex_registers[r][i] = test_value();
		for (r = 0; r < 16; r++)
		{
			DWORD const type = test_next() % 6, count = 1 + test_next() % 4;
			DWORD const size = types[type] == 2 ? 4 * count : types[type] == 4 ? count :
				types[type] == 1 || types[type] == 5 ? 2 * count : 4;
			DWORD room;
			format[r] = 2;
			first[r] = NULL;
			stride[r] = 0;
			if (test_next() % 3 == 0)
				continue;
			format[r] = types[type] | (count << 4);
			stride[r] = test_next() % 4 ? one_stride : test_next() % 65;
			room = TEST_BYTES - most * stride[r] - size;
			if (test_next() & 1)
				at_end++;
			else
				room = test_next() % (room + 1);
			first[r] = bytes + room;
			attributes++;
			kinds[type][count]++;
		}
		different += port_stream_rows_try(first, stride, format, index, lanes);
		lanes_read += (unsigned long)lanes;
	}
	for (i = 0; i < 6; i++)
		for (k = 1; k < 5; k++)
			all_kinds &= kinds[i][k] > 0;
	test_check("random attributes of every type and count: every register of every vertex read into the rows the "
		"same bits as read at the vertex, and nothing read past an attribute's bytes",
		lanes_read > 0 && different == 0 && all_kinds && at_end > 0);

	for (p = 0; p < TEST_PROGRAMS; p++)
	{
		DWORD count = 1 + test_next() % 24, n;
		words[0] = count << 16;
		for (n = 0; n < count; n++)
		{
			DWORD *w = &words[1 + 4 * n];
			w[0] = 0;
			w[1] = (test_next() & 0x0fffffffu & ~(0xfu << 21)) | ((test_next() % 14) << 21);
			w[2] = test_next();
			w[3] = (test_next() & ~1u) | (1u << 11);
			if (test_next() % 3 == 0)
				w[3] &= ~(0xfu << 12);
			if (n == count - 1)
				w[3] |= 1u;
		}
		port_program_load(words, 0);
		port_program_select(0);
		for (k = 0; k < PORT_VERTEX_CONSTANTS; k++)
			for (l = 0; l < 4; l++)
				port_graphics.vertex_constants[k][l] = test_value();
		if (!port_program_four_ready() || !port_program_rows_ready())
			continue;
		programs++;
		for (round = 0; round < TEST_ROUNDS; round++)
		{
			static struct port_vertex_out given[PORT_PROGRAM_BLOCK], filled[PORT_PROGRAM_BLOCK], spare;
			float const (*in[PORT_PROGRAM_BLOCK])[4];
			struct port_vertex_out *out[PORT_PROGRAM_BLOCK];
			int m = 1 + (int)(test_next() % PORT_PROGRAM_BLOCK), lanes = (m + 3) & ~3;
			memset(given, 0, sizeof(given));
			memset(filled, 0, sizeof(filled));
			for (l = 0; l < PORT_PROGRAM_BLOCK; l++)
				for (k = 0; k < PORT_VERTEX_REGISTERS; k++)
					for (i = 0; i < 4; i++)
						inputs.registers[l][k][i] = test_value();
			for (l = m; l < lanes; l++)
				memcpy(inputs.registers[l], inputs.registers[0], sizeof(inputs.registers[l]));
			for (l = 0; l < lanes; l++)
			{
				in[l] = (float const (*)[4])inputs.registers[l];
				out[l] = l < m ? &given[l] : &spare;
			}
			port_program_run_block(in, out, m);
			for (l = 0; l < m; l++)
				out[l] = &filled[l];
			port_program_run_filled(test_fill, &inputs, out, m);
			vertices += (unsigned long)m;
			for (l = 0; l < m; l++)
				if (memcmp(&given[l], &filled[l], sizeof(given[l])) != 0)
					out_different++;
		}
	}
	test_check("random programs in blocks of 1 to 16 vertices with their inputs filled into the rows: each vertex "
		"the same bits as from the registers, a register the program does not read never asked for or used",
		programs > TEST_PROGRAMS / 2 && inputs.filled == programs * TEST_ROUNDS && inputs.asked > 0 &&
		inputs.asked < inputs.filled * PORT_VERTEX_REGISTERS && out_different == 0);
	printf("random streams %d: %lu attributes (%lu ending where the memory does), %lu vertices read both ways, "
		"different %lu; %lu programs, %lu vertices run both ways, different %lu\n", TEST_BLOCKS, attributes, at_end,
		lanes_read, different, programs, vertices, out_different);
	printf("done %d failures\n", test_failures);
	return test_failures ? 1 : 0;
}
