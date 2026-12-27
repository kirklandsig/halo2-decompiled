// @flags /O2 /arch:SSE /Gr
/* Makes the texture that holds a frame of a movie: its memory and its header. */

#include "base_definitions.h"
#include <xtl.h>
#include "slot_handler.h"
#include "render_targets.h"
#include "bitmap_layout.h"

__declspec(noinline) long bitmap_compute_total_size(
	short width, short height, short depth, short format, short alignment, long mipmap_count);

/* The graphics device's format for each bitmap format, for textures whose rows lie one after the other. -1 where
   there is none. */
PRIVATE const dword g_bink_frame_format_table[24] =
{
	31, 19, 27, 32, -1, -1, 17, -1, 16, 29, 30, 18,
	-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 23, 23
};

typedef void *(__stdcall *texture_allocate_proc)(long size, long alignment);

enum
{
	k_movie_frame_row_alignment = 0x40,
	k_movie_frame_memory_alignment = 0x80
};

enum
{
	k_texture_address_mask = 0x0fffffff
};

// Allocates a movie frame, fills in its texture header and returns the header. The header assumes 32-bit pixels.
// Writes the allocation size rounded up to a multiple of 128 bytes to *size and the buffer address to *data.
// Without memory or a header, sets *data to NULL and returns NULL. It still requests memory without a header
// and writes the rounded size to *size in all cases.
// @retail 0x23e340
D3DTexture *bink_create_frame_texture(long width, long height, short format,
	texture_allocate_proc allocate, long *size, void **data, D3DTexture *header)
{
	long bytes = bitmap_compute_total_size((short)width, (short)height, 1, format, k_movie_frame_row_alignment, 0);
	long aligned = (-bytes & (k_movie_frame_memory_alignment - 1)) + bytes;
	D3DTexture *result = header;
	void *buffer = allocate(aligned, k_movie_frame_memory_alignment);
	if (header && buffer)
	{
		dword texture_format = g_bink_frame_format_table[format];
		header->Lock = 0;
		/* the length of a row in units of 64 bytes, the height and the width, each less one */
		header->Size = (((((dword)width * 4) >> 6) - 1) << 24) | ((height - 1) << 12) | (width - 1);
		header->Format = (texture_format << 8) | (dword)k_texture_format_linear_base;
		header->Data = (dword)buffer & (dword)k_texture_address_mask;
		header->Common = k_texture_header_common;
	}
	else
	{
		buffer = 0;
		result = 0;
	}
	*size = aligned;
	*data = buffer;
	return result;
}
