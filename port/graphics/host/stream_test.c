/* Test vertex streams and the rows of inputs a vertex program reads. Start with main.

   test_block compares port_stream_rows_fill with reading one vertex at a time.
   It checks every register bit for bit, including defaults for missing attributes.
   The blocks have 4 to 16 vertices, random indices, mixed strides and random bytes
   including NaNs. About half the attributes end at an unreadable page, so reading
   even one byte too far stops the test.

   test_vertices runs random programs on 1 to 16 vertices. port_program_run_part
   gets the requested registers as rows, with all other rows spoiled. Its output for
   the whole program must match port_program_run_block on the full registers bit for
   bit. Each part runs separately and must match the whole program for the
   results it writes. It must leave the other results untouched. The separate
   checks stop before the back colors. */

#define _GNU_SOURCE
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "../graphics.h"
#include "../graphics_draw_internal.h"

#define TEST_NAME "stream"
#include "host_test.h"

/* blocks of random attributes, random programs, and the blocks of vertices
   that each program runs on (a fixed seed: every run the same) */
#define TEST_BLOCKS 100000
#define TEST_PROGRAMS 3000
#define TEST_ROUNDS 6
/* the random bytes, a whole number of pages, before a page that cannot be
   read */
#define TEST_BYTES (256u * 1024u)
#define TEST_GUARD_BYTES 4096u

/* a value for a register: whole numbers, fractions, zeros of both signs,
   infinities, NaNs of both signs, and any bits */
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

/* The input registers of a block's vertices. port_program_run_part calls test_fill to copy them into rows.
   test_fill counts its calls in filled and the registers they request in asked. */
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
				/* Spoil every register the program did not request. */
				if (wanted & (1u << r))
					*to = inputs->registers[l][r][i];
				else
					*to = 12345.0f + (float)l;
			}
	inputs->filled++;
	inputs->asked += (unsigned long)__builtin_popcount(wanted);
}

/* The size of each attribute type: fixed_bytes plus component_bytes for each component.
   A color or packed attribute occupies one word regardless of its component count. */
static struct
{
	DWORD type, component_bytes, fixed_bytes;
} const test_attribute_types[] = {
	{ PORT_ATTRIBUTE_COLOR,  0, 4 },
	{ PORT_ATTRIBUTE_SIGNED, 2, 0 },
	{ PORT_ATTRIBUTE_FLOATS, 4, 0 },
	{ PORT_ATTRIBUTE_BYTES,  1, 0 },
	{ PORT_ATTRIBUTE_SHORTS, 2, 0 },
	{ PORT_ATTRIBUTE_PACKED, 0, 4 }
};
enum { TEST_ATTRIBUTE_TYPES = sizeof(test_attribute_types) / sizeof(test_attribute_types[0]) };

static struct
{
	unsigned long attributes, at_end;     /* attributes made and those deliberately placed at the end */
	unsigned long kinds[TEST_ATTRIBUTE_TYPES][5];   /* of each type and count of parts */
	unsigned long lanes_read, different;
	unsigned long programs, vertices, out_different;
	/* vertices run by both parts, differences summed over both parts, the registers the parts ask for,
	   and programs estimated to save work if two in five vertices run the second part */
	unsigned long part_vertices, part_different, place_asked, rest_asked, pay;
} counts;

/* Return random bytes (including NaNs) followed by an unreadable guard page, or NULL on failure. */
static BYTE *test_bytes(void)
{
	BYTE *bytes = mmap(NULL, TEST_BYTES + TEST_GUARD_BYTES, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	int i;
	if (bytes == MAP_FAILED || mprotect(bytes + TEST_BYTES, TEST_GUARD_BYTES, PROT_NONE) != 0)
		return NULL;
	for (i = 0; i + 4 <= (int)TEST_BYTES; i += 4)
	{
		DWORD w = test_next();
		if (test_next() % 16 == 0)
			w |= 0x7fc00000u;
		memcpy(bytes + i, &w, 4);
	}
	return bytes;
}

/* Builds a random attribute table for 16 registers. Each register has a two in three
   chance of getting an attribute. The bytes must hold every vertex through index most.
   Half the time the last attribute byte for that index touches the unreadable page. */
static void test_attributes(BYTE const *bytes, UINT most, BYTE const *first[PORT_VERTEX_REGISTERS],
	DWORD stride[PORT_VERTEX_REGISTERS], DWORD format[PORT_VERTEX_REGISTERS], DWORD one_stride)
{
	int r;
	for (r = 0; r < PORT_VERTEX_REGISTERS; r++)
	{
		DWORD const type = test_next() % TEST_ATTRIBUTE_TYPES, count = 1 + test_next() % 4;
		DWORD const size = test_attribute_types[type].fixed_bytes + count * test_attribute_types[type].component_bytes;
		DWORD room;
		format[r] = PORT_ATTRIBUTE_FLOATS;
		first[r] = NULL;
		stride[r] = 0;
		if (test_next() % 3 == 0)
			continue;
		format[r] = test_attribute_types[type].type | (count << 4);
		stride[r] = test_next() % 4 ? one_stride : test_next() % 65;
		room = TEST_BYTES - most * stride[r] - size;
		if (test_next() & 1)
			counts.at_end++;
		else
			room = test_next() % (room + 1);
		first[r] = bytes + room;
		counts.attributes++;
		counts.kinds[type][count]++;
	}
}

/* a block of random vertices read into the rows and one by one */
static void test_block(BYTE const *bytes)
{
	BYTE const *first[PORT_VERTEX_REGISTERS];
	DWORD stride[PORT_VERTEX_REGISTERS], format[PORT_VERTEX_REGISTERS], one_stride = 16 + test_next() % 41;
	UINT index[PORT_PROGRAM_BLOCK], most = 0;
	int lanes = 4 * (1 + (int)(test_next() % (PORT_PROGRAM_BLOCK / 4))), r, i, l;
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
	test_attributes(bytes, most, first, stride, format, one_stride);
	counts.different += port_stream_rows_try(first, stride, format, index, lanes);
	counts.lanes_read += (unsigned long)lanes;
}

/* Check the component counts that no real attribute has. The largest encoded count, 15, must read only four shorts,
   even at the end of readable memory. The other registers have a count of zero and no address, so nothing may read them. */
static void test_short_limit(BYTE const *bytes)
{
	BYTE const *last = bytes + TEST_BYTES - 4 * sizeof(int16_t);
	BYTE const *first[PORT_VERTEX_REGISTERS] = { last, last };
	DWORD stride[PORT_VERTEX_REGISTERS] = { 0 };
	DWORD format[PORT_VERTEX_REGISTERS] = { (15 << 4) | PORT_ATTRIBUTE_SIGNED, (15 << 4) | PORT_ATTRIBUTE_SHORTS };
	UINT index[4] = { 0, 0, 0, 0 };
	test_check("normalized and raw shorts stop at four parts and zero counts read nothing",
		port_stream_rows_try(first, stride, format, index, 4) == 0);
}

/* Select up to 24 random instructions and random constants. Return true if blocks can take input rows.
   Bits 21 to 24 of w[1] hold the vector operation. In w[3], bits 12 to 15 hold the output mask, bit 11 sends the
   output to a register instead of a constant, and bit 0 marks the last instruction.
   This test draws operand bits before the vector operation. program_test.c draws
   them in the opposite order, so the same seed gives different instructions. */
static int test_program(void)
{
	enum { TEST_STREAM_INSTRUCTIONS = 24 };
	static DWORD words[1 + 4 * TEST_STREAM_INSTRUCTIONS];
	DWORD count = 1 + test_next() % TEST_STREAM_INSTRUCTIONS, n;
	int k, l;
	words[0] = count << 16;
	for (n = 0; n < count; n++)
	{
		DWORD *w = &words[1 + 4 * n];
		DWORD const operands = test_next() & 0x0fffffffu & ~(0xfu << 21);
		DWORD const vector_op = test_next() % 14;
		w[0] = 0;
		w[1] = operands | (vector_op << 21);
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
	return port_program_four_ready() && port_program_rows_ready();
}

/* Runs the same vertices by one part of the program and compares its results with those in WHOLE. A result that the part
   does not have has to keep the marks it had. Adds the registers the part asked for to *asked. The counts in INPUTS are
   put back, as they are for the whole programs alone */
static void test_part(enum port_program_part part, struct test_inputs *inputs, struct port_vertex_out const *whole,
	int count, unsigned long *asked)
{
	static struct port_vertex_out alone[PORT_PROGRAM_BLOCK], marked, spare;
	struct port_vertex_out *out[PORT_PROGRAM_BLOCK];
	size_t const place = 4 * sizeof(float), rest = offsetof(struct port_vertex_out, back) - place;
	unsigned long const filled = inputs->filled, before = inputs->asked;
	int l;
	memset(&marked, 0x5a, sizeof(marked));
	for (l = 0; l < PORT_PROGRAM_BLOCK; l++)
	{
		alone[l] = marked;
		out[l] = l < count ? &alone[l] : &spare;
	}
	port_program_run_part(part, test_fill, inputs, out, count);
	for (l = 0; l < count; l++)
		if (memcmp(&alone[l].x, part == PORT_PROGRAM_PLACE ? &whole[l].x : &marked.x, place) != 0 ||
			memcmp(alone[l].color, part == PORT_PROGRAM_PLACE ? marked.color : whole[l].color, rest) != 0)
			counts.part_different++;
	*asked += inputs->asked - before;
	inputs->filled = filled;
	inputs->asked = before;
}

/* 1 to 16 random vertices through it: from the registers, from inputs filled into the rows, and by its two parts */
static void test_vertices(struct test_inputs *inputs)
{
	static struct port_vertex_out given[PORT_PROGRAM_BLOCK], filled[PORT_PROGRAM_BLOCK], spare;
	float const (*in[PORT_PROGRAM_BLOCK])[4];
	struct port_vertex_out *out[PORT_PROGRAM_BLOCK];
	int const count = 1 + (int)(test_next() % PORT_PROGRAM_BLOCK), lanes = (count + 3) & ~3;
	int i, k, l;
	memset(given, 0, sizeof(given));
	memset(filled, 0, sizeof(filled));
	for (l = 0; l < PORT_PROGRAM_BLOCK; l++)
		for (k = 0; k < PORT_VERTEX_REGISTERS; k++)
			for (i = 0; i < 4; i++)
				inputs->registers[l][k][i] = test_value();
	/* test_fill reads the registers by lane. Pointing spare lanes at lane zero,
	   as program_test.c does for its input pointers, would leave those rows unpadded. */
	for (l = count; l < lanes; l++)
		memcpy(inputs->registers[l], inputs->registers[0], sizeof(inputs->registers[l]));
	for (l = 0; l < lanes; l++)
	{
		in[l] = (float const (*)[4])inputs->registers[l];
		out[l] = l < count ? &given[l] : &spare;
	}
	port_program_run_block(in, out, count);
	for (l = 0; l < count; l++)
		out[l] = &filled[l];
	port_program_run_part(PORT_PROGRAM_WHOLE, test_fill, inputs, out, count);
	counts.vertices += (unsigned long)count;
	for (l = 0; l < count; l++)
		if (memcmp(&given[l], &filled[l], sizeof(given[l])) != 0)
			counts.out_different++;
	test_part(PORT_PROGRAM_PLACE, inputs, given, count, &counts.place_asked);
	test_part(PORT_PROGRAM_REST, inputs, given, count, &counts.rest_asked);
	counts.part_vertices += (unsigned long)count;
}

int main(void)
{
	static struct test_inputs inputs;
	int i, k, all_kinds = 1;
	BYTE const *bytes = test_bytes();
	if (!bytes)
	{
		printf("FAIL stream the test's memory\n");
		return 1;
	}
	for (i = 0; i < TEST_BLOCKS; i++)
		test_block(bytes);
	test_short_limit(bytes);
	for (i = 0; i < TEST_ATTRIBUTE_TYPES; i++)
		for (k = 1; k < 5; k++)
			all_kinds &= counts.kinds[i][k] > 0;
	test_check("random attributes of every type and count: every register of every vertex read into the rows the "
		"same bits as read at the vertex, and nothing read past an attribute's bytes",
		counts.lanes_read > 0 && counts.different == 0 && all_kinds && counts.at_end > 0);
	for (i = 0; i < TEST_PROGRAMS; i++)
	{
		if (!test_program())
			continue;
		counts.programs++;
		counts.pay += (unsigned long)port_program_parts_pay();
		for (k = 0; k < TEST_ROUNDS; k++)
			test_vertices(&inputs);
	}
	/* The total shows that some registers went unrequested. Matching outputs
	   check the effect of spoiling them, but cannot show that every request was needed. */
	test_check("random programs in blocks of 1 to 16 vertices with their inputs filled into the rows: each vertex "
		"the same bits as from the registers, also where registers that were not asked for hold something else",
		counts.programs > TEST_PROGRAMS / 2 && inputs.filled == counts.programs * TEST_ROUNDS && inputs.asked > 0 &&
		inputs.asked < inputs.filled * PORT_VERTEX_REGISTERS && counts.out_different == 0);
	test_check("the same programs in their two parts, where a vertex lies and then the rest: together the same bits, and "
		"neither writes what is the other's",
		counts.part_different == 0 && counts.part_vertices == counts.vertices && counts.place_asked < inputs.asked);
	printf("random programs in two parts: %lu vertices, different %lu; registers asked for, of the whole programs' "
		"%lu: %lu and %lu; less work for %lu programs\n", counts.part_vertices, counts.part_different, inputs.asked,
		counts.place_asked, counts.rest_asked, counts.pay);
	printf("random streams %d: %lu attributes (%lu ending where the memory does), %lu vertices read both ways, "
		"different %lu; %lu programs, %lu vertices run both ways, different %lu\n", TEST_BLOCKS, counts.attributes,
		counts.at_end, counts.lanes_read, counts.different, counts.programs, counts.vertices, counts.out_different);
	return test_done();
}
