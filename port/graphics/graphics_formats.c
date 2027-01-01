/* port/graphics/graphics_formats.c: what the device knows of a texture's format, and where the faces
   and levels of a texture lie.

   The two tables below map bitmap formats to device formats and bits per pixel.
   port_format_linear follows the list in bitmap_format_from_surface_format.
   bitmap_from_surface marks bitmap formats 14 to 16 as compressed.
   For these, bitmap_level_count_pixels rounds both width and height up
   to multiples of four.

   A linear header's size word holds the width - 1, the height - 1 and the pitch / 64 - 1
   (texture_cache_level_build_texture; frame_buffers_create's 0x271df27f is 640 x 480 at 2560 bytes a
   row). */

#include <string.h>

#include "graphics_core.h"

/* ---- formats ---- */

/* g_texture_hardware_format_table (texture_creation.cpp): the device format of each of the game's
   24 bitmap formats, swizzled (row 0) and linear (row 1), -1 for none */
#define PORT_BITMAP_FORMATS 24
static long const port_format_table[2][PORT_BITMAP_FORMATS] = {
	{0x19, 0, 1, 0x1a, -1, -1, 5, -1, 2, 4, 7, 6, -1, -1, 0xc, 0xe, 0xf, 0xb, 0xb, -1, -1, -1, 0x28, 0x28},
	{0x1f, 0x13, 0x1b, 0x20, -1, -1, 0x11, -1, 0x10, 0x1d, 0x1e, 0x12, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0x17, 0x17}
};
/* g_bitmap_bits_per_pixel_table (bitmap_pixels.cpp): bits per pixel of each bitmap format */
static short const port_bitmap_bits[PORT_BITMAP_FORMATS] = {
	8, 8, 8, 16, 0, 0, 16, 0, 16, 16, 32, 32,
	0, 0, 4, 8, 8, 8, 8, 128, 96, 48, 16, 16
};

int port_format_of_bitmap(int bitmap_format, int linear)
{
	return bitmap_format >= 0 && bitmap_format < PORT_BITMAP_FORMATS ? (int)port_format_table[linear != 0][bitmap_format] : -1;
}

int port_format_bits(DWORD format)
{
	int row, b;
	for (row = 0; row < 2; row++)
		for (b = 0; b < PORT_BITMAP_FORMATS; b++)
			if (port_format_table[row][b] == (long)format && port_bitmap_bits[b])
				return port_bitmap_bits[b];
	/* Assume 32 bits for unlisted formats, the widest mapped device format.
	   texture_cache_bitmap_build_texture and texture_cache_level_build_texture
	   use 0x33 and 0x36 for 32-bit bitmaps. render_device_create_basic uses
	   0x2a for the depth buffer, which back_buffer_swap reads at four bytes
	   per pixel. frame_buffers_create uses 0x3f to view the same buffer. */
	return 32;
}

int port_format_compressed(DWORD format)
{
	return format == (DWORD)port_format_table[0][14] || format == (DWORD)port_format_table[0][15] ||
		format == (DWORD)port_format_table[0][16];
}

int port_format_linear(DWORD format)
{
	switch (format)
	{
	case 0x10: case 0x11: case 0x12: case 0x13: case 0x16: case 0x17:
	case 0x1b: case 0x1c: case 0x1d: case 0x1e: case 0x1f: case 0x20:
	case 0x35: case 0x37: case 0x3d: case 0x3e: case 0x3f: case 0x40: case 0x41:
		return 1;
	}
	return 0;
}

/* Return the matching linear format from the table, or the input format if there is no match. */
DWORD port_format_linear_of(DWORD format)
{
	int b;
	for (b = 0; b < PORT_BITMAP_FORMATS; b++)
		if (port_format_table[0][b] == (long)format && port_format_table[1][b] >= 0)
			return (DWORD)port_format_table[1][b];
	return format;
}

DWORD port_linear_size_word(DWORD width, DWORD height, DWORD pitch)
{
	return (((pitch / 64 - 1) & 0xff) << 24) | (((height - 1) & 0xfff) << 12) | ((width - 1) & 0xfff);
}

DWORD port_linear_layout(DWORD format, DWORD width, DWORD height, DWORD *format_word, DWORD *size_word)
{
	DWORD const pitch = (width * (DWORD)port_format_bits(format) / 8 + 63) & ~63u;
	*format_word = (format << 8) | 0x10029;
	*size_word = port_linear_size_word(width, height, pitch);
	return pitch;
}

/* ---- the layout of faces and levels ---- */

/* the port's layout (the device's own resources only; the game lays out
   its own): levels one after the other from the largest, each 128-byte
   aligned, and a cube map's six faces one after the other */
#define PORT_LEVEL_ALIGNMENT 0x80u

static DWORD port_align(DWORD value, DWORD alignment)
{
	return (value + alignment - 1) & ~(alignment - 1);
}

/* Fills in one texture level's dimensions, row pitch, slice size and total bytes.
   The caller looks up bits per pixel and compression once for all levels. */
static void port_level_shape(DWORD bits, int compressed, DWORD width, DWORD height, DWORD depth, struct port_level *out)
{
	out->width = width;
	out->height = height;
	out->depth = depth;
	if (compressed)
	{
		/* rows of 4x4 blocks */
		DWORD blocks_across = (width + 3) / 4, blocks_down = (height + 3) / 4;
		out->pitch = blocks_across * bits * 16 / 8;
		out->slice = out->pitch * blocks_down;
	}
	else
	{
		out->pitch = (width * bits + 7) / 8;
		out->slice = out->pitch * height;
	}
	out->size = out->slice * depth;
}

/* Returns the number of faces from a header's whole format word: 6 for a cube map, else 1.
   Each face of a cube map has a chain of levels of its own. */
static inline __attribute__((always_inline)) DWORD port_container_faces(DWORD format)
{
	return (format & PORT_FORMAT_CUBEMAP) ? 6 : 1;
}

/* Halve this dimension at each mip level until it reaches one texel. */
static inline __attribute__((always_inline)) DWORD port_level_dimension(DWORD size, UINT level)
{
	DWORD const reduced = size >> level;
	return reduced ? reduced : 1;
}

/* Find a face's level in the device's layout. The byte offset is relative
   to the start of the container's data. Return 0 for a missing container,
   face or level. */
int port_container_level(struct D3DPixelContainer const *container, DWORD face, UINT level, struct port_level *out)
{
	DWORD format, levels, width, height, depth, offset = 0, face_bytes = 0, bits;
	int compressed;
	UINT i;
	if (!container)
		return 0;
	format = (container->Format >> 8) & 0xff;
	memset(out, 0, sizeof(*out));
	if (container->Size || port_format_linear(format))
	{
		/* linear: one level, the size word gives its shape */
		if (level != 0 || face != 0)
			return 0;
		out->width = (container->Size & 0xfff) + 1;
		out->height = ((container->Size >> 12) & 0xfff) + 1;
		out->depth = 1;
		out->pitch = ((container->Size >> 24) + 1) * 64;
		out->slice = out->pitch * out->height;
		out->size = out->slice;
		return 1;
	}
	levels = port_container_levels(container->Format);
	width = 1u << ((container->Format >> 20) & 0xf);
	height = 1u << ((container->Format >> 24) & 0xf);
	depth = 1u << ((container->Format >> 28) & 0xf);
	if (level >= levels || face >= port_container_faces(container->Format))
		return 0;
	/* For face 0, stop at the requested level. For later faces, visit
	   every level to find the byte distance between faces.
	   When sampler setup builds a texture layout, it asks for each level
	   in turn. Walking the rest each time would repeat work. */
	if (face == 0)
		levels = level + 1;
	bits = (DWORD)port_format_bits(format);
	compressed = port_format_compressed(format);
	for (i = 0; i < levels; i++)
	{
		struct port_level shape;
		port_level_shape(bits, compressed, port_level_dimension(width, i), port_level_dimension(height, i),
			port_level_dimension(depth, i), &shape);
		if (i == level)
		{
			*out = shape;
			out->offset = offset;
		}
		offset = port_align(offset + shape.size, PORT_LEVEL_ALIGNMENT);
	}
	face_bytes = offset;
	out->offset += face * face_bytes;
	return 1;
}

/* Return the storage for all faces and levels, including the final
   alignment padding for a non-linear container. */
DWORD port_container_bytes(struct D3DPixelContainer const *container)
{
	struct port_level level;
	DWORD faces = port_container_faces(container->Format);
	DWORD levels = port_container_levels(container->Format), last;
	if (container->Size || port_format_linear((container->Format >> 8) & 0xff))
		return port_container_level(container, 0, 0, &level) ? level.size : 0;
	if (!port_container_level(container, faces - 1, levels - 1, &level))
		return 0;
	last = level.offset + level.size;
	return port_align(last, PORT_LEVEL_ALIGNMENT);
}
