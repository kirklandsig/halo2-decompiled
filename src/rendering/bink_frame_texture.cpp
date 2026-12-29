// @flags /O2 /arch:SSE /Gr
/* Makes the texture that holds a frame of a movie: its memory and its header. */

#include "base_definitions.h"
#include <xtl.h>
#include "slot_handler.h"
#include "render_targets.h"
#include "bitmap_layout.h"
#include "bitmap_sequences.h"

__declspec(noinline) long bitmap_compute_total_size(
	short width, short height, short depth, short format, short alignment, long mipmap_count);

/* Linear textures store rows consecutively. The entries follow e_bitmap_format order.
   NONE means unsupported. bitmap_layout.h defines the device format names in the comments.
   They also appear in the linear row of g_texture_hardware_format_table in texture_creation.cpp. */
PRIVATE const dword g_bink_frame_format_table[k_bitmap_format_count] =
{
	31,  // k_device_format_alpha_8_linear
	19,  // k_device_format_gray_8_linear
	27,  // k_device_format_alpha_gray_8_linear
	32,  // k_device_format_alpha_8_gray_8_linear
	NONE, NONE,
	17,  // k_device_format_red_5_green_6_blue_5_linear
	NONE,
	16,  // k_device_format_alpha_1_color_5_linear
	29,  // k_device_format_alpha_4_color_4_linear
	30,  // k_device_format_color_no_alpha_linear
	k_device_format_color_linear,
	NONE, NONE,
	NONE, NONE, NONE,  // DXT1, DXT3 and DXT5
	NONE, NONE,        // Palettes
	NONE, NONE, NONE,  // Floating point
	23, 23  // k_device_format_two_channels_linear for red and green or green and blue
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

// Allocates a movie frame, fills in its texture header and returns the header.
// Supply 32-bit pixels and a width divisible by 16. The header counts whole 64-byte units per row.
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
		/* Size holds the row length in 64-byte units above two 12-bit fields for height and width.
		   Each field stores one less than its value. Format has the device code in the second byte.
		   Data holds the buffer's device address, without the high bits of the processor's address. */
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
