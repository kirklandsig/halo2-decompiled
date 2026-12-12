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
   data words; the rest is counted.

   Each call says above it what its callers rely on: none reads a result. */

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>

#include "graphics.h"

/* the vertices of the primitive being given, after the vertex stage */
static struct port_vertex_out *port_draw_vertices;
static unsigned port_draw_count, port_draw_room;
/* the most one primitive keeps (more is a game that never ends one) */
#define PORT_DRAW_MOST (1u << 20)

static void port_draw_begin(D3DPRIMITIVETYPE primitive)
{
	port_draw_count = 0;
	port_graphics.in_begin = 1;
	port_graphics.primitive = primitive;
	port_graphics.primitives_begun++;
}

static void port_draw_end(void)
{
	if (port_graphics.in_begin)
		port_target_draw(port_graphics.primitive, port_draw_vertices, port_draw_count);
	port_draw_count = 0;
	port_graphics.in_begin = 0;
}

/* D3DDevice_Begin(primitive) and D3DDevice_End(): ten and nine game files
   wrap vertex data calls in them (function_1ee60's lines, the menus'
   quads); begin and end pair up. */
PORT_GFX_EXPORT(D3DDevice_Begin, "_D3DDevice_Begin@4");
void WINAPI port_D3DDevice_Begin(D3DPRIMITIVETYPE primitive)
{
	port_push_run();
	port_draw_begin(primitive);
}

PORT_GFX_EXPORT(D3DDevice_End, "_D3DDevice_End@0");
void WINAPI port_D3DDevice_End(void)
{
	port_draw_end();
}

/* a vertex ends between begin and end: it goes through the vertex program
   now, with the registers as they are */
static void port_vertex_end(void)
{
	if (!port_graphics.in_begin)
		return;
	if (!port_program_ready())
	{
		port_graphics_note("graphics: a vertex was given with no vertex program loaded: not drawn");
		return;
	}
	if (port_draw_count == port_draw_room)
	{
		unsigned room = port_draw_room ? port_draw_room * 2 : 256;
		struct port_vertex_out *more;
		if (room > PORT_DRAW_MOST)
			return;
		more = realloc(port_draw_vertices, (size_t)room * sizeof(*more));
		if (!more)
			return;
		port_draw_vertices = more;
		port_draw_room = room;
	}
	if (port_program_run((float const (*)[4])port_graphics.vertex_registers, &port_draw_vertices[port_draw_count]))
		port_draw_count++;
}

/* a vertex data register: the position is register 0 and -1 is the
   vertex itself (function_34770 tests for -1); writing the position or
   the vertex ends a vertex */
static void port_vertex_data(int index, float a, float b, float c, float d)
{
	int slot = index < 0 ? 0 : index;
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
   and byte forms give each byte as a fraction of 255: function_363a0
   gives its colour in register 9 as a colour word, and the game's
   built-in program (g_43f2b0) moves register 9 straight to the colour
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

/* D3DDevice_DrawVertices(primitive, start, count) and
   D3DDevice_DrawIndexedVertices(primitive, count, indices): two and three
   game files draw from the streams they set; counted. */
PORT_GFX_EXPORT(D3DDevice_DrawVertices, "_D3DDevice_DrawVertices@12");
void WINAPI port_D3DDevice_DrawVertices(D3DPRIMITIVETYPE primitive, UINT start, UINT count)
{
	(void)primitive;
	(void)start;
	port_graphics.draws++;
	port_graphics.vertices += count;
}

PORT_GFX_EXPORT(D3DDevice_DrawIndexedVertices, "_D3DDevice_DrawIndexedVertices@12");
void WINAPI port_D3DDevice_DrawIndexedVertices(D3DPRIMITIVETYPE primitive, UINT count, void const *indices)
{
	(void)primitive;
	(void)indices;
	port_graphics.draws++;
	port_graphics.vertices += count;
}

/* ---- the push words the game writes itself ---- */

/* The words: a method word (the method's address in bits 2 to 12, its
   count of value words from bit 18, bit 30 when every value goes to the
   one address; graphics_push.h), then its values; a zero word does
   nothing. What the game writes (function_4b220, function_23ed30,
   function_1ef70):
   - 0x17fc, begin and end: a primitive's kind begins it (function_4b220
     writes g_43fdc0's 1, 2, 5, 8 and 6, the numbers the platform layer
     gives D3DPT_POINTLIST, LINELIST, TRIANGLELIST, QUADLIST and
     TRIANGLESTRIP), 0 ends it (function_1ef70).
   - 0x1818, the inline vertex array (with bit 30): vertices one after
     another, each its registers' values in register order, for each
     register the attribute table gives a size (the table is the one
     function_1c330 fills and function_1c710 passes to
     D3DDevice_SelectVertexShaderDirect: 16 entries of 16 bytes, the
     third word the format, function_35790's codes: the type in the low
     four bits, 2 a float, 0 a colour word's bytes, 4 bytes in order, 1
     and 5 shorts, 6 three packed parts; the count of parts above it).
     The public descriptions of the graphics unit give that order and
     those types; each register's values take a whole number of words.
   - 0x1a00 + register * 16 (four floats, function_23ed30's constant
     inputs), 0x1880 + register * 8 (two floats), 0x1940 + register * 4
     (four bytes in one word, the first the lowest): a register's values,
     as D3DDevice_SetVertexData4f, 2f and 4ub; register 0's last value
     ends a vertex. */

/* the game's attribute entry (function_1c330's output) */
struct port_attribute_entry
{
	int32_t stream;
	int32_t offset;
	int32_t format;
	uint8_t flags[2];
	int16_t unused;
};

static DWORD *port_push_read;                    /* where the reading goes on */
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
		DWORD slot = (method - 0x1940) / 4, k;
		for (k = 0; k < 4; k++)
			port_graphics.vertex_registers[slot][k] = (float)((value >> (8 * k)) & 0xff) / 255.0f;
		if (slot == 0)
		{
			port_graphics.vertices++;
			port_vertex_end();
		}
	}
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
	if (!device || !port_graphics.push_start || running)
		return;
	end = device->push;
	word = port_push_read;
	/* only words inside the buffer, after where the reading stopped */
	if (!word || word < port_graphics.push_start || end > port_graphics.push_start + port_graphics.push_words ||
		end < word)
	{
		port_push_read = end;
		return;
	}
	running = 1;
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
	running = 0;
	port_push_read = end;
}

void port_push_resync(void)
{
	struct port_device_words *device = port_device_words();
	port_push_read = device ? device->push : NULL;
	port_inline_count = 0;
}

void port_push_counts(unsigned long *read, unsigned long *passed)
{
	*read = port_push_words_read;
	*passed = port_push_words_passed;
}
