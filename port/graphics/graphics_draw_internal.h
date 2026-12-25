/* port/graphics/graphics_draw_internal.h: the primitive being given, which the immediate calls
   (graphics_draw.c), the push buffer's words (graphics_push.c) and the vertex streams
   (graphics_streams.c) put vertices into, and the table of attributes the last two read by. */
#ifndef PORT_GRAPHICS_DRAW_INTERNAL_H
#define PORT_GRAPHICS_DRAW_INTERNAL_H

#include <string.h>

#include "graphics_vertex.h"

/* the vertices of the primitive being given, after the vertex stage, and how many there is room for */
extern struct port_vertex_out *port_draw_vertices;
extern unsigned port_draw_room;
/* room for count vertices, kept from draw to draw; 0 where there is none (the vertices kept so far
   stay as they are) */
int port_draw_room_for(unsigned count);
void port_draw_begin(D3DPRIMITIVETYPE primitive);
void port_draw_end(void);
/* a vertex ends between begin and end: it goes through the vertex program with the registers as
   they are */
void port_vertex_end(void);

/* the game's attribute entry (vertex_shader_build_inputs's output) */
struct port_attribute_entry
{
	int32_t stream;
	int32_t offset;
	int32_t format;
	uint8_t flags[2];
	int16_t unused;
};

extern struct port_attribute_entry const *port_attributes;

/* an attribute's format word: its type and how many parts it has */
#define PORT_ATTRIBUTE_TYPE(format) ((format) & 15)
#define PORT_ATTRIBUTE_COUNT(format) (((format) >> 4) & 15)
enum
{
	PORT_ATTRIBUTE_COLOR = 0,      /* a colour word: blue, green, red and alpha from its lowest byte */
	PORT_ATTRIBUTE_SIGNED = 1,     /* shorts, each a fraction of 32767 */
	PORT_ATTRIBUTE_FLOATS = 2,
	PORT_ATTRIBUTE_BYTES = 4,      /* each a fraction of 255 */
	PORT_ATTRIBUTE_SHORTS = 5,     /* as they are */
	PORT_ATTRIBUTE_PACKED = 6      /* three signed parts of one word, of 11, 11 and 10 bits */
};

/* a signed part of a packed word, as a fraction of its largest value */
static inline float port_packed_part(DWORD value, int shift, int bits)
{
	int32_t part = (int32_t)(value << (32 - shift - bits)) >> (32 - bits);
	return (float)part / (float)((1 << (bits - 1)) - 1);
}

/* An attribute's bytes as a register's four parts, those it does not give 0, 0, 0 and 1; 0 for a type
   the device does not know. The plain way, a part at a time: a draw from the streams reads its
   attributes faster (graphics_streams.c) and is checked against this */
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

/* where the reading of the push buffer goes on (graphics_push.c) */
extern DWORD *port_push_read;
static inline void port_push_catch_up(void)
{
	struct port_device_words const *device = port_device_words();
	if (device && PORT_LOAD(DWORD *, device->push) != port_push_read)
		port_push_run();
}

#endif
