/* port/graphics/graphics_streams.c draws vertices from streams in sequence
   or through indices.

   Start at port_stream_draw. It calls port_stream_plan to locate each
   attribute and port_stream_all_within to check the vertex indices.
   It skips a draw that reaches past the end of the console's memory.

   port_stream_run_each runs one vertex at a time. port_stream_run_blocks
   gathers vertices in blocks and can use port_stream_rows_fill to read
   attributes straight into the vertex program's rows. port_stream_run_named
   runs each distinct index once and gives the triangles its result number.
   It may work out only where the vertices lie. Once the triangles to draw
   are known, port_vertices_finish works out the other results of their
   vertices (see "where a draw's vertices lie, first" below).

   An indexed draw can reuse a result unless the program writes constants
   that a later vertex may read. Settings can turn reuse off or run a
   repeated vertex again to check the result. */

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>
#include <emmintrin.h>

#include "graphics_draw_internal.h"
#include "graphics_target.h"
#include "graphics_frames.h"
#include "graphics_time.h"

/* The data word of a stream's buffer header is a game physical address, which has a lower bound of its own
   (PORT_PHYSICAL_START in graphics_resources.c). */
#define PORT_STREAM_PHYSICAL_START 0x61000u
#define PORT_STREAM_COUNT (sizeof(port_graphics.streams) / sizeof(port_graphics.streams[0]))

/* where a stream's vertices are: the buffer word is a resource header
   whose data word is the vertices' physical address (decal_vertex_cache_initialize sets
   it to the buffer & 0x0fffffff, decal_vertex_cache_get_vertices reads the vertices at data
   | 0x80000000); NULL when the header or its data cannot be the game's */
static inline __attribute__((always_inline)) BYTE const *port_stream_base(DWORD stream)
{
	struct D3DResource const *header;
	DWORD buffer, data;
	if (stream >= PORT_STREAM_COUNT || stream >= port_graphics.stream_count)
		return NULL;
	buffer = port_graphics.streams[stream][PORT_STREAM_BUFFER];
	if (buffer < PORT_STREAM_HEADER_MIN)
		return NULL;
	header = (struct D3DResource const *)(uintptr_t)buffer;
	data = header->Data & 0x0fffffffu;
	if (data < PORT_STREAM_PHYSICAL_START || data >= PORT_VIDEO_PHYSICAL_END)
		return NULL;
	return (BYTE const *)port_video_pointer(data);
}

/* Report a format neither vertex reader can decode. */
static inline __attribute__((always_inline)) void port_stream_note_unsupported(void)
{
	port_graphics_note("graphics: a stream attribute type the device does not read: the draw is not drawn");
}

/* a vertex's registers from the streams: each register the attribute table gives
   parts is read from its stream (the table's stream, the place in the vertex),
   and the others keep the values the vertex data calls gave them; 0 where a
   stream cannot be read */
static int port_stream_registers(UINT index, float registers[PORT_VERTEX_REGISTERS][4])
{
	unsigned r;
	memcpy(registers, port_graphics.vertex_registers, PORT_VERTEX_REGISTERS * sizeof(registers[0]));
	for (r = 0; r < PORT_VERTEX_REGISTERS; r++)
	{
		DWORD const format = (DWORD)port_attributes[r].format, stream = (DWORD)port_attributes[r].stream;
		BYTE const *base;
		if (!PORT_ATTRIBUTE_COUNT(format))
			continue;
		base = port_stream_base(stream);
		if (!base)
			return 0;
		if (!port_attribute_read(PORT_ATTRIBUTE_TYPE(format), PORT_ATTRIBUTE_COUNT(format),
			base + port_graphics.streams[stream][PORT_STREAM_OFFSET] +
			(size_t)index * port_graphics.streams[stream][PORT_STREAM_STRIDE] +
			(DWORD)port_attributes[r].offset, registers[r]))
		{
			port_stream_note_unsupported();
			return 0;
		}
	}
	return 1;
}

enum { PORT_STREAM_OFF, PORT_STREAM_ON, PORT_STREAM_CHECK };

/* Turn a setting's text into a mode. "0" gives PORT_STREAM_OFF and "check" gives PORT_STREAM_CHECK.
   NULL or any other text gives PORT_STREAM_ON. The plan and row readers both take their mode from here. */
static inline __attribute__((always_inline)) int port_stream_mode_of(char const *value)
{
	if (value && !strcmp(value, "0"))
		return PORT_STREAM_OFF;
	return value && !strcmp(value, "check") ? PORT_STREAM_CHECK : PORT_STREAM_ON;
}

/* a draw's stream reads, worked out once a draw. Within a draw
   the streams, the attribute table and the vertex registers do not
   change (no call of the game's comes between its vertices), so each
   attribute's place in vertex 0 (the stream's base, the stream's offset,
   the table's offset), the stream's vertex size, the type and the count
   are the same for every vertex, though port_stream_registers above looks
   for them at each. port_stream_plan fills the list. Each vertex then reads
   only its attributes. The other registers keep the values from the
   vertex data calls, as they do in port_stream_registers.
   HALO2_PORT_STREAM_PLAN selects the reader. Unset or 1 uses the plan.
   0 uses port_stream_registers. "check" uses both readers for each vertex
   we read and compares the registers bit for bit. We count and report
   differences. Reusing an earlier result skips both readers unless
   HALO2_PORT_VERTEX_PLAN=check asks us to run that vertex again. */
struct port_stream_read
{
	BYTE const *first;      /* the attribute in the draw's vertex 0 */
	DWORD stride;           /* the stream's vertex size */
	unsigned char reg, type, count;
};
static struct port_stream_read port_stream_reads[PORT_VERTEX_REGISTERS];
static unsigned port_stream_read_count;
/* the last vertex whose every attribute lies in the console's memory */
static DWORD port_stream_last;
static int port_stream_plan_mode = -1;     /* -1 not read yet; 0 off, 1 on, 2 check */
static unsigned long port_stream_planned_draws, port_stream_plan_checked, port_stream_plan_different;

void port_stream_plan_counts(unsigned long *draws, unsigned long *checked, unsigned long *different)
{
	*draws = port_stream_planned_draws;
	*checked = port_stream_plan_checked;
	*different = port_stream_plan_different;
}

static void port_stream_note_past_end(void)
{
	port_graphics_note("graphics: a draw from vertex streams names a vertex past the end of the console's memory: "
		"not drawn");
}

/* Record an attribute of vertex zero and limit its component count to the register width. */
static inline __attribute__((always_inline)) struct port_stream_read *port_stream_add_read(unsigned reg,
	BYTE const *first, DWORD stride, DWORD type, DWORD count)
{
	struct port_stream_read *read = &port_stream_reads[port_stream_read_count++];
	read->first = first;
	read->stride = stride;
	read->reg = (unsigned char)reg;
	read->type = (unsigned char)type;
	read->count = (unsigned char)(count > 4 ? 4 : count);
	return read;
}

/* Fill port_stream_reads with the draw's attributes, and port_stream_last
   with the last vertex index that fits them all in the console's memory.
   Return 1 on success. Return 0 if a stream cannot be read, if an attribute
   type is unsupported or if an attribute of vertex 0 extends past the end of
   that memory. The last two are reported. Each stream and then its attribute
   type is checked in the same order as in port_stream_registers. */
static int port_stream_plan(void)
{
	/* One entry per four-bit type. Zero means unsupported. A whole word
	   occupies four bytes regardless of the number of components. */
	enum { WHOLE_WORD = -1 };
	static signed char const part_bytes[16] = {
		[PORT_ATTRIBUTE_COLOR] = WHOLE_WORD,
		[PORT_ATTRIBUTE_SIGNED] = 2,
		[PORT_ATTRIBUTE_FLOATS] = 4,
		[PORT_ATTRIBUTE_BYTES] = 1,
		[PORT_ATTRIBUTE_SHORTS] = 2,
		[PORT_ATTRIBUTE_PACKED] = WHOLE_WORD
	};
	unsigned r;
	port_stream_read_count = 0;
	port_stream_last = 0xffffffffu;
	for (r = 0; r < PORT_VERTEX_REGISTERS; r++)
	{
		DWORD format = (DWORD)port_attributes[r].format, type = PORT_ATTRIBUTE_TYPE(format), count = PORT_ATTRIBUTE_COUNT(format);
		DWORD stream = (DWORD)port_attributes[r].stream;
		BYTE const *base;
		struct port_stream_read *read;
		if (!count)
			continue;
		base = port_stream_base(stream);
		if (!base)
			return 0;
		if (!part_bytes[type])
		{
			port_stream_note_unsupported();
			return 0;
		}
		read = port_stream_add_read(r,
			(BYTE const *)((DWORD)base + port_graphics.streams[stream][PORT_STREAM_OFFSET] +
				(DWORD)port_attributes[r].offset),
			port_graphics.streams[stream][PORT_STREAM_STRIDE], type, count);
		{
			unsigned long long const from = (unsigned long long)port_video_physical(base) +
				port_graphics.streams[stream][PORT_STREAM_OFFSET] + (DWORD)port_attributes[r].offset;
			DWORD const bytes = part_bytes[type] == WHOLE_WORD ? 4 : part_bytes[type] * read->count;
			unsigned long long last;
			if (from + bytes > PORT_VIDEO_PHYSICAL_END)
			{
				port_stream_note_past_end();
				return 0;
			}
			last = read->stride ? (PORT_VIDEO_PHYSICAL_END - bytes - from) / read->stride : 0xffffffffu;
			if (last < port_stream_last)
				port_stream_last = (DWORD)last;
		}
	}
	if (port_stream_plan_mode != PORT_STREAM_OFF)
		port_stream_planned_draws++;
	return 1;
}

/* the first count (1 to 4) of four lanes into a register's
   parts, the others left as they are */
static inline void port_stream_lanes_out(float *value, __m128 lanes, unsigned count)
{
	float parts[4];
	_mm_storeu_ps(parts, lanes);
	switch (count)
	{
	case 4:
		value[3] = parts[3];
		/* fall through */
	case 3:
		value[2] = parts[2];
		/* fall through */
	case 2:
		value[1] = parts[1];
		/* fall through */
	default:
		value[0] = parts[0];
		break;
	}
}

/* a vertex's attributes, as port_stream_registers reads them, into
   registers whose other rows the caller has filled */
static void port_stream_read_vertex(UINT index, float registers[PORT_VERTEX_REGISTERS][4])
{
	unsigned n;
	for (n = 0; n < port_stream_read_count; n++)
	{
		struct port_stream_read const *read = &port_stream_reads[n];
		BYTE const *p = read->first + (size_t)index * read->stride;
		float *value = registers[read->reg];
		value[0] = value[1] = value[2] = 0.0f;
		value[3] = 1.0f;
		switch (read->type)
		{
		case PORT_ATTRIBUTE_FLOATS:
			/* each float copied on its own, in line, the last first (count
			   is 1 to 4), and written out: of one copy of count floats, or
			   of a loop, the compiler makes a call of the C library's, for
			   every attribute of every vertex */
			switch (read->count)
			{
			case 4:
				memcpy(&value[3], p + 12, sizeof(float));
				/* fall through */
			case 3:
				memcpy(&value[2], p + 8, sizeof(float));
				/* fall through */
			case 2:
				memcpy(&value[1], p + 4, sizeof(float));
				/* fall through */
			default:
				memcpy(&value[0], p, sizeof(float));
				break;
			}
			break;
		/* the bytes, normalized shorts and packed parts below divided four
		   at a time, one SSE division where port_stream_registers makes
		   one a part (each lane of the SSE division rounds as the single
		   division does, and the parts are whole numbers the conversion
		   gives exactly, so the same floats); the parts the attribute does
		   not give keep 0 and 1 */
		case PORT_ATTRIBUTE_COLOR:
			_mm_storeu_ps(value, _mm_div_ps(_mm_cvtepi32_ps(_mm_setr_epi32(p[2], p[1], p[0], p[3])),
				_mm_set1_ps(255.0f)));
			break;
		case PORT_ATTRIBUTE_BYTES:
			port_stream_lanes_out(value, _mm_div_ps(_mm_cvtepi32_ps(_mm_setr_epi32(p[0],
				read->count > 1 ? p[1] : 0, read->count > 2 ? p[2] : 0, read->count > 3 ? p[3] : 0)),
				_mm_set1_ps(255.0f)), read->count);
			break;
		case PORT_ATTRIBUTE_SIGNED: case PORT_ATTRIBUTE_SHORTS:
		{
			int16_t parts[4] = { 0, 0, 0, 0 };
			__m128 q;
			switch (read->count)
			{
			case 4:
				memcpy(&parts[3], p + 6, 2);
				/* fall through */
			case 3:
				memcpy(&parts[2], p + 4, 2);
				/* fall through */
			case 2:
				memcpy(&parts[1], p + 2, 2);
				/* fall through */
			default:
				memcpy(&parts[0], p, 2);
				break;
			}
			q = _mm_cvtepi32_ps(_mm_setr_epi32(parts[0], parts[1], parts[2], parts[3]));
			if (read->type == PORT_ATTRIBUTE_SIGNED)
				q = _mm_div_ps(q, _mm_set1_ps(32767.0f));
			port_stream_lanes_out(value, q, read->count);
			break;
		}
		default:
		{
			/* port_packed_part's three parts: 11, 11 and 10 bits, signed,
			   over 1023, 1023 and 511 */
			DWORD word;
			memcpy(&word, p, 4);
			port_stream_lanes_out(value, _mm_div_ps(_mm_cvtepi32_ps(_mm_setr_epi32((int32_t)(word << 21) >> 21,
				(int32_t)(word << 10) >> 21, (int32_t)word >> 22, 0)), _mm_setr_ps(1023.0f, 1023.0f, 511.0f, 1.0f)), 3);
			break;
		}
		}
	}
}

/* the check: the plan's registers against port_stream_registers' */
static void port_stream_plan_check(UINT index, float const registers[PORT_VERTEX_REGISTERS][4])
{
	float again[PORT_VERTEX_REGISTERS][4];
	port_stream_plan_checked++;
	if (!port_stream_registers(index, again) ||
		memcmp(again, registers, PORT_VERTEX_REGISTERS * sizeof(registers[0])) != 0)
	{
		port_stream_plan_different++;
		port_graphics_note("graphics: stream plan check: a vertex's registers read from the plan and at the vertex "
			"differed");
	}
}

/* Read one vertex and return 0 if a stream cannot be read. With a plan the caller
   has already copied the default registers, once per lane for a block draw. */
static inline __attribute__((always_inline)) int port_stream_read_inputs(UINT index, float registers[PORT_VERTEX_REGISTERS][4])
{
	if (port_stream_plan_mode == PORT_STREAM_OFF)
		return port_stream_registers(index, registers);
	port_stream_read_vertex(index, registers);
	if (port_stream_plan_mode == PORT_STREAM_CHECK)
		port_stream_plan_check(index, (float const (*)[4])registers);
	return 1;
}

static int port_stream_vertex(UINT index, struct port_vertex_out *out)
{
	float registers[PORT_VERTEX_REGISTERS][4];
	if (port_stream_plan_mode != PORT_STREAM_OFF)
		memcpy(registers, port_graphics.vertex_registers, sizeof(registers));
	if (!port_stream_read_inputs(index, registers))
		return 0;
	return port_program_run((float const (*)[4])registers, out);
}

/* a block's attributes straight into the vertex stage's rows: each is read for the whole block,
   four vertices at a time, and its parts written where the rows' runner reads them
   (graphics_program_rows.c). The same bytes, conversions and divisions as port_stream_read_vertex's
   (whole numbers a float holds exactly, then one division a part, a lane each), and floats moved
   with their bits as they are, so every number is the same, bit for bit. Only the registers the
   program reads are filled; those no stream gives take the vertex registers in every lane. No byte
   is read that the attribute does not name (a last vertex may end where the game's memory does).
   HALO2_PORT_STREAM_ROWS selects how to read the attributes. Unset or 1
   reads them straight into the rows. 0 reads one vertex at a time.
   In check mode we also read one vertex at a time and compare every
   register bit for bit. We count and report differences. The comparison
   includes spare lanes that repeat the first vertex. The count of
   vertices checked excludes those lanes.
   These settings apply when HALO2_PORT_STREAM_PLAN is unset or 1 and
   the blocks run in rows without their own check (port_program_rows_ready). */
static int port_stream_rows_mode = -1;     /* -1 not read yet; 0 off, 1 on, 2 check */
static unsigned long port_stream_rows_blocks, port_stream_rows_checked, port_stream_rows_different;

void port_stream_rows_counts(unsigned long *blocks, unsigned long *checked, unsigned long *different)
{
	*blocks = port_stream_rows_blocks;
	*checked = port_stream_rows_checked;
	*different = port_stream_rows_different;
}

static int port_stream_rows_mode_get(void)
{
	if (port_stream_rows_mode < 0)
		port_stream_rows_mode = port_stream_mode_of(getenv("HALO2_PORT_STREAM_ROWS"));
	return port_stream_rows_mode;
}

/* the four bytes at each of four places, a lane each */
static inline __m128i port_stream_four_words(BYTE const *const p[4], int offset)
{
	int32_t w[4];
	memcpy(&w[0], p[0] + offset, 4);
	memcpy(&w[1], p[1] + offset, 4);
	memcpy(&w[2], p[2] + offset, 4);
	memcpy(&w[3], p[3] + offset, 4);
	return _mm_setr_epi32(w[0], w[1], w[2], w[3]);
}

/* the byte, and the signed short, at each of four places */
static inline __m128 port_stream_four_bytes(BYTE const *const p[4], int offset)
{
	return _mm_cvtepi32_ps(_mm_setr_epi32(p[0][offset], p[1][offset], p[2][offset], p[3][offset]));
}

static inline __m128 port_stream_four_shorts(BYTE const *const p[4], int offset)
{
	int16_t v[4];
	memcpy(&v[0], p[0] + offset, 2);
	memcpy(&v[1], p[1] + offset, 2);
	memcpy(&v[2], p[2] + offset, 2);
	memcpy(&v[3], p[3] + offset, 2);
	return _mm_cvtepi32_ps(_mm_setr_epi32(v[0], v[1], v[2], v[3]));
}

/* two floats at each of four places: the first ones, and the second */
static inline void port_stream_four_pairs(BYTE const *const p[4], int offset, __m128 *first, __m128 *second)
{
	__m128 a = _mm_castsi128_ps(_mm_unpacklo_epi64(_mm_loadl_epi64((__m128i const *)(void const *)(p[0] + offset)),
		_mm_loadl_epi64((__m128i const *)(void const *)(p[1] + offset))));
	__m128 b = _mm_castsi128_ps(_mm_unpacklo_epi64(_mm_loadl_epi64((__m128i const *)(void const *)(p[2] + offset)),
		_mm_loadl_epi64((__m128i const *)(void const *)(p[3] + offset))));
	*first = _mm_shuffle_ps(a, b, _MM_SHUFFLE(2, 0, 2, 0));
	*second = _mm_shuffle_ps(a, b, _MM_SHUFFLE(3, 1, 3, 1));
}

/* Read only the supplied shorts. Both formats keep the defaults for missing components. */
static inline __attribute__((always_inline)) void port_stream_read_shorts(BYTE const *const p[4], unsigned count,
	__m128 part[4])
{
	part[1] = part[2] = _mm_setzero_ps();
	part[3] = _mm_set1_ps(1.0f);
	part[0] = port_stream_four_shorts(p, 0);
	if (count > 1)
		part[1] = port_stream_four_shorts(p, 2);
	if (count > 2)
		part[2] = port_stream_four_shorts(p, 4);
	if (count > 3)
		part[3] = port_stream_four_shorts(p, 6);
}

/* an attribute of four vertices, whose bytes start at p[]: its parts x, y, z and w, a lane a vertex. The parts the
   attribute has not are 0, 0, 0 and 1 */
static inline __attribute__((always_inline)) void port_stream_four_read(struct port_stream_read const *read,
	BYTE const *const p[4], __m128 part[4])
{
	__m128 const bytes = _mm_set1_ps(255.0f), shorts = _mm_set1_ps(32767.0f);
	__m128i const low = _mm_set1_epi32(255);
	unsigned const count = read->count;
	__m128 x, y = _mm_setzero_ps(), z = y, w = _mm_set1_ps(1.0f);
	__m128i words;
	switch (read->type)
	{
	case PORT_ATTRIBUTE_FLOATS:
		if (count == 1)
			x = _mm_castsi128_ps(port_stream_four_words(p, 0));
		else
			port_stream_four_pairs(p, 0, &x, &y);
		if (count == 3)
			z = _mm_castsi128_ps(port_stream_four_words(p, 8));
		else if (count == 4)
			port_stream_four_pairs(p, 8, &z, &w);
		break;
	case PORT_ATTRIBUTE_COLOR:
		/* a colour word: red in bits 16 to 23 first */
		words = port_stream_four_words(p, 0);
		x = _mm_div_ps(_mm_cvtepi32_ps(_mm_and_si128(_mm_srli_epi32(words, 16), low)), bytes);
		y = _mm_div_ps(_mm_cvtepi32_ps(_mm_and_si128(_mm_srli_epi32(words, 8), low)), bytes);
		z = _mm_div_ps(_mm_cvtepi32_ps(_mm_and_si128(words, low)), bytes);
		w = _mm_div_ps(_mm_cvtepi32_ps(_mm_srli_epi32(words, 24)), bytes);
		break;
	case PORT_ATTRIBUTE_BYTES:
		x = _mm_div_ps(port_stream_four_bytes(p, 0), bytes);
		if (count > 1)
			y = _mm_div_ps(port_stream_four_bytes(p, 1), bytes);
		if (count > 2)
			z = _mm_div_ps(port_stream_four_bytes(p, 2), bytes);
		if (count > 3)
			w = _mm_div_ps(port_stream_four_bytes(p, 3), bytes);
		break;
	/* Dispatch once so the inner reads need no extra format test. Only supplied parts are normalised. */
	case PORT_ATTRIBUTE_SHORTS:
		port_stream_read_shorts(p, count, part);
		return;
	case PORT_ATTRIBUTE_SIGNED:
		port_stream_read_shorts(p, count, part);
		part[0] = _mm_div_ps(part[0], shorts);
		if (count > 1)
			part[1] = _mm_div_ps(part[1], shorts);
		if (count > 2)
			part[2] = _mm_div_ps(part[2], shorts);
		if (count > 3)
			part[3] = _mm_div_ps(part[3], shorts);
		return;
	default:
		/* three packed parts: 11, 11 and 10 bits, signed */
		words = port_stream_four_words(p, 0);
		x = _mm_div_ps(_mm_cvtepi32_ps(_mm_srai_epi32(_mm_slli_epi32(words, 21), 21)), _mm_set1_ps(1023.0f));
		y = _mm_div_ps(_mm_cvtepi32_ps(_mm_srai_epi32(_mm_slli_epi32(words, 10), 21)), _mm_set1_ps(1023.0f));
		z = _mm_div_ps(_mm_cvtepi32_ps(_mm_srai_epi32(words, 22)), _mm_set1_ps(511.0f));
		break;
	}
	part[0] = x;
	part[1] = y;
	part[2] = z;
	part[3] = w;
}

/* the registers no stream gives (wanted, a bit each) into the rows: the vertex registers' own, every lane */
static void port_stream_rows_set(int lanes, DWORD wanted, float *rows)
{
	int i, l;
	for (; wanted; wanted &= wanted - 1)
	{
		unsigned const r = (unsigned)__builtin_ctz(wanted);
		for (i = 0; i < 4; i++)
		{
			float *to = rows + PORT_PROGRAM_BLOCK * (4 * r + (unsigned)i);
			__m128 const v = _mm_castsi128_ps(_mm_set1_epi32(
				((int32_t const *)(void const *)port_graphics.vertex_registers[r])[i]));
			for (l = 0; l < lanes; l += 4)
				_mm_storeu_ps(to + l, v);
		}
	}
}

/* the vertices of these indices (lanes of them, a multiple of four) into the
   rows: part i of register r of lane l at rows[(4 * r + i) * PORT_PROGRAM_BLOCK
   + l]; wanted: the registers (a bit each) to fill */
static void port_stream_rows_fill(void const *what, int lanes, DWORD wanted, float *rows)
{
	UINT const *index = what;
	size_t place[PORT_PROGRAM_BLOCK];
	DWORD stride = 0;
	unsigned n, known = 0;
	int l, i;
	for (n = 0; n < port_stream_read_count; n++)
	{
		struct port_stream_read const *read = &port_stream_reads[n];
		float *to = rows + 4 * PORT_PROGRAM_BLOCK * read->reg;
		if (!(wanted & (1u << read->reg)))
			continue;
		wanted &= ~(1u << read->reg);
		/* attributes of one stream lie one vertex size apart */
		if (!known || read->stride != stride)
		{
			stride = read->stride;
			known = 1;
			for (l = 0; l < lanes; l++)
				place[l] = (size_t)index[l] * stride;
		}
		for (l = 0; l < lanes; l += 4, to += 4)
		{
			BYTE const *const p[4] = { read->first + place[l], read->first + place[l + 1], read->first + place[l + 2],
				read->first + place[l + 3] };
			__m128 part[4];
			port_stream_four_read(read, p, part);
			for (i = 0; i < 4; i++)
				_mm_storeu_ps(to + i * PORT_PROGRAM_BLOCK, part[i]);
		}
	}
	port_stream_rows_set(lanes, wanted, rows);
}

/* the check: every register of the lanes, both ways; the lanes that differ */
static unsigned port_stream_rows_check(UINT const *index, int lanes)
{
	static __m128 rows[PORT_VERTEX_REGISTERS * 4][PORT_PROGRAM_BLOCK / 4];
	float const *all = (float const *)rows;
	unsigned different = 0;
	int l, k;
	port_stream_rows_fill(index, lanes, (1u << PORT_VERTEX_REGISTERS) - 1u, (float *)rows);
	for (l = 0; l < lanes; l++)
	{
		float registers[PORT_VERTEX_REGISTERS][4], turned[PORT_VERTEX_REGISTERS * 4];
		memcpy(registers, port_graphics.vertex_registers, sizeof(registers));
		port_stream_read_vertex(index[l], registers);
		for (k = 0; k < PORT_VERTEX_REGISTERS * 4; k++)
			memcpy(&turned[k], &all[k * PORT_PROGRAM_BLOCK + l], sizeof(float));
		if (memcmp(registers, turned, sizeof(registers)) != 0)
			different++;
	}
	return different;
}

/* a caller's own attributes through the check (host/stream_test.c): one
   for each register with a format, the first vertex's place and the vertex
   size its own; the lanes that differ */
unsigned port_stream_rows_try(BYTE const *const first[16], DWORD const stride[16], DWORD const format[16],
	UINT const *index, int lanes)
{
	unsigned r;
	port_stream_read_count = 0;
	for (r = 0; r < PORT_VERTEX_REGISTERS; r++)
	{
		DWORD count = PORT_ATTRIBUTE_COUNT(format[r]);
		if (count)
			port_stream_add_read(r, first[r], stride[r], PORT_ATTRIBUTE_TYPE(format[r]), count);
	}
	return port_stream_rows_check(index, lanes);
}

/* Runs a block of the vertices of these indices (n of them) and writes their
   whole results or a part. They go to the draw's places at[] or, with at NULL,
   in order from first.
   Pads index[] to a multiple of four */
static void port_stream_rows_run(enum port_program_part part, UINT const *at, UINT first, UINT *index, int n)
{
	struct port_vertex_out *outs[PORT_PROGRAM_BLOCK];
	static struct port_vertex_out spare;
	int l, lanes = (n + 3) & ~3;
	for (l = 0; l < n; l++)
		outs[l] = &port_draw_vertices[at ? at[l] : first + l];
	/* the lanes past n repeat lane 0 */
	for (; l < lanes; l++)
	{
		index[l] = index[0];
		outs[l] = &spare;
	}
	if (port_stream_rows_mode == PORT_STREAM_CHECK)
	{
		unsigned different = port_stream_rows_check(index, lanes);
		port_stream_rows_checked += (unsigned long)n;
		if (different)
		{
			port_stream_rows_different += different;
			port_graphics_note("graphics: stream rows check: a vertex's registers read into the rows and at the "
				"vertex differed");
		}
	}
	port_stream_rows_blocks++;
	port_program_run_part(part, port_stream_rows_fill, index, outs, n);
}

/* n (1 to PORT_PROGRAM_BLOCK) gathered vertices run at once, into the draw's
   places at[], in groups of four (the lanes past n up to the
   next multiple of four repeat lane 0 into a place whose result is not used) */
static float port_stream_lanes[PORT_PROGRAM_BLOCK][PORT_VERTEX_REGISTERS][4];
static void port_stream_block(UINT const at[PORT_PROGRAM_BLOCK], int n)
{
	float const (*inputs[PORT_PROGRAM_BLOCK])[4];
	struct port_vertex_out *outs[PORT_PROGRAM_BLOCK];
	static struct port_vertex_out spare;
	int l, lanes = (n + 3) & ~3;
	for (l = 0; l < lanes; l++)
	{
		inputs[l] = (float const (*)[4])port_stream_lanes[l < n ? l : 0];
		outs[l] = l < n ? &port_draw_vertices[at[l]] : &spare;
	}
	port_program_run_block(inputs, outs, n);
}

/* for the notes: the draws made, their vertices, and the draws that could not be made */
static unsigned long port_stream_draws, port_stream_vertices, port_stream_undrawn;

/* a draw through indices runs each index's vertex once. A vertex is the same
   whenever its index is (its streams' bytes, the vertex registers, the
   attribute table, the program and its constants do not change within a draw),
   unless the program writes a constant, which the next vertex may read: such
   a program runs every vertex. The table holds, for each 16-bit index, the draw
   that ran it last (a draw's stamp) and where its result is in the draw's
   vertices. HALO2_PORT_VERTEX_REUSE=0 runs every vertex; with
   HALO2_PORT_VERTEX_PLAN=check each vertex reused is run again too, and the two
   compared bit for bit. */
#define PORT_STREAM_INDICES 65536
static DWORD port_stream_stamps[PORT_STREAM_INDICES];
static DWORD port_stream_places[PORT_STREAM_INDICES];
static DWORD port_stream_stamp;
static int port_stream_reuse = -1;   /* -1 not read yet */
static unsigned long port_stream_reused, port_stream_reuse_checked, port_stream_reuse_different;

void port_stream_reuse_counts(unsigned long *reused, unsigned long *checked, unsigned long *different)
{
	*reused = port_stream_reused;
	*checked = port_stream_reuse_checked;
	*different = port_stream_reuse_different;
}

/* Output positions that need a copy of an earlier vertex's result.
   Wait until all blocks finish because the first occurrence may
   still be waiting to run when we see the same index again. */
static UINT *port_stream_later;
static UINT port_stream_later_room;
static int port_stream_later_room_for(UINT count)
{
	UINT *more;
	if (count <= port_stream_later_room)
		return 1;
	more = realloc(port_stream_later, (size_t)count * sizeof(*more));
	if (!more)
		return 0;
	port_stream_later = more;
	port_stream_later_room = count;
	return 1;
}

/* whether every vertex a draw names lies in the console's memory (port_stream_plan's last vertex).
   A vertex past it is memory the host does not have, and reading it would end the game. The indices
   are looked through only where the largest a word can hold would pass the end, which takes
   vertices near the end of the memory */
static int port_stream_all_within(UINT count, UINT start, WORD const *indices)
{
	UINT i, most = 0;
	if (!indices)
		return (unsigned long long)start + count - 1 <= port_stream_last;
	if ((unsigned long long)port_graphics.index_base + 0xffffu <= port_stream_last)
		return 1;
	for (i = 0; i < count; i++)
		if (indices[i] > most)
			most = indices[i];
	return (unsigned long long)port_graphics.index_base + most <= port_stream_last;
}

/* A named draw runs each distinct index once in blocks and gives each
   result a number in order of first use. The triangles refer to those
   numbers. The other path copies all 152 bytes of a result each time
   the index repeats. Each later step then visits every copy.
   HALO2_PORT_VERTEX_NAMED allows named draws when unset or 1. Set it
   to 0 to use copies. A named draw requires vertex reuse, direct reads
   into rows and a target that accepts numbered vertices
   (port_target_places_on). No check may require a second run of a vertex.
   The table entry for each index holds the last draw that used it in
   the upper 16 bits and the result number in the lower 16 bits.
   A draw has at most 65,536 distinct indices. */
static DWORD port_stream_named[PORT_STREAM_INDICES];
static DWORD port_stream_named_draw;
static unsigned *port_stream_order;
static UINT *port_stream_different, port_stream_order_room;
static int port_stream_named_mode = -1;
/* Return 1 if the setting and the target allow a named draw and the lists
   have room for count indices. Return 0 to use copies. The caller checks
   the other conditions above. */
static int port_stream_named_for(UINT count)
{
	if (port_stream_named_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VERTEX_NAMED");
		port_stream_named_mode = !(v && !strcmp(v, "0"));
	}
	if (!port_stream_named_mode || !port_target_places_on())
		return 0;
	if (port_stream_order_room < count)
	{
		void *more = realloc(port_stream_order, (size_t)count * sizeof(*port_stream_order));
		if (!more)
			return 0;
		port_stream_order = more;
		/* The last block repeats its first index in the spare lanes. */
		if (!(more = realloc(port_stream_different, ((size_t)count + 3) * sizeof(*port_stream_different))))
			return 0;
		port_stream_different = more;
		port_stream_order_room = count;
	}
	return 1;
}

/* Assign a vertex number to each distinct index in order of first use.
   Return the number of distinct indices. port_stream_order maps each
   position in the draw to a vertex number. port_stream_different maps
   that number to the stream index with the index base added. */
static UINT port_stream_name(WORD const *indices, UINT count)
{
	UINT i, used = 0;
	DWORD stamp;
	if (++port_stream_named_draw >= PORT_STREAM_INDICES)
	{
		memset(port_stream_named, 0, sizeof(port_stream_named));
		port_stream_named_draw = 1;
	}
	stamp = port_stream_named_draw << 16;
	for (i = 0; i < count; i++)
	{
		DWORD const index = indices[i], known = port_stream_named[index];
		/* Older stamps are smaller until the table is cleared. */
		if (known < stamp)
		{
			port_stream_named[index] = stamp | used;
			port_stream_different[used] = index + port_graphics.index_base;
			port_stream_order[i] = used++;
		}
		else
			port_stream_order[i] = known & 0xffffu;
	}
	return used;
}

/* Copy the earlier result for this index to position i in the draw.
   In check mode, read and run the vertex again before copying.
   Count differences in the active output bytes and keep the earlier result.
   The logger prints the warning at most once.
   Return 1 on success or 0 if the check cannot read the vertex. */
static int port_stream_again(UINT i, UINT index, struct port_vertex_out const *earlier)
{
	port_stream_reused++;
	if (port_stream_reuse == PORT_STREAM_CHECK)
	{
		if (!port_stream_vertex(index, &port_draw_vertices[i]))
			return 0;
		port_stream_reuse_checked++;
		if (memcmp(earlier, &port_draw_vertices[i], port_vertex_out_bytes()) != 0)
		{
			port_stream_reuse_different++;
			port_graphics_note("graphics: vertex reuse check: a vertex of an index run twice in a draw "
				"differed");
		}
	}
	memcpy(&port_draw_vertices[i], earlier, sizeof(*earlier));
	return 1;
}

/* ---- where a draw's vertices lie, first ----

   In a level fewer than two in five of the vertices belong to a triangle that is drawn. The others' triangles turn away,
   or lie beside the view. So a named draw first works out where each vertex lies, graphics_triangles_named.c finds the
   triangles that are left, and then only their vertices get their colors, texture coordinates and fog
   (port_vertices_finish).

   It takes a draw whose triangles are made from their corners' numbers (port_target_takes_unfinished) and a program that
   gains by it (port_program_parts_pay). A small draw runs whole, as a second run costs it more than it spares.
   HALO2_PORT_VERTEX_PARTS=0 runs every draw whole. */
#define PORT_STREAM_PARTS_LEAST 24u     /* the fewest different vertices */
static struct
{
	UINT used, room;                    /* the draw's vertices, 0 where they are whole; the lists' room */
	unsigned char *whole;               /* by a vertex's number: 1 once it has all its results */
	UINT *asked;                        /* the numbers of those that a call finishes */
} port_stream_parts;
static int port_stream_parts_mode = -1;     /* -1: the setting not read yet */
static unsigned long port_stream_parts_counted[2];

static int port_stream_parts_on(void)
{
	if (port_stream_parts_mode < 0)
		port_stream_parts_mode = port_stream_mode_of(getenv("HALO2_PORT_VERTEX_PARTS")) != PORT_STREAM_OFF;
	return port_stream_parts_mode;
}

/* sets the switch and returns what it was, for the tests */
int port_stream_parts_choose(int mode)
{
	int const before = port_stream_parts_on();
	port_stream_parts_mode = mode != 0;
	return before;
}

/* the vertices that began with where they lie alone, and those of them that got the rest */
void port_stream_parts_counts(unsigned long counts[2])
{
	memcpy(counts, port_stream_parts_counted, sizeof(port_stream_parts_counted));
}

/* Returns 1 if a named draw of USED vertices is to work out first only where they lie, and notes them all as unfinished.
   Returns 0 if they are to run whole: a small draw, one that does not gain by it, or no memory for the lists */
static int port_stream_parts_begin(D3DPRIMITIVETYPE primitive, UINT count, UINT used)
{
	if (used < PORT_STREAM_PARTS_LEAST || !port_stream_parts_on() || !port_target_takes_unfinished(primitive, count) ||
		!port_program_parts_pay())
		return 0;
	if (port_stream_parts.room < used)
	{
		UINT const room = used + used / 2;
		unsigned char *whole = realloc(port_stream_parts.whole, room);
		UINT *asked;
		if (!whole)
			return 0;
		port_stream_parts.whole = whole;
		if (!(asked = realloc(port_stream_parts.asked, room * sizeof(*asked))))
			return 0;
		port_stream_parts.asked = asked;
		port_stream_parts.room = room;
	}
	memset(port_stream_parts.whole, 0, used);
	port_stream_parts.used = used;
	port_stream_parts_counted[0] += used;
	return 1;
}

int port_vertices_unfinished(void)
{
	return port_stream_parts.used != 0;
}

/* the other results of the first n vertices asked for, a block at a time */
static void port_stream_finish(UINT n)
{
	UINT const block = (UINT)port_program_block_lanes();
	UINT from[PORT_PROGRAM_BLOCK], i, l, lanes;
	port_stream_parts_counted[1] += n;
	port_time_enter(PORT_TIME_VERTEX);
	for (i = 0; i < n; i += lanes)
	{
		lanes = n - i < block ? n - i : block;
		for (l = 0; l < lanes; l++)
			from[l] = port_stream_different[port_stream_parts.asked[i + l]];
		port_stream_rows_run(PORT_PROGRAM_REST, port_stream_parts.asked + i, 0, from, (int)lanes);
	}
	port_time_leave();
}

unsigned port_vertices_finish(unsigned const (*corners)[3], unsigned count, unsigned const **made)
{
	unsigned t, k, n = 0;
	for (t = 0; t < count && port_stream_parts.used; t++)
		for (k = 0; k < 3; k++)
		{
			/* (a vertex that a cut added comes after the draw's own, and is whole) */
			unsigned const vertex = corners[t][k];
			if (vertex < port_stream_parts.used && !port_stream_parts.whole[vertex])
			{
				port_stream_parts.whole[vertex] = 1;
				port_stream_parts.asked[n++] = vertex;
			}
		}
	if (n)
		port_stream_finish(n);
	*made = port_stream_parts.asked;
	return n;
}

void port_vertices_finish_all(void)
{
	UINT vertex, n = 0;
	for (vertex = 0; vertex < port_stream_parts.used; vertex++)
		if (!port_stream_parts.whole[vertex])
			port_stream_parts.asked[n++] = vertex;
	if (n)
		port_stream_finish(n);
	port_stream_parts.used = 0;
}

/* Runs each different index once, a block at a time, straight into the rows,
   and returns how many there are. The triangles then name the vertices by their
   order. Where port_stream_parts_begin returns 1, the vertices have x, y, z and w
   alone until they are finished */
static UINT port_stream_run_named(D3DPRIMITIVETYPE primitive, UINT count, WORD const *indices, int block)
{
	UINT const used = port_stream_name(indices, count);
	enum port_program_part const part = port_stream_parts_begin(primitive, count, used) ? PORT_PROGRAM_PLACE :
		PORT_PROGRAM_WHOLE;
	UINT i, n;
	for (i = 0; i < used; i += n)
	{
		n = used - i < (UINT)block ? used - i : (UINT)block;
		port_stream_rows_run(part, NULL, i, port_stream_different + i, (int)n);
	}
	port_stream_reused += count - used;
	return used;
}

/* Remember the first result for this index in the current draw. */
static inline __attribute__((always_inline)) void port_stream_record_first(WORD index, UINT position)
{
	port_stream_stamps[index] = port_stream_stamp;
	port_stream_places[index] = position;
}

/* Run the gathered vertices from stream indices or from the registers already filled. */
static inline __attribute__((always_inline)) void port_stream_run_gathered(UINT const *at, UINT *from, int count, int filled)
{
	if (filled)
		port_stream_rows_run(PORT_PROGRAM_WHOLE, at, 0, from, count);
	else
		port_stream_block(at, count);
}

/* Run the vertices in blocks of four or more lanes and put their results in draw order.
   When filled is set, gather stream indices for direct reads into rows.
   Otherwise, fill each vertex's registers as it joins the block.
   Run the last block even if it is short.
   Copy repeated results after all blocks finish because the first
   occurrence of an index may still be waiting to run.
   Return 1 on success or 0 if a vertex cannot be read. */
static int port_stream_run_blocks(UINT count, UINT start, WORD const *indices, int reuse, int filled, int block)
{
	UINT at[PORT_PROGRAM_BLOCK], from[PORT_PROGRAM_BLOCK], later = 0, i, k;
	int pending = 0;
	if ((UINT)block > count)
		block = (int)(count & ~3u);
	/* the lanes' registers the streams do not give, once a
	   draw (each vertex then reads its attributes over them) */
	if (port_stream_plan_mode != PORT_STREAM_OFF && !filled)
		for (k = 0; k < (UINT)block; k++)
			memcpy(port_stream_lanes[k], port_graphics.vertex_registers, sizeof(port_stream_lanes[k]));
	for (i = 0; i < count; i++)
	{
		UINT index = indices ? (UINT)indices[i] + port_graphics.index_base : start + i;
		if (reuse && port_stream_stamps[indices[i]] == port_stream_stamp)
		{
			port_stream_later[later++] = i;
			continue;
		}
		if (filled)
			from[pending] = index;
		else if (!port_stream_read_inputs(index, port_stream_lanes[pending]))
		{
			if (pending)
				port_stream_block(at, pending);
			return 0;
		}
		at[pending++] = i;
		if (reuse)
			port_stream_record_first(indices[i], i);
		if (pending == block)
		{
			port_stream_run_gathered(at, from, block, filled);
			pending = 0;
		}
	}
	if (pending)
		port_stream_run_gathered(at, from, pending, filled);
	for (k = 0; k < later; k++)
	{
		i = port_stream_later[k];
		if (!port_stream_again(i, (UINT)indices[i] + port_graphics.index_base,
			&port_draw_vertices[port_stream_places[indices[i]]]))
			return 0;
	}
	return 1;
}

/* Run the vertices one at a time and put their results in
   port_draw_vertices in draw order. When reuse is enabled, copy the
   first result for each repeated index. Return 1 on success or 0 if
   a vertex cannot be read. */
static int port_stream_run_each(UINT count, UINT start, WORD const *indices, int reuse)
{
	UINT i;
	for (i = 0; i < count; i++)
	{
		UINT index = indices ? (UINT)indices[i] + port_graphics.index_base : start + i;
		if (reuse && port_stream_stamps[indices[i]] == port_stream_stamp)
		{
			if (!port_stream_again(i, index, &port_draw_vertices[port_stream_places[indices[i]]]))
				return 0;
			continue;
		}
		if (!port_stream_vertex(index, &port_draw_vertices[i]))
			return 0;
		if (reuse)
			port_stream_record_first(indices[i], i);
	}
	return 1;
}

static void port_stream_settings_read(void)
{
	char const *reuse = getenv("HALO2_PORT_VERTEX_REUSE"), *vertices = getenv("HALO2_PORT_VERTEX_PLAN");
	char const *streams = getenv("HALO2_PORT_STREAM_PLAN");
	port_stream_reuse = reuse && !strcmp(reuse, "0") ? PORT_STREAM_OFF :
		vertices && !strcmp(vertices, "check") ? PORT_STREAM_CHECK : PORT_STREAM_ON;
	port_stream_plan_mode = port_stream_mode_of(streams);
}

/* Start a fresh set of index stamps and return 1 when this draw can reuse vertex results. */
static inline __attribute__((always_inline)) int port_stream_start_reuse(UINT count, WORD const *indices)
{
	if (!indices || !port_stream_reuse || count <= 1 || port_program_writes_constants())
		return 0;
	if (++port_stream_stamp == 0)
	{
		/* the stamps came round: every index is unknown again */
		memset(port_stream_stamps, 0, sizeof(port_stream_stamps));
		port_stream_stamp = 1;
	}
	return 1;
}

/* Run the draw's vertices and return 1 on success. Only a named draw sets *used to its distinct vertex count. */
static inline __attribute__((always_inline)) int port_stream_run_vertices(D3DPRIMITIVETYPE primitive, UINT count,
	UINT start, WORD const *indices, UINT *used)
{
	int const reuse = port_stream_start_reuse(count, indices);
	int block, filled;
	if (count < 4 || !port_program_four_ready() || !port_stream_later_room_for(count))
		return port_stream_run_each(count, start, indices, reuse);

	/* PORT_PROGRAM_BLOCK, or HALO2_PORT_VERTEX_BLOCK's number */
	block = port_program_block_lanes();
	filled = port_stream_plan_mode == PORT_STREAM_ON && port_stream_rows_mode_get() != PORT_STREAM_OFF &&
		port_program_rows_ready();
	if (filled && reuse && port_stream_reuse == PORT_STREAM_ON && port_stream_named_for(count))
	{
		*used = port_stream_run_named(primitive, count, indices, block);
		return *used != 0;
	}
	return port_stream_run_blocks(count, start, indices, reuse, filled, block);
}

/* Draw count vertices from the streams the game set (graphics_state.c keeps
   them) with the attribute table its program selection passed. With indices,
   vertex i is indices[i] plus D3DDevice_SetIndices's base, which its one
   caller gives as 0. With NULL the vertices follow one another from start.
   Each different vertex is read from the streams and goes through the vertex
   program. The primitive is then drawn as an immediate one.

   D3DDevice_DrawVertices and D3DDevice_DrawIndexedVertices both come here.
   Four game files call them (render_device.cpp, render_queue.cpp,
   render_visibility_lists.cpp, particle_mesh.cpp): DrawVertices for quads
   and lists from a first vertex, DrawIndexedVertices for strips and lists
   through 16-bit indices the game passes itself. */
static void port_stream_draw(D3DPRIMITIVETYPE primitive, UINT count, UINT start, WORD const *indices)
{
	UINT used = 0;                       /* the different vertices, where the triangles name them (port_stream_name) */
	int passed, run;
	port_push_run();
	port_graphics.draws++;
	port_graphics.vertices += count;
	if (!count)
		return;
	/* port_target_passed decides whether to skip this draw. Some targets
	   still need updates in a frame we leave out. For a skipped draw,
	   return before reading the vertices unless the program writes
	   constants. Then run the vertices and skip only the drawing because
	   a later draw may read those constants. */
	passed = port_frames_fewer && port_target_passed(0);
	if (passed && !port_program_writes_constants())
		return;
	if (!port_program_ready() || !port_attributes)
	{
		port_stream_undrawn++;
		port_graphics_note("graphics: a draw from vertex streams with no program or attribute table: not drawn");
		return;
	}
	if (!port_draw_room_for(count))
	{
		port_stream_undrawn++;
		return;
	}
	port_time_enter(PORT_TIME_VERTEX);
	if (port_stream_reuse < 0)
		port_stream_settings_read();
	/* the draw's stream reads, once */
	if (!port_stream_plan())
	{
		port_time_leave();
		port_stream_undrawn++;
		return;
	}
	if (!port_stream_all_within(count, start, indices))
	{
		port_time_leave();
		port_stream_undrawn++;
		port_stream_note_past_end();
		return;
	}
	run = port_stream_run_vertices(primitive, count, start, indices, &used);
	port_time_leave();
	if (!run)
	{
		port_stream_undrawn++;
		return;
	}
	port_stream_vertices += count;
	port_stream_draws++;
	if (passed)
		return;
	port_target_draw(primitive, port_draw_vertices, used ? used : count, port_draw_room, used ? port_stream_order : NULL,
		count);
	/* (the vertices that no triangle left names stay as they are) */
	port_stream_parts.used = 0;
}

/* D3DDevice_DrawVertices draws count consecutive vertices from start.
   D3DDevice_DrawIndexedVertices draws through the caller's 16-bit
   indices and adds the base set by D3DDevice_SetIndices.
   A null index pointer counts as a failed indexed draw. */
PORT_GFX_CALL(D3DDevice_DrawVertices);
void WINAPI port_D3DDevice_DrawVertices(D3DPRIMITIVETYPE primitive, UINT start, UINT count)
{
	port_stream_draw(primitive, count, start, NULL);
}

PORT_GFX_CALL(D3DDevice_DrawIndexedVertices);
void WINAPI port_D3DDevice_DrawIndexedVertices(D3DPRIMITIVETYPE primitive, UINT count, void const *indices)
{
	if (!indices)
	{
		port_stream_undrawn++;
		return;
	}
	port_stream_draw(primitive, count, 0, (WORD const *)indices);
}

/* Return the number of draws whose initial vertex processing succeeds,
   their vertex count including reused vertices, and the number of failed draws.
   For a named draw, the initial processing may compute only positions.
   A draw that runs the vertex program but skips drawing still counts
   in the first two totals. */
void port_stream_counts(unsigned long *drawn, unsigned long *vertices, unsigned long *undrawn)
{
	*drawn = port_stream_draws;
	*vertices = port_stream_vertices;
	*undrawn = port_stream_undrawn;
}
