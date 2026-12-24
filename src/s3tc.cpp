// @flags /O2 /Gr
/* The S3TC decoders read a single pixel from a 4 by 4 block. Both coordinates range from 0 to 3. */

#include "base_definitions.h"
#include <string.h>
#include "timing_counters_and_fixups.h"

void s3tc_expand_rgb565(const word *rgb, S3TC_COLOR *out);

/* DXT1 stores two RGB565 endpoints and a two-bit palette index for each pixel. */
struct S3TCBlockRGB
{
	word first_endpoint;
	word second_endpoint;
	long indices;
};

/* DXT3 stores four bits of alpha per pixel before the color block. */
struct S3TCBlockRGBA_explicit
{
	word alpha[4];
	S3TCBlockRGB rgb;
};

/* DXT5 stores two alpha endpoints and a three-bit alpha index per pixel before the colors. */
struct S3TCBlockRGBA_interpolated
{
	byte alpha0;
	byte alpha1;
	byte alpha_indices[6];
	S3TCBlockRGB rgb;
};

// The fourth color is transparent when the first endpoint is no greater than the second.
// A null block clears all 16 output colors even though a normal call writes just one.
// @retail 0x223ed0
void s3tc_decode_dxt1_pixel(S3TCBlockRGB const *block, S3TC_COLOR *out, short x, short y)
{
	S3TC_COLOR colors[4];
	long i;

	if (!block)
	{
		memset(out, 0, 16 * sizeof(S3TC_COLOR));
		return;
	}

	s3tc_expand_rgb565(&block->first_endpoint, &colors[0]);
	s3tc_expand_rgb565(&block->second_endpoint, &colors[1]);
	colors[0].a = colors[1].a = colors[2].a = 0xff;
	if (block->first_endpoint > block->second_endpoint)
	{
		for (i = 0; i < 3; i++)
		{
			word color0 = ((byte *)&colors[0])[i];
			word color1 = ((byte *)&colors[1])[i];

			((byte *)&colors[2])[i] = (byte)((2 * color0 + color1 + 1) / 3);
			((byte *)&colors[3])[i] = (byte)((color0 + 2 * color1 + 1) / 3);
		}
		colors[3].a = 0xff;
	}
	else
	{
		i = 0;
		do
		{
			((byte *)&colors[2])[i] = (byte)((((byte *)&colors[0])[i] + ((byte *)&colors[1])[i]) / 2);
			((byte *)&colors[3])[i] = 0;
			i++;
		}
		while (i < 3);
		colors[3].a = 0;
	}
	*out = colors[(block->indices >> (2 * (x + 4 * y))) & 3];
}

// Expands the DXT3 alpha to eight bits by repeating its four bits.
// @retail 0x224040
void DecodeBlockRGBA_explicit__single_pixel(S3TCBlockRGBA_explicit const *block, S3TC_COLOR *out, short x, short y)
{
	word alpha;

	s3tc_decode_dxt1_pixel(&block->rgb, out, x, y);
	alpha = block->alpha[y];
	alpha = (alpha >> (x * 4)) & 0xf;
	out->a = (byte)((alpha << 4) | alpha);
}

/* The DXT5 color comes from the DXT1 decoder. If the first alpha is no greater than the second,
   the last two entries in the eight-value palette give full transparency and full opacity. */
// @retail 0x224080
void DecodeBlockRGBA_interpolated__single_pixel(S3TCBlockRGBA_interpolated const *block, S3TC_COLOR *out, short x, short y)
{
	word alphas[8];
	long bits;

	s3tc_decode_dxt1_pixel(&block->rgb, out, x, y);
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
		alphas[6] = 0;
		alphas[7] = 0xff;
	}
	if (y < 2)
	{
		bits = (block->alpha_indices[2] << 16) | (block->alpha_indices[1] << 8) | block->alpha_indices[0];
		out->a = (byte)alphas[(bits >> ((x + 4 * y) * 3)) & 7];
	}
	else
	{
		bits = (block->alpha_indices[5] << 16) | (block->alpha_indices[4] << 8) | block->alpha_indices[3];
		out->a = (byte)alphas[(bits >> ((x + 4 * y - 8) * 3)) & 7];
	}
}
