/* port/graphics/graphics_draw_internal.h: the vertex buffer shared by immediate draws
   (graphics_draw.c), push buffer commands (graphics_push.c) and vertex streams
   (graphics_streams.c). The last two also share the attribute table and decoder. */
#ifndef PORT_GRAPHICS_DRAW_INTERNAL_H
#define PORT_GRAPHICS_DRAW_INTERNAL_H

#include <string.h>

#include "graphics_vertex.h"

/* The current draw's vertex program outputs and the buffer's capacity in vertices. */
extern struct port_vertex_out *port_draw_vertices;
extern unsigned port_draw_room;

/* Ensure room for count vertices. The buffer survives between draws.
   Return 0 on failure, leaving existing vertices intact. */
int port_draw_room_for(unsigned count);
void port_draw_begin(D3DPRIMITIVETYPE primitive);
void port_draw_end(void);
/* Finish a vertex using the current registers. The vertex program can run
   immediately or on a block of saved registers. */
void port_vertex_end(void);

/* A stream's PORT_STREAM_BUFFER is a header address. port_stream_base rejects addresses below this value. */
#define PORT_STREAM_HEADER_MIN 0x10000u

/* the game's attribute entry (vertex_shader_build_inputs's output) */
struct port_attribute_entry
{
	int32_t stream;
	int32_t offset;
	int32_t format;
	uint8_t flags[2];
	int16_t unused;
};

/* The attribute table in use: PORT_VERTEX_REGISTERS entries, one for each vertex register in
   order. port_inline_attributes sets it. NULL until the game gives a table. */
extern struct port_attribute_entry const *port_attributes;

/* an attribute's format word: its type and how many parts it has */
#define PORT_ATTRIBUTE_TYPE(format) ((format) & 15)
#define PORT_ATTRIBUTE_COUNT(format) (((format) >> 4) & 15)
enum
{
	PORT_ATTRIBUTE_COLOR = 0,      /* a color word: blue, green, red and alpha from its lowest byte */
	PORT_ATTRIBUTE_SIGNED = 1,     /* shorts, each a fraction of 32767 */
	PORT_ATTRIBUTE_FLOATS = 2,
	PORT_ATTRIBUTE_BYTES = 4,      /* each a fraction of 255 */
	PORT_ATTRIBUTE_SHORTS = 5,     /* signed shorts converted to floats without scaling */
	PORT_ATTRIBUTE_PACKED = 6      /* three signed parts of one word, of 11, 11 and 10 bits */
};

/* a signed part of a packed word, as a fraction of its largest value */
static inline float port_packed_part(DWORD value, int shift, int bits)
{
	int32_t part = (int32_t)(value << (32 - shift - bits)) >> (32 - bits);
	return (float)part / (float)((1 << (bits - 1)) - 1);
}

/* Decode one vertex attribute into a register. Return 1 for a known type
   and 0 for an unknown type. Color and packed attributes each read a full
   word regardless of count. Color supplies four parts and packed supplies
   three. Other types read up to four parts as specified by count.
   Missing parts keep their defaults from (0, 0, 0, 1).
   In check mode graphics_streams.c compares its planned vertex reader with this one. */
static inline int port_attribute_read(DWORD type, DWORD count, BYTE const *p, float value[4])
{
	unsigned k;
	DWORD word;
	value[0] = value[1] = value[2] = 0.0f;
	value[3] = 1.0f;
	if (count > 4)
		count = 4;
	switch (type)
	{
	case PORT_ATTRIBUTE_FLOATS:
		memcpy(value, p, count * sizeof(float));
		break;
	case PORT_ATTRIBUTE_COLOR:
		value[0] = (float)p[2] / 255.0f;
		value[1] = (float)p[1] / 255.0f;
		value[2] = (float)p[0] / 255.0f;
		value[3] = (float)p[3] / 255.0f;
		break;
	case PORT_ATTRIBUTE_BYTES:
		for (k = 0; k < count; k++)
			value[k] = (float)p[k] / 255.0f;
		break;
	case PORT_ATTRIBUTE_SIGNED: case PORT_ATTRIBUTE_SHORTS:
		for (k = 0; k < count; k++)
		{
			int16_t part;
			memcpy(&part, p + 2 * k, sizeof(part));
			value[k] = type == PORT_ATTRIBUTE_SIGNED ? (float)part / 32767.0f : (float)part;
		}
		break;
	case PORT_ATTRIBUTE_PACKED:
		memcpy(&word, p, sizeof(word));
		value[0] = port_packed_part(word, 0, 11);
		value[1] = port_packed_part(word, 11, 11);
		value[2] = port_packed_part(word, 22, 10);
		break;
	default:
		return 0;
	}
	return 1;
}

/* The next unread word in the push buffer (graphics_push.c). */
extern DWORD *port_push_read;

/* Run pending push buffer commands before a vertex data call or the end
   of a draw. The game can mix these commands with immediate calls. */
static inline void port_push_catch_up(void)
{
	struct port_device_words const *device = port_device_words();
	/* graphics_calls.c processes or queues earlier commands before it
	   queues this call. The second thread must leave newer words alone. */
	if (port_calls_away)
		return;
	if (device && PORT_LOAD(DWORD *, device->push) != port_push_read)
		port_push_run();
}

#endif
