/* port/graphics/graphics_draw.c: the headless device's drawing calls:
   immediate primitives (begin, the vertex data registers, end) and the
   draws from vertex streams and index lists. An immediate primitive is
   drawn: each vertex goes through the loaded vertex program when it ends
   (graphics_program.c), and at the end the vertices go to the target
   layer as triangles (graphics_target.c, graphics_raster.c). The draws
   from streams are counted.

   The push words the game writes itself are read here too (port_push_run,
   below): the device runs what the game wrote into its push buffer since
   it last looked whenever it gets control (a space request, the end of
   the game's own block, the frame's end, a clear, a state or program
   call), as the graphics unit reads the buffer behind the game. What
   draws is run: begin and end, the inline vertex array, and the vertex
   data words; so is the visibility tests' pixel count (its clear and its
   switch); the rest is counted.

   Each call says above it what its callers rely on: none reads a result.

   Round 357: a draw from the streams gathers the vertices it runs four
   at a time for the vertex stage (graphics_program.c), and copies its
   reused vertices once all have run.

   Round 358: a draw from the streams works out where each attribute is
   once (port_stream_plan), and each vertex reads only its attributes.

   Round 368: a block's attributes are read four vertices at a time
   straight into the vertex stage's rows (port_stream_rows_fill).

   Lane 7's round 348 (a review): the words the game wrote itself between
   two vertex data calls are read before the next one
   (port_push_catch_up); a stream draw that names a vertex past the end of
   the console's memory is not made (port_stream_plan's last vertex);
   what is left out for want of room says so (port_draw_room_for). */

#define _GNU_SOURCE
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <emmintrin.h>
#include "../window/window.h"

#include "graphics.h"

/* the vertices of the primitive being given, after the vertex stage */
static struct port_vertex_out *port_draw_vertices;
static unsigned port_draw_count, port_draw_room;
/* round 371: the primitive begun is one of a frame left out
   (graphics_frames.c) and is not drawn: 2 its vertices are not run
   either, 1 they are, as the program writes constants a later draw may
   read */
static int port_draw_passed;
/* the most one primitive keeps (more is a game that never ends one) */
#define PORT_DRAW_MOST (1u << 20)

/* room for count vertices, kept from draw to draw; 0 where there is none
   (the vertices kept so far stay as they are) */
static int port_draw_room_for(unsigned count)
{
	if (count <= port_draw_room)
		return 1;
	if (count <= PORT_DRAW_MOST)
	{
		/* twice as many each time, for a primitive given a vertex at a
		   time */
		unsigned room = port_draw_room < 128 ? 256 : port_draw_room > PORT_DRAW_MOST / 2 ? PORT_DRAW_MOST :
			2 * port_draw_room;
		struct port_vertex_out *more;
		if (room < count)
			room = count;
		more = realloc(port_draw_vertices, (size_t)room * sizeof(*more));
		if (more)
		{
			port_draw_vertices = more;
			port_draw_room = room;
			return 1;
		}
	}
	port_graphics_note("graphics: more vertices in one primitive than the device has room for: those past it are not drawn");
	return 0;
}

/* the vertices a primitive is given one at a time, run in blocks: each
   one's registers are kept as it ends, and the program runs them a block
   at a time (port_program_run_block, as a stream draw's) when the block is
   full, when the primitive ends, and before anything the program reads may
   change (its constants, the program itself). The results are the ones a
   vertex by itself gives, bit for bit; a program that writes constants or
   has an operation the blocks do not know runs each vertex as it ends.
   HALO2_PORT_VERTEX_HELD: unset or 1, so; 0, each vertex as it ends */
static float port_draw_held[PORT_PROGRAM_BLOCK][PORT_VERTEX_REGISTERS][4];
static unsigned port_draw_held_count;          /* the last of the primitive's vertices, not run yet */
static int port_draw_held_mode = -1;

void port_draw_held_run(void)
{
	float const (*inputs[PORT_PROGRAM_BLOCK])[4];
	struct port_vertex_out *outs[PORT_PROGRAM_BLOCK];
	static struct port_vertex_out spare;
	unsigned const n = port_draw_held_count, lanes = (n + 3) & ~3u;
	unsigned l;
	if (!n)
		return;
	port_draw_held_count = 0;
	port_time_enter(PORT_TIME_VERTEX);
	/* (the lanes past n up to the next four repeat lane 0) */
	for (l = 0; l < lanes; l++)
	{
		inputs[l] = (float const (*)[4])port_draw_held[l < n ? l : 0];
		outs[l] = l < n ? &port_draw_vertices[port_draw_count - n + l] : &spare;
	}
	port_program_run_block(inputs, outs, (int)n);
	port_time_leave();
}

static int port_draw_held_on(void)
{
	if (port_draw_held_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VERTEX_HELD");
		port_draw_held_mode = !(v && !strcmp(v, "0"));
	}
	return port_draw_held_mode && port_program_rows_ready() && port_program_four_ready();
}

static void port_draw_begin(D3DPRIMITIVETYPE primitive)
{
	port_draw_held_count = 0;
	port_draw_count = 0;
	port_graphics.in_begin = 1;
	port_graphics.primitive = primitive;
	port_graphics.primitives_begun++;
	port_visibility_drawing();
	port_draw_passed = port_frames_fewer && port_target_passed(0) ? 1 + !port_program_writes_constants() : 0;
}

static void port_draw_end(void)
{
	port_draw_held_run();
	if (port_graphics.in_begin && !port_draw_passed)
		port_target_draw_named(port_graphics.primitive, port_draw_vertices, port_draw_count, port_draw_room, NULL,
			port_draw_count);
	port_draw_count = 0;
	port_graphics.in_begin = 0;
}

/* D3DDevice_Begin(primitive) and D3DDevice_End(): ten and nine game files
   wrap vertex data calls in them (immediate_primitive_begin's lines, the menus'
   quads); begin and end pair up.

   Lane 7's round 348: the game may write words of its own between the
   two, which the graphics unit takes in their place: immediate_draw_line_strip, the
   outline of a rectangle, begins a strip of lines, writes its colour into
   the push buffer (register 9 as four bytes) and gives the corners by
   vertex data calls. So a vertex data call and the end read what the
   buffer holds first; before, the corners took the colour the register
   had from an earlier draw, and the outline's own came after its end. */
static DWORD *port_push_read;                    /* where the reading goes on */
static inline void port_push_catch_up(void)
{
	struct port_device_words const *device = port_device_words();
	if (device && PORT_LOAD(DWORD *, device->push) != port_push_read)
		port_push_run();
}

PORT_GFX_EXPORT(D3DDevice_Begin, "_D3DDevice_Begin@4");
void WINAPI port_D3DDevice_Begin(D3DPRIMITIVETYPE primitive)
{
	port_push_run();
	port_draw_begin(primitive);
}

PORT_GFX_EXPORT(D3DDevice_End, "_D3DDevice_End@0");
void WINAPI port_D3DDevice_End(void)
{
	port_push_catch_up();
	port_draw_end();
}

/* a vertex ends between begin and end: it goes through the vertex program
   now, with the registers as they are */
static void port_vertex_end(void)
{
	if (!port_graphics.in_begin || port_draw_passed == 2)
		return;
	if (!port_program_ready())
	{
		port_graphics_note("graphics: a vertex was given with no vertex program loaded: not drawn");
		return;
	}
	if (!port_draw_room_for(port_draw_count + 1))
		return;
	if (port_draw_held_count || port_draw_held_on())
	{
		memcpy(port_draw_held[port_draw_held_count++], port_graphics.vertex_registers, sizeof(port_draw_held[0]));
		port_draw_count++;
		if (port_draw_held_count == PORT_PROGRAM_BLOCK)
			port_draw_held_run();
		return;
	}
	/* round 349: the vertex stage's time */
	port_time_enter(PORT_TIME_VERTEX);
	if (port_program_run((float const (*)[4])port_graphics.vertex_registers, &port_draw_vertices[port_draw_count]))
		port_draw_count++;
	port_time_leave();
}

/* a vertex data register: the position is register 0 and -1 is the
   vertex itself (screen_grid_draw tests for -1); writing the position or
   the vertex ends a vertex */
static void port_vertex_data(int index, float a, float b, float c, float d)
{
	int slot = index < 0 ? 0 : index;
	port_push_catch_up();
	if (slot < PORT_VERTEX_REGISTERS)
	{
		port_graphics.vertex_registers[slot][0] = a;
		port_graphics.vertex_registers[slot][1] = b;
		port_graphics.vertex_registers[slot][2] = c;
		port_graphics.vertex_registers[slot][3] = d;
	}
	if (index == D3DVSDE_POSITION || index == D3DVSDE_VERTEX)
	{
		port_graphics.vertices++;
		port_vertex_end();
	}
}

/* D3DDevice_SetVertexData2f/2s/4f/4ub/Color(index, ...): between begin
   and end (and the game's own push words), a register's two or four
   values. The two-value forms fill the other two with 0 and 1. The colour
   and byte forms give each byte as a fraction of 255: interface_quad_draw_corners
   gives its colour in register 9 as a colour word, and the game's
   built-in program (g_vertex_shader_builtin_code) moves register 9 straight to the colour
   output, whose parts run from 0 to 1. */
PORT_GFX_EXPORT(D3DDevice_SetVertexData2f, "_D3DDevice_SetVertexData2f@12");
void WINAPI port_D3DDevice_SetVertexData2f(int index, float a, float b)
{
	port_vertex_data(index, a, b, 0.0f, 1.0f);
}

PORT_GFX_EXPORT(D3DDevice_SetVertexData2s, "_D3DDevice_SetVertexData2s@12");
void WINAPI port_D3DDevice_SetVertexData2s(int index, short a, short b)
{
	port_vertex_data(index, (float)a, (float)b, 0.0f, 1.0f);
}

PORT_GFX_EXPORT(D3DDevice_SetVertexData4f, "_D3DDevice_SetVertexData4f@20");
void WINAPI port_D3DDevice_SetVertexData4f(int index, float a, float b, float c, float d)
{
	port_vertex_data(index, a, b, c, d);
}

PORT_GFX_EXPORT(D3DDevice_SetVertexData4ub, "_D3DDevice_SetVertexData4ub@20");
void WINAPI port_D3DDevice_SetVertexData4ub(int index, BYTE a, BYTE b, BYTE c, BYTE d)
{
	port_vertex_data(index, (float)a / 255.0f, (float)b / 255.0f, (float)c / 255.0f, (float)d / 255.0f);
}

/* a colour word: red, green, blue and alpha (the word has alpha in its
   top byte, then red, green and blue: graphics_target.c) */
PORT_GFX_EXPORT(D3DDevice_SetVertexDataColor, "_D3DDevice_SetVertexDataColor@8");
void WINAPI port_D3DDevice_SetVertexDataColor(int index, D3DCOLOR color)
{
	port_vertex_data(index, (float)((color >> 16) & 0xff) / 255.0f, (float)((color >> 8) & 0xff) / 255.0f,
		(float)(color & 0xff) / 255.0f, (float)(color >> 24) / 255.0f);
}

/* ---- the push words the game writes itself ---- */

/* The words: a method word (the method's address in bits 2 to 12, its
   count of value words from bit 18, bit 30 when every value goes to the
   one address; graphics_push.h), then its values; a zero word does
   nothing. What the game writes (push_buffer_draw_vertices, effect_sprite_draw_quad,
   immediate_primitive_end):
   - 0x17fc, begin and end: a primitive's kind begins it (push_buffer_draw_vertices
     writes g_push_buffer_primitive_code_table's 1, 2, 5, 8 and 6, the numbers the platform layer
     gives D3DPT_POINTLIST, LINELIST, TRIANGLELIST, QUADLIST and
     TRIANGLESTRIP), 0 ends it (immediate_primitive_end).
   - 0x1818, the inline vertex array (with bit 30): vertices one after
     another, each its registers' values in register order, for each
     register the attribute table gives a size (the table is the one
     vertex_shader_build_inputs fills and vertex_shader_apply passes to
     D3DDevice_SelectVertexShaderDirect: 16 entries of 16 bytes, the
     third word the format, vertex_element_get_device_type's codes: the type in the low
     four bits, 2 a float, 0 a colour word's bytes, 4 bytes in order, 1
     and 5 shorts, 6 three packed parts; the count of parts above it).
     The public descriptions of the graphics unit give that order and
     those types; each register's values take a whole number of words.
   - 0x1a00 + register * 16 (four floats, effect_sprite_draw_quad's constant
     inputs), 0x1880 + register * 8 (two floats), 0x1940 + register * 4
     (four bytes in one word, the first the lowest): a register's values,
     as D3DDevice_SetVertexData4f, 2f and 4ub; register 0's last value
     ends a vertex. */

/* the game's attribute entry (vertex_shader_build_inputs's output) */
struct port_attribute_entry
{
	int32_t stream;
	int32_t offset;
	int32_t format;
	uint8_t flags[2];
	int16_t unused;
};

static struct port_attribute_entry const *port_inline_table;
static DWORD port_inline_words[64];              /* the vertex being read from an inline array */
static unsigned port_inline_count;
static unsigned long port_push_words_read, port_push_words_passed;

void port_inline_attributes(void const *table)
{
	if (table)
		port_inline_table = table;
}

/* the words one vertex of an inline array takes (0 when there is no table
   or a type the device does not know) */
static unsigned port_inline_size(void)
{
	unsigned words = 0, i;
	if (!port_inline_table)
		return 0;
	for (i = 0; i < 16; i++)
	{
		DWORD format = (DWORD)port_inline_table[i].format, type = format & 15, count = (format >> 4) & 15;
		if (!count)
			continue;
		switch (type)
		{
		case 2: words += count; break;               /* floats */
		case 0: case 4: words += (count + 3) / 4; break;   /* bytes */
		case 1: case 5: words += (count + 1) / 2; break;   /* shorts */
		case 6: words += 1; break;                   /* three packed parts */
		default: return 0;
		}
	}
	return words <= 64 ? words : 0;
}

/* a signed part of a packed word, as a fraction of its largest value */
static float port_packed_part(DWORD value, int shift, int bits)
{
	int32_t part = (int32_t)(value << (32 - shift - bits)) >> (32 - bits);
	return (float)part / (float)((1 << (bits - 1)) - 1);
}

/* the vertex read from an inline array: its registers, then the vertex
   stage */
static void port_inline_vertex(void)
{
	DWORD const *word = port_inline_words;
	unsigned i, k;
	for (i = 0; i < 16; i++)
	{
		DWORD format = (DWORD)port_inline_table[i].format, type = format & 15, count = (format >> 4) & 15;
		float value[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
		if (!count)
			continue;
		if (count > 4)
			count = 4;
		switch (type)
		{
		case 2:
			for (k = 0; k < count; k++)
				memcpy(&value[k], &word[k], sizeof(float));
			word += (format >> 4) & 15;
			break;
		case 0:
			/* a colour word: alpha, red, green, blue from the top byte;
			   the register is red, green, blue, alpha */
			value[0] = (float)((word[0] >> 16) & 0xff) / 255.0f;
			value[1] = (float)((word[0] >> 8) & 0xff) / 255.0f;
			value[2] = (float)(word[0] & 0xff) / 255.0f;
			value[3] = (float)(word[0] >> 24) / 255.0f;
			word += (((format >> 4) & 15) + 3) / 4;
			break;
		case 4:
			for (k = 0; k < count; k++)
				value[k] = (float)((word[k / 4] >> (8 * (k % 4))) & 0xff) / 255.0f;
			word += (((format >> 4) & 15) + 3) / 4;
			break;
		case 1: case 5:
			for (k = 0; k < count; k++)
			{
				int16_t part = (int16_t)(word[k / 2] >> (16 * (k % 2)));
				value[k] = type == 1 ? (float)part / 32767.0f : (float)part;
			}
			word += (((format >> 4) & 15) + 1) / 2;
			break;
		case 6:
			value[0] = port_packed_part(word[0], 0, 11);
			value[1] = port_packed_part(word[0], 11, 11);
			value[2] = port_packed_part(word[0], 22, 10);
			word += 1;
			break;
		}
		memcpy(port_graphics.vertex_registers[i], value, sizeof(value));
	}
	port_graphics.vertices++;
	port_vertex_end();
}

/* where a stream's vertices are: the buffer word is a resource header
   whose data word is the vertices' physical address (decal_vertex_cache_initialize sets
   it to the buffer & 0x0fffffff, decal_vertex_cache_get_vertices reads the vertices at data
   | 0x80000000); NULL when the header or its data cannot be the game's */
static BYTE const *port_stream_base(DWORD buffer)
{
	struct D3DResource const *header = (struct D3DResource const *)(uintptr_t)buffer;
	DWORD data;
	if (buffer < 0x10000u)
		return NULL;
	data = header->Data & 0x0fffffffu;
	if (data < 0x61000u || data >= PORT_VIDEO_PHYSICAL_END)
		return NULL;
	return (BYTE const *)port_video_pointer(data);
}

/* one vertex of a stream draw: each register the attribute table gives
   parts is read from its stream (the table's stream, the place in the
   vertex), in the types the inline array has (floats, a colour word,
   bytes, shorts, three packed parts), and the others keep the values the
   vertex data calls gave them; then the vertex program */
/* round 357: a vertex's registers from the streams (the vertex registers
   where the table reads no stream); 0 where a stream cannot be read */
static int port_stream_registers(UINT index, float registers[PORT_VERTEX_REGISTERS][4])
{
	unsigned r, k;
	memcpy(registers, port_graphics.vertex_registers, PORT_VERTEX_REGISTERS * sizeof(registers[0]));
	for (r = 0; r < 16; r++)
	{
		DWORD format = (DWORD)port_inline_table[r].format, type = format & 15, count = (format >> 4) & 15;
		DWORD stream = (DWORD)port_inline_table[r].stream;
		BYTE const *base, *p;
		float value[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
		if (!count)
			continue;
		if (stream >= 16 || stream >= port_graphics.stream_count || !(base = port_stream_base(port_graphics.streams[stream][0])))
			return 0;
		p = base + port_graphics.streams[stream][2] + (size_t)index * port_graphics.streams[stream][1] +
			(DWORD)port_inline_table[r].offset;
		if (count > 4)
			count = 4;
		switch (type)
		{
		case 2:
			memcpy(value, p, count * sizeof(float));
			break;
		case 0:
			value[0] = (float)p[2] / 255.0f;
			value[1] = (float)p[1] / 255.0f;
			value[2] = (float)p[0] / 255.0f;
			value[3] = (float)p[3] / 255.0f;
			break;
		case 4:
			for (k = 0; k < count; k++)
				value[k] = (float)p[k] / 255.0f;
			break;
		case 1: case 5:
			for (k = 0; k < count; k++)
			{
				int16_t part;
				memcpy(&part, p + 2 * k, 2);
				value[k] = type == 1 ? (float)part / 32767.0f : (float)part;
			}
			break;
		case 6:
		{
			DWORD word;
			memcpy(&word, p, 4);
			value[0] = port_packed_part(word, 0, 11);
			value[1] = port_packed_part(word, 11, 11);
			value[2] = port_packed_part(word, 22, 10);
			break;
		}
		default:
			port_graphics_note("graphics: a stream attribute type the device does not read: the draw is not drawn");
			return 0;
		}
		memcpy(registers[r], value, sizeof(value));
	}
	return 1;
}

/* round 358: a draw's stream reads, worked out once a draw. Within a draw
   the streams, the attribute table and the vertex registers do not
   change (no call of the game's comes between its vertices), so each
   attribute's place in vertex 0 (the stream's base, the stream's offset,
   the table's offset), the stream's vertex size, the type and the count
   are the same for every vertex; port_stream_registers above found them
   again at every vertex. port_stream_plan tests the table the same way in
   the same order (a stream that cannot be read, then a type the device
   does not read, which it notes as before) and gives 0 where
   port_stream_registers would give 0 for every vertex of the draw. Each
   vertex then reads only its attributes, into registers that hold the
   vertex registers elsewhere, as port_stream_registers fills them.
   HALO2_PORT_STREAM_PLAN: unset or 1 the plan, 0 port_stream_registers at
   every vertex as before, "check" both at every vertex, the registers
   compared bit for bit (the differences counted and noted). */
struct port_stream_read
{
	BYTE const *first;      /* the attribute in the draw's vertex 0 */
	DWORD stride;           /* the stream's vertex size */
	unsigned char reg, type, count;
};
static struct port_stream_read port_stream_reads[16];
static unsigned port_stream_read_count;
/* lane 7's round 348: the last vertex whose every attribute lies in the
   console's memory */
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

static int port_stream_plan(void)
{
	/* an attribute's bytes by its type, for each of its parts (0: a word
	   for them all) */
	static unsigned char const part_bytes[7] = { 0, 2, 4, 0, 1, 2, 0 };
	unsigned r;
	port_stream_read_count = 0;
	port_stream_last = 0xffffffffu;
	for (r = 0; r < 16; r++)
	{
		DWORD format = (DWORD)port_inline_table[r].format, type = format & 15, count = (format >> 4) & 15;
		DWORD stream = (DWORD)port_inline_table[r].stream;
		BYTE const *base;
		struct port_stream_read *read;
		if (!count)
			continue;
		if (stream >= 16 || stream >= port_graphics.stream_count || !(base = port_stream_base(port_graphics.streams[stream][0])))
			return 0;
		if (type != 0 && type != 1 && type != 2 && type != 4 && type != 5 && type != 6)
		{
			port_graphics_note("graphics: a stream attribute type the device does not read: the draw is not drawn");
			return 0;
		}
		read = &port_stream_reads[port_stream_read_count++];
		read->first = (BYTE const *)((DWORD)base + port_graphics.streams[stream][2] + (DWORD)port_inline_table[r].offset);
		read->stride = port_graphics.streams[stream][1];
		read->reg = (unsigned char)r;
		read->type = (unsigned char)type;
		read->count = (unsigned char)(count > 4 ? 4 : count);
		{
			unsigned long long const from = (unsigned long long)port_video_physical(base) +
				port_graphics.streams[stream][2] + (DWORD)port_inline_table[r].offset;
			DWORD const bytes = part_bytes[type] ? part_bytes[type] * read->count : 4;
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
	if (port_stream_plan_mode)
		port_stream_planned_draws++;
	return 1;
}

/* round 364: the first count (1 to 4) of four lanes into a register's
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
		case 2:
			/* round 361: each float's four bytes copied on their own, in
			   line, the last first (count is 1 to 4), where one copy of
			   count floats was a call of the C library's for every
			   attribute of every vertex (on map A the main thread's third
			   largest share of its copies); the same bytes. Written out,
			   not as a loop, which the compiler would make that call
			   again */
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
		/* round 364: the bytes, shorts and packed parts below divided four
		   at a time, one SSE division where port_stream_registers makes
		   one a part (each lane of the SSE division rounds as the single
		   division does, and the parts are whole numbers the conversion
		   gives exactly, so the same floats); the parts the count does
		   not name keep 0 and 1 as before. On map C the divisions were
		   about half of this function's share of the main thread */
		case 0:
			_mm_storeu_ps(value, _mm_div_ps(_mm_cvtepi32_ps(_mm_setr_epi32(p[2], p[1], p[0], p[3])),
				_mm_set1_ps(255.0f)));
			break;
		case 4:
			port_stream_lanes_out(value, _mm_div_ps(_mm_cvtepi32_ps(_mm_setr_epi32(p[0],
				read->count > 1 ? p[1] : 0, read->count > 2 ? p[2] : 0, read->count > 3 ? p[3] : 0)),
				_mm_set1_ps(255.0f)), read->count);
			break;
		case 1: case 5:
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
			if (read->type == 1)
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

static int port_stream_vertex(UINT index, struct port_vertex_out *out)
{
	float registers[PORT_VERTEX_REGISTERS][4];
	if (port_stream_plan_mode == 0)
	{
		if (!port_stream_registers(index, registers))
			return 0;
	}
	else
	{
		memcpy(registers, port_graphics.vertex_registers, sizeof(registers));
		port_stream_read_vertex(index, registers);
		if (port_stream_plan_mode == 2)
			port_stream_plan_check(index, (float const (*)[4])registers);
	}
	return port_program_run((float const (*)[4])registers, out);
}

/* round 368: a block's attributes straight into the vertex stage's rows.
   Until now each vertex of a block had its attributes read into registers
   of its own, a register at a time, and the rows' runner
   (graphics_program.c, round 366) then turned four vertices' registers
   into each part's row again. Here each attribute is read for the whole
   block, four vertices at a time, and its parts written where the runner
   reads them: the same bytes read, the same conversions and divisions
   (whole numbers a float holds exactly, then one division a part, a lane
   each), and floats moved with their bits as they are, so every number is
   port_stream_read_vertex's, bit for bit. Only the registers the program
   reads are filled; those no stream gives take the vertex registers in
   every lane. No byte is read that the attribute does not name (a last
   vertex may end where the game's memory does).
   HALO2_PORT_STREAM_ROWS: unset or 1 so; 0 a vertex at a time, as before;
   check, so, with every register of every vertex also read a vertex at a
   time and compared bit for bit (a difference counted and noted). Used
   where the reads are worked out once a draw (HALO2_PORT_STREAM_PLAN
   unset) and the blocks run in rows with no check of their own
   (port_program_rows_ready). */
static int port_stream_rows_mode = -1;     /* -1 not read yet; 0 off, 1 on, 2 check */
static unsigned long port_stream_rows_blocks, port_stream_rows_checked, port_stream_rows_different;

void port_stream_rows_counts(unsigned long *blocks, unsigned long *checked, unsigned long *different)
{
	*blocks = port_stream_rows_blocks;
	*checked = port_stream_rows_checked;
	*different = port_stream_rows_different;
}

static int port_stream_rows_on(void)
{
	if (port_stream_rows_mode < 0)
	{
		char const *rows = getenv("HALO2_PORT_STREAM_ROWS");
		port_stream_rows_mode = rows && !strcmp(rows, "0") ? 0 : rows && !strcmp(rows, "check") ? 2 : 1;
	}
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

/* the vertices of these indices (lanes of them, a multiple of four) into
   the rows: part i of register r of lane l at
   rows[(4 * r + i) * PORT_PROGRAM_BLOCK + l]; wanted: the registers (a bit
   each) to fill */
static void port_stream_rows_fill(void const *what, int lanes, DWORD wanted, float *rows)
{
	UINT const *index = what;
	size_t place[PORT_PROGRAM_BLOCK];
	__m128 const none = _mm_setzero_ps(), one = _mm_set1_ps(1.0f);
	__m128 const bytes = _mm_set1_ps(255.0f), shorts = _mm_set1_ps(32767.0f);
	__m128i const low = _mm_set1_epi32(255);
	DWORD stride = 0;
	unsigned n, r, known = 0;
	int l, i;
	for (n = 0; n < port_stream_read_count; n++)
	{
		struct port_stream_read const *read = &port_stream_reads[n];
		float *to = rows + 4 * PORT_PROGRAM_BLOCK * read->reg;
		unsigned const count = read->count, type = read->type;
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
			BYTE const *p[4];
			__m128 x, y = none, z = none, w = one;
			p[0] = read->first + place[l];
			p[1] = read->first + place[l + 1];
			p[2] = read->first + place[l + 2];
			p[3] = read->first + place[l + 3];
			switch (type)
			{
			case 2:
				if (count == 1)
					x = _mm_castsi128_ps(port_stream_four_words(p, 0));
				else
					port_stream_four_pairs(p, 0, &x, &y);
				if (count == 3)
					z = _mm_castsi128_ps(port_stream_four_words(p, 8));
				else if (count == 4)
					port_stream_four_pairs(p, 8, &z, &w);
				break;
			case 0:
			{
				/* a colour word: red in bits 16 to 23 first */
				__m128i const words = port_stream_four_words(p, 0);
				x = _mm_div_ps(_mm_cvtepi32_ps(_mm_and_si128(_mm_srli_epi32(words, 16), low)), bytes);
				y = _mm_div_ps(_mm_cvtepi32_ps(_mm_and_si128(_mm_srli_epi32(words, 8), low)), bytes);
				z = _mm_div_ps(_mm_cvtepi32_ps(_mm_and_si128(words, low)), bytes);
				w = _mm_div_ps(_mm_cvtepi32_ps(_mm_srli_epi32(words, 24)), bytes);
				break;
			}
			case 4:
				x = _mm_div_ps(port_stream_four_bytes(p, 0), bytes);
				if (count > 1)
					y = _mm_div_ps(port_stream_four_bytes(p, 1), bytes);
				if (count > 2)
					z = _mm_div_ps(port_stream_four_bytes(p, 2), bytes);
				if (count > 3)
					w = _mm_div_ps(port_stream_four_bytes(p, 3), bytes);
				break;
			case 1: case 5:
				x = port_stream_four_shorts(p, 0);
				if (count > 1)
					y = port_stream_four_shorts(p, 2);
				if (count > 2)
					z = port_stream_four_shorts(p, 4);
				if (count > 3)
					w = port_stream_four_shorts(p, 6);
				if (type == 1)
				{
					x = _mm_div_ps(x, shorts);
					if (count > 1)
						y = _mm_div_ps(y, shorts);
					if (count > 2)
						z = _mm_div_ps(z, shorts);
					if (count > 3)
						w = _mm_div_ps(w, shorts);
				}
				break;
			default:
			{
				/* three packed parts: 11, 11 and 10 bits, signed */
				__m128i const words = port_stream_four_words(p, 0);
				__m128 const wide = _mm_set1_ps(1023.0f);
				x = _mm_div_ps(_mm_cvtepi32_ps(_mm_srai_epi32(_mm_slli_epi32(words, 21), 21)), wide);
				y = _mm_div_ps(_mm_cvtepi32_ps(_mm_srai_epi32(_mm_slli_epi32(words, 10), 21)), wide);
				z = _mm_div_ps(_mm_cvtepi32_ps(_mm_srai_epi32(words, 22)), _mm_set1_ps(511.0f));
				break;
			}
			}
			_mm_storeu_ps(to, x);
			_mm_storeu_ps(to + PORT_PROGRAM_BLOCK, y);
			_mm_storeu_ps(to + 2 * PORT_PROGRAM_BLOCK, z);
			_mm_storeu_ps(to + 3 * PORT_PROGRAM_BLOCK, w);
		}
	}
	/* the registers no stream gives: the vertex registers, every lane */
	for (r = 0; r < PORT_VERTEX_REGISTERS; r++)
		if (wanted & (1u << r))
			for (i = 0; i < 4; i++)
			{
				float *to = rows + PORT_PROGRAM_BLOCK * (4 * r + (unsigned)i);
				__m128 const v = _mm_castsi128_ps(_mm_set1_epi32(
					((int32_t const *)(void const *)port_graphics.vertex_registers[r])[i]));
				for (l = 0; l < lanes; l += 4)
					_mm_storeu_ps(to + l, v);
			}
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
	for (r = 0; r < 16; r++)
		if ((format[r] >> 4) & 15)
		{
			struct port_stream_read *read = &port_stream_reads[port_stream_read_count++];
			read->first = first[r];
			read->stride = stride[r];
			read->reg = (unsigned char)r;
			read->type = (unsigned char)(format[r] & 15);
			read->count = (unsigned char)(((format[r] >> 4) & 15) > 4 ? 4 : (format[r] >> 4) & 15);
		}
	return port_stream_rows_check(index, lanes);
}

/* a block of the vertices of these indices (n of them) into the draw's
   places at[], its inputs filled by port_stream_rows_fill */
static void port_stream_rows_run(UINT const at[PORT_PROGRAM_BLOCK], UINT index[PORT_PROGRAM_BLOCK], int n)
{
	struct port_vertex_out *outs[PORT_PROGRAM_BLOCK];
	static struct port_vertex_out spare;
	int l, lanes = (n + 3) & ~3;
	for (l = 0; l < n; l++)
		outs[l] = &port_draw_vertices[at[l]];
	/* the lanes past n repeat lane 0 */
	for (; l < lanes; l++)
	{
		index[l] = index[0];
		outs[l] = &spare;
	}
	if (port_stream_rows_mode == 2)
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
	port_program_run_filled(port_stream_rows_fill, index, outs, n);
}

/* round 357: n (1 to 4) gathered vertices run at once, into the draw's
   places at[]; round 365: n up to PORT_PROGRAM_BLOCK, a block of groups
   of four (the lanes past n up to the next multiple of four repeat lane 0
   into a place whose result is not used) */
static float port_stream_lanes[PORT_PROGRAM_BLOCK][PORT_VERTEX_REGISTERS][4];
static void port_stream_four(UINT const at[PORT_PROGRAM_BLOCK], int n)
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

static void port_push_method(DWORD method, DWORD value)
{
	float f;
	memcpy(&f, &value, sizeof(f));
	if (method == D3DPUSH_SET_BEGIN_END)
	{
		if (value)
			port_draw_begin((D3DPRIMITIVETYPE)value);
		else
			port_draw_end();
		port_inline_count = 0;
	}
	else if (method == D3DPUSH_INLINE_ARRAY)
	{
		unsigned size = port_inline_size();
		if (!size)
		{
			port_graphics_note("graphics: an inline vertex array with no attribute table the device can read: passed over");
			port_push_words_passed++;
			return;
		}
		port_inline_words[port_inline_count++] = value;
		if (port_inline_count >= size)
		{
			port_inline_vertex();
			port_inline_count = 0;
		}
	}
	else if (method >= 0x1a00 && method < 0x1b00)
	{
		DWORD slot = (method - 0x1a00) / 16, part = ((method - 0x1a00) / 4) & 3;
		port_graphics.vertex_registers[slot][part] = f;
		if (slot == 0 && part == 3)
		{
			port_graphics.vertices++;
			port_vertex_end();
		}
	}
	else if (method >= 0x1880 && method < 0x1900)
	{
		DWORD slot = (method - 0x1880) / 8, part = ((method - 0x1880) / 4) & 1;
		port_graphics.vertex_registers[slot][part] = f;
		if (part == 1)
		{
			port_graphics.vertex_registers[slot][2] = 0.0f;
			port_graphics.vertex_registers[slot][3] = 1.0f;
			if (slot == 0)
			{
				port_graphics.vertices++;
				port_vertex_end();
			}
		}
	}
	else if (method >= 0x1940 && method < 0x1980)
	{
		/* (the sixteen words from 0x1940 on, so the low bits are the slot:
		   less 0x1940 the compiler would name a place 21,316 bytes before
		   the device's state) */
		DWORD slot = method / 4 & 15, k;
		for (k = 0; k < 4; k++)
			port_graphics.vertex_registers[slot][k] = (float)((value >> (8 * k)) & 0xff) / 255.0f;
		if (slot == 0)
		{
			port_graphics.vertices++;
			port_vertex_end();
		}
	}
	/* the visibility tests' pair (visibility_slots_draw): the pixel count cleared,
	   then counted (graphics_visibility.c) */
	else if (method == PORT_PUSH_REPORT_CLEAR)
		port_visibility_clear(value);
	else if (method == PORT_PUSH_PIXEL_COUNT)
		port_visibility_enable(value);
	else
	{
		port_graphics_note("graphics: push words of methods the device does not run yet were passed over: counted");
		port_push_words_passed++;
	}
}

void port_push_run(void)
{
	struct port_device_words *device = port_device_words();
	DWORD *word, *end;
	static int running;
	/* round 363 (lane 8's request of its round 340): the window takes its
	   waiting events within a long frame (port/window/window.h); round
	   365: only while the window is wanted (graphics_target.c) */
	port_target_window_answer();
	if (!device || !port_graphics.push_start || running)
		return;
	end = PORT_LOAD(DWORD *, device->push);
	word = port_push_read;
	/* only words inside the buffer, after where the reading stopped */
	if (!word || word < port_graphics.push_start || end > port_graphics.push_start + port_graphics.push_words ||
		end < word)
	{
		port_push_read = end;
		return;
	}
	running = 1;
	/* round 349: the push words' own time (their draws take theirs out) */
	port_time_enter(PORT_TIME_PUSH);
	while (word < end)
	{
		DWORD header = *word++, method, count, i;
		int same;
		port_push_words_read++;
		if (!header)
			continue;
		/* a jump or a call (the low two bits, or bit 29): the game writes
		   none; the rest of the block is passed over */
		if ((header & 3) || (header & 0xa0000000u))
		{
			port_graphics_note("graphics: a push word the device does not follow (a jump) ended a block: counted");
			port_push_words_passed += (unsigned long)(end - word) + 1;
			break;
		}
		method = header & 0x1ffcu;
		count = (header >> 18) & 0x7ffu;
		same = (header & D3DPUSH_NOINCREMENT_FLAG) != 0;
		if (count > (DWORD)(end - word))
			count = (DWORD)(end - word);
		for (i = 0; i < count; i++)
			port_push_method(same ? method : method + 4 * i, word[i]);
		port_push_words_read += count;
		word += count;
	}
	port_time_leave();
	running = 0;
	port_push_read = end;
}

void port_push_resync(void)
{
	struct port_device_words *device = port_device_words();
	port_push_read = device ? PORT_LOAD(DWORD *, device->push) : NULL;
	port_inline_count = 0;
}

void port_push_counts(unsigned long *read, unsigned long *passed)
{
	*read = port_push_words_read;
	*passed = port_push_words_passed;
}

/* D3DDevice_DrawVertices(primitive, start, count) and
   D3DDevice_DrawIndexedVertices(primitive, count, indices): the game draws
   from the streams it set (graphics_state.c keeps them) with the attribute
   table its program selection passed. Four game files call them
   (render_device.cpp, render_queue.cpp, render_visibility_lists.cpp,
   particle_mesh.cpp): DrawVertices of quads and lists from a first
   vertex, DrawIndexedVertices of strips and lists through 16-bit indices
   the game passes itself (D3DDevice_SetIndices's base, which its one
   caller gives as 0, is added). Each vertex is read from the streams
   (port_stream_vertex above), goes through the vertex program, and the
   primitive is drawn as an immediate one. */
static unsigned long port_stream_draws, port_stream_vertices, port_stream_undrawn;

/* round 352: a draw through indices runs each index's vertex once. A
   vertex is the same whenever its index is (its streams' bytes, the
   vertex registers, the attribute table, the program and its constants
   do not change within a draw), unless the program writes a constant,
   which the next vertex then reads: such a program runs every vertex.
   The table holds, for each 16-bit index, the draw that ran it last (a
   draw's stamp) and where its result is in the draw's vertices.
   HALO2_PORT_VERTEX_REUSE=0 runs every vertex as before; with
   HALO2_PORT_VERTEX_PLAN=check each vertex reused is run again too, and
   the two compared bit for bit. */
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

/* round 357: the draw's reused vertices, copied once all are run */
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

/* lane 7's round 348: whether every vertex a draw names lies in the
   console's memory (port_stream_plan's last vertex). A vertex past it is
   memory the host does not have, and reading it would end the game. The
   indices are looked through only where the largest a word can hold would
   pass the end, which takes vertices near the end of the memory */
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

/* a draw through indices by its different vertices: each is run once, one
   after another, and the draw names them by their numbers in that order;
   the other way copies a vertex's result each time it is named again (152
   bytes, and a look at each copy at every later step). The table has, for
   each index, the draw that named it last (its upper 16 bits) and the
   vertex's number (a draw has 65,536 different ones at most).
   HALO2_PORT_VERTEX_NAMED: unset or 1, so; 0, the copies. Used
   where the drawing backend draws, the block's attributes are read into the
   rows, no check runs a vertex again and the draw's list can be made from
   the different vertices (port_named_on) */
static DWORD port_stream_named[PORT_STREAM_INDICES];
static DWORD port_stream_named_draw;
static unsigned *port_stream_order;
static UINT *port_stream_different, port_stream_order_room;
static int port_stream_named_mode = -1;
static int port_stream_named_for(UINT count)
{
	if (port_stream_named_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VERTEX_NAMED");
		port_stream_named_mode = !(v && !strcmp(v, "0"));
	}
	if (!port_stream_named_mode || !port_named_on() || !port_vulkan_weighs())
		return 0;
	if (port_stream_order_room < count)
	{
		void *more = realloc(port_stream_order, (size_t)count * sizeof(*port_stream_order));
		if (!more)
			return 0;
		port_stream_order = more;
		if (!(more = realloc(port_stream_different, (size_t)count * sizeof(*port_stream_different))))
			return 0;
		port_stream_different = more;
		port_stream_order_room = count;
	}
	return 1;
}

/* the order and the different indices; how many */
static UINT port_stream_name(WORD const *indices, UINT count)
{
	UINT i, used = 0;
	DWORD stamp;
	if (++port_stream_named_draw >= 0x10000u)
	{
		memset(port_stream_named, 0, sizeof(port_stream_named));
		port_stream_named_draw = 1;
	}
	stamp = port_stream_named_draw << 16;
	for (i = 0; i < count; i++)
	{
		DWORD const index = indices[i], known = port_stream_named[index];
		UINT const fresh = (known ^ stamp) >= 0x10000u;
		UINT const at = fresh ? used : known & 0xffffu;
		port_stream_named[index] = stamp | at;
		port_stream_order[i] = at;
		port_stream_different[used] = index;
		used += fresh;
	}
	return used;
}

static void port_stream_draw(D3DPRIMITIVETYPE primitive, UINT count, UINT start, WORD const *indices)
{
	UINT i, k;
	int reuse, passed;
	port_push_run();
	port_graphics.draws++;
	port_graphics.vertices += count;
	if (!count)
		return;
	/* round 371: a draw of a frame left out is passed over here, before
	   its vertices are read; with a program that writes constants they
	   are run (a later draw may read those) and only the drawing is
	   passed over */
	passed = port_frames_fewer && port_target_passed(0);
	if (passed && !port_program_writes_constants())
		return;
	if (!port_program_ready() || !port_inline_table)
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
	/* round 349: the vertex stage's time */
	port_time_enter(PORT_TIME_VERTEX);
	if (port_stream_reuse < 0)
	{
		char const *asked = getenv("HALO2_PORT_VERTEX_REUSE");
		char const *plan = getenv("HALO2_PORT_VERTEX_PLAN");
		port_stream_reuse = asked && !strcmp(asked, "0") ? 0 : plan && !strcmp(plan, "check") ? 2 : 1;
	}
	/* round 358: the draw's stream reads, once */
	if (port_stream_plan_mode < 0)
	{
		char const *plan = getenv("HALO2_PORT_STREAM_PLAN");
		port_stream_plan_mode = plan && !strcmp(plan, "0") ? 0 : plan && !strcmp(plan, "check") ? 2 : 1;
	}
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
	reuse = indices && port_stream_reuse && count > 1 && !port_program_writes_constants();
	if (reuse && ++port_stream_stamp == 0)
	{
		/* the stamps came round: every index is unknown again */
		memset(port_stream_stamps, 0, sizeof(port_stream_stamps));
		port_stream_stamp = 1;
	}
	/* round 357: four vertices at once. The vertices to run are gathered
	   four at a time in the draw's order; a reused vertex is copied after
	   all are run (its earlier run may still be gathered), with the
	   reuse's check run then */
	if (count >= 4 && port_program_four_ready() && port_stream_later_room_for(count))
	{
		UINT at[PORT_PROGRAM_BLOCK], from[PORT_PROGRAM_BLOCK], later = 0;
		/* round 365: gathered up to a block of port_program_block_lanes()
		   (PORT_PROGRAM_BLOCK, HALO2_PORT_VERTEX_BLOCK's number up to it,
		   four with 0), no more than the draw has */
		int pending = 0, block = port_program_block_lanes();
		/* round 368: the block's attributes read into the rows */
		int const filled = port_stream_plan_mode == 1 && port_stream_rows_on() && port_program_rows_ready();
		if (filled && reuse == 1 && port_stream_reuse == 1 && !passed && port_stream_named_for(count))
		{
			UINT const used = port_stream_name(indices, count);
			for (i = 0; i < used; i += (UINT)pending)
			{
				pending = used - i < (UINT)block ? (int)(used - i) : block;
				for (k = 0; k < (UINT)pending; k++)
				{
					at[k] = i + k;
					from[k] = port_stream_different[i + k] + port_graphics.index_base;
				}
				port_stream_rows_run(at, from, pending);
			}
			port_time_leave();
			port_stream_reused += count - used;
			port_stream_vertices += count;
			port_stream_draws++;
			port_target_draw_named(primitive, port_draw_vertices, used, port_draw_room, port_stream_order, count);
			return;
		}
		if ((UINT)block > count)
			block = (int)(count & ~3u);
		/* round 358: the lanes' registers the streams do not give, once a
		   draw (each vertex then reads its attributes over them) */
		if (port_stream_plan_mode && !filled)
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
			else if (port_stream_plan_mode)
			{
				port_stream_read_vertex(index, port_stream_lanes[pending]);
				if (port_stream_plan_mode == 2)
					port_stream_plan_check(index, (float const (*)[4])port_stream_lanes[pending]);
			}
			else if (!port_stream_registers(index, port_stream_lanes[pending]))
			{
				if (pending)
					port_stream_four(at, pending);
				port_time_leave();
				port_stream_undrawn++;
				return;
			}
			at[pending++] = i;
			if (reuse)
			{
				port_stream_stamps[indices[i]] = port_stream_stamp;
				port_stream_places[indices[i]] = i;
			}
			if (pending == block)
			{
				if (filled)
					port_stream_rows_run(at, from, block);
				else
					port_stream_four(at, block);
				pending = 0;
			}
		}
		if (pending && filled)
			port_stream_rows_run(at, from, pending);
		else if (pending)
			port_stream_four(at, pending);
		for (k = 0; k < later; k++)
		{
			struct port_vertex_out const *earlier;
			i = port_stream_later[k];
			earlier = &port_draw_vertices[port_stream_places[indices[i]]];
			port_stream_reused++;
			if (port_stream_reuse == 2)
			{
				/* the check: run it again by itself, and compare */
				if (!port_stream_vertex((UINT)indices[i] + port_graphics.index_base, &port_draw_vertices[i]))
				{
					port_time_leave();
					port_stream_undrawn++;
					return;
				}
				port_stream_reuse_checked++;
				if (memcmp(earlier, &port_draw_vertices[i], port_vertex_out_bytes()) != 0)
				{
					port_stream_reuse_different++;
					port_graphics_note("graphics: vertex reuse check: a vertex of an index run twice in a draw "
						"differed");
				}
			}
			memcpy(&port_draw_vertices[i], earlier, sizeof(*earlier));
		}
		port_time_leave();
		port_stream_vertices += count;
		port_stream_draws++;
		if (!passed)
			port_target_draw_named(primitive, port_draw_vertices, count, port_draw_room, NULL, count);
		return;
	}
	for (i = 0; i < count; i++)
	{
		UINT index = indices ? (UINT)indices[i] + port_graphics.index_base : start + i;
		if (reuse && port_stream_stamps[indices[i]] == port_stream_stamp)
		{
			struct port_vertex_out const *earlier = &port_draw_vertices[port_stream_places[indices[i]]];
			port_stream_reused++;
			if (port_stream_reuse == 2)
			{
				/* the check: run it again, and compare */
				if (!port_stream_vertex(index, &port_draw_vertices[i]))
				{
					port_time_leave();
					port_stream_undrawn++;
					return;
				}
				port_stream_reuse_checked++;
				if (memcmp(earlier, &port_draw_vertices[i], port_vertex_out_bytes()) != 0)
				{
					port_stream_reuse_different++;
					port_graphics_note("graphics: vertex reuse check: a vertex of an index run twice in a draw "
						"differed");
				}
			}
			memcpy(&port_draw_vertices[i], earlier, sizeof(*earlier));
			continue;
		}
		if (!port_stream_vertex(index, &port_draw_vertices[i]))
		{
			port_time_leave();
			port_stream_undrawn++;
			return;
		}
		if (reuse)
		{
			port_stream_stamps[indices[i]] = port_stream_stamp;
			port_stream_places[indices[i]] = i;
		}
	}
	port_time_leave();
	port_stream_vertices += count;
	port_stream_draws++;
	if (!passed)
		port_target_draw(primitive, port_draw_vertices, count);
}

PORT_GFX_EXPORT(D3DDevice_DrawVertices, "_D3DDevice_DrawVertices@12");
void WINAPI port_D3DDevice_DrawVertices(D3DPRIMITIVETYPE primitive, UINT start, UINT count)
{
	port_stream_draw(primitive, count, start, NULL);
}

PORT_GFX_EXPORT(D3DDevice_DrawIndexedVertices, "_D3DDevice_DrawIndexedVertices@12");
void WINAPI port_D3DDevice_DrawIndexedVertices(D3DPRIMITIVETYPE primitive, UINT count, void const *indices)
{
	if (!indices)
	{
		port_stream_undrawn++;
		return;
	}
	port_stream_draw(primitive, count, 0, (WORD const *)indices);
}

void port_stream_counts(unsigned long *drawn, unsigned long *vertices, unsigned long *undrawn)
{
	*drawn = port_stream_draws;
	*vertices = port_stream_vertices;
	*undrawn = port_stream_undrawn;
}
