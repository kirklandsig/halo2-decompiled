// @flags /O2 /Gr
/* Decodes single pixels of compressed textures. S3TC is the block compression that Direct3D calls DXT.
   Each block holds 4 by 4 pixels as two endpoint colors, the ends of a small palette, and a palette index per
   pixel. DXT3 and DXT5 blocks store alpha in front of the colors. Column and row both run from 0 to 3. */

#include "base_definitions.h"
#include <string.h>
#include "compressed_block_color.h"
#include "s3tc.h"
#include "layout_checks.h"

#define k_s3tc_dxt1_index_bits 2
#define k_s3tc_dxt1_index_mask 3
#define k_s3tc_dxt3_alpha_bits 4
#define k_s3tc_dxt3_alpha_mask 0xf
#define k_s3tc_dxt5_alpha_index_bits 3
#define k_s3tc_dxt5_alpha_index_mask 7
#define k_s3tc_half_block_pixel_count 8

enum
{
	k_s3tc_dxt1_palette_count = 4,
	k_s3tc_dxt5_alpha_palette_count = 8,
	k_s3tc_dxt5_alpha_index_bytes = 6,
	k_s3tc_rgb_channel_count = 3,
	k_s3tc_alpha_transparent = 0,
	k_s3tc_alpha_opaque = 0xff,
	k_s3tc_half_block_rows = 2
};

/* DXT1 stores two endpoints and a two-bit palette index for each pixel. An endpoint is an RGB565 color:
   five bits of red, six of green and five of blue. */
struct S3TCBlockRGB
{
	word first_endpoint;
	word second_endpoint;
	long indices;
};
CHECK_SIZE(S3TCBlockRGB, 8);

/* DXT3 stores four bits of alpha per pixel before the color block. */
struct S3TCBlockRGBA_explicit
{
	word alpha[k_s3tc_block_dimension];
	S3TCBlockRGB rgb;
};
CHECK_SIZE(S3TCBlockRGBA_explicit, 0x10);

/* DXT5 stores two alpha endpoints and a three-bit alpha index per pixel before the colors. */
struct S3TCBlockRGBA_interpolated
{
	byte alpha0;
	byte alpha1;
	byte alpha_indices[k_s3tc_dxt5_alpha_index_bytes];
	S3TCBlockRGB rgb;
};
CHECK_SIZE(S3TCBlockRGBA_interpolated, 0x10);

// Builds the block's palette of four colors and writes the one that the pixel's two-bit index selects.
// The fourth color is transparent when the first endpoint is no greater than the second.
// A null block clears all 16 output colors even though a normal call writes just one.
// @retail 0x223ed0
void s3tc_decode_dxt1_pixel(S3TCBlockRGB const *block, S3TC_COLOR *pixel, short column, short row)
{
	S3TC_COLOR colors[k_s3tc_dxt1_palette_count];
	long channel;

	if (!block)
	{
		memset(pixel, 0, k_s3tc_block_pixel_count * sizeof(S3TC_COLOR));
		return;
	}

	s3tc_expand_rgb565(&block->first_endpoint, &colors[0]);
	s3tc_expand_rgb565(&block->second_endpoint, &colors[1]);
	colors[0].a = colors[1].a = colors[2].a = k_s3tc_alpha_opaque;
	if (block->first_endpoint > block->second_endpoint)
	{
		// Interpolate the three color bytes independently, rounding each result to the nearest byte.
		for (channel = 0; channel < k_s3tc_rgb_channel_count; channel++)
		{
			word first = ((byte *)&colors[0])[channel];
			word second = ((byte *)&colors[1])[channel];

			((byte *)&colors[2])[channel] = (byte)((2 * first + second + 1) / 3);
			((byte *)&colors[3])[channel] = (byte)((first + 2 * second + 1) / 3);
		}
		colors[3].a = k_s3tc_alpha_opaque;
	}
	else
	{
		// Average the endpoints rounding down. The fourth entry is transparent black.
		channel = 0;
		do
		{
			((byte *)&colors[2])[channel] = (byte)((((byte *)&colors[0])[channel] + ((byte *)&colors[1])[channel]) / 2);
			((byte *)&colors[3])[channel] = 0;
			channel++;
		}
		while (channel < k_s3tc_rgb_channel_count);
		colors[3].a = k_s3tc_alpha_transparent;
	}

	*pixel = colors[(block->indices >> (k_s3tc_dxt1_index_bits * (column + k_s3tc_block_dimension * row))) &
		k_s3tc_dxt1_index_mask];
}

// Takes the pixel's color from the DXT1 decoder and replaces its alpha with the one stored in the block.
// Repeating the four stored bits gives an eight-bit value.
// @retail 0x224040
void s3tc_decode_dxt3_pixel(S3TCBlockRGBA_explicit const *block, S3TC_COLOR *pixel, short column, short row)
{
	word alpha;

	s3tc_decode_dxt1_pixel(&block->rgb, pixel, column, row);
	alpha = block->alpha[row];
	alpha = (alpha >> (column * k_s3tc_dxt3_alpha_bits)) & k_s3tc_dxt3_alpha_mask;
	pixel->a = (byte)((alpha << k_s3tc_dxt3_alpha_bits) | alpha);
}

/* Takes the pixel's color from the DXT1 decoder and selects its alpha from a separate palette of eight values.
   If the first alpha is no greater than the second, the last two entries give full transparency
   and full opacity. */
// @retail 0x224080
void s3tc_decode_dxt5_pixel(S3TCBlockRGBA_interpolated const *block, S3TC_COLOR *pixel, short column, short row)
{
	word alphas[k_s3tc_dxt5_alpha_palette_count];
	long packed_alpha_indices;

	s3tc_decode_dxt1_pixel(&block->rgb, pixel, column, row);
	alphas[0] = block->alpha0;
	alphas[1] = block->alpha1;
	if (alphas[0] > alphas[1])
	{
		alphas[2] = (word)((6 * alphas[0] + 1 * alphas[1]) / 7);
		alphas[3] = (word)((5 * alphas[0] + 2 * alphas[1]) / 7);
		alphas[4] = (word)((4 * alphas[0] + 3 * alphas[1]) / 7);
		alphas[5] = (word)((3 * alphas[0] + 4 * alphas[1]) / 7);
		alphas[6] = (word)((2 * alphas[0] + 5 * alphas[1]) / 7);
		alphas[7] = (word)((1 * alphas[0] + 6 * alphas[1]) / 7);
	}
	else
	{
		alphas[2] = (word)((4 * alphas[0] + 1 * alphas[1]) / 5);
		alphas[3] = (word)((3 * alphas[0] + 2 * alphas[1]) / 5);
		alphas[4] = (word)((2 * alphas[0] + 3 * alphas[1]) / 5);
		alphas[5] = (word)((1 * alphas[0] + 4 * alphas[1]) / 5);
		alphas[6] = k_s3tc_alpha_transparent;
		alphas[7] = k_s3tc_alpha_opaque;
	}

	// Two rows of three-bit indices fit in three bytes. Read only the half containing this pixel.
	if (row < k_s3tc_half_block_rows)
	{
		packed_alpha_indices = (block->alpha_indices[2] << 16) | (block->alpha_indices[1] << 8) | block->alpha_indices[0];
		pixel->a = (byte)alphas[(packed_alpha_indices >>
			((column + k_s3tc_block_dimension * row) *
			k_s3tc_dxt5_alpha_index_bits)) & k_s3tc_dxt5_alpha_index_mask];
	}
	else
	{
		packed_alpha_indices = (block->alpha_indices[5] << 16) | (block->alpha_indices[4] << 8) | block->alpha_indices[3];
		pixel->a = (byte)alphas[(packed_alpha_indices >>
			((column + k_s3tc_block_dimension * row - k_s3tc_half_block_pixel_count) *
			k_s3tc_dxt5_alpha_index_bits)) & k_s3tc_dxt5_alpha_index_mask];
	}
}
