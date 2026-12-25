/* port/graphics/graphics_texels.c: a whole level of a texture as bytes, as the
   graphics card takes it (graphics_vulkan.c fills its images from here). */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics.h"
#include "graphics_plan.h"

/* The backend's image of a texture holds each channel as the whole number it
   is over its channel's divisor (graphics_vulkan.c, "textures as images of
   bytes"). Taken from port_sampler_decode's numbers, that is a division's
   table, a product and a compare for every channel of every texel: 50 to 150
   ms in the frame a level's new textures come in, on the game's own thread.
   Here the whole numbers are taken as the texture has them, blocks as the
   eight-pixel reads take theirs (port_wide_block_texels), and nothing is
   rounded. HALO2_PORT_PIXEL_DECODE=0 turns it off (0 is answered, and the
   caller goes the long way); check also decodes each level the long way and
   compares the two. port/speed/host/card_bytes_test.c holds every kind against it */

/* a word's four bytes in the image's order: red first */
static inline __attribute__((always_inline)) uint32_t port_bytes_turned(uint32_t word)
{
	return (word & 0xff00ff00u) | (word >> 16 & 0xff) | (word & 0xff) << 16;
}

/* a texel of 16 bits whose channels are fewer than 8 bits wide */
static inline __attribute__((always_inline)) uint32_t port_bytes_narrow(int kind, uint32_t v)
{
	switch (kind)
	{
	case PORT_TEXEL_ARGB4444:
		return (v >> 8 & 15) | (v >> 4 & 15) << 8 | (v & 15) << 16 | (v >> 12 & 15) << 24;
	case PORT_TEXEL_RGB565:
		return (v >> 11 & 31) | (v >> 5 & 63) << 8 | (v & 31) << 16 | 0xff000000u;
	default:   /* PORT_TEXEL_ARGB1555, PORT_TEXEL_XRGB1555 */
		return (v >> 10 & 31) | (v >> 5 & 31) << 8 | (v & 31) << 16 |
			(kind == PORT_TEXEL_XRGB1555 || (v & 0x8000) ? 0xff000000u : 0);
	}
}

/* where a texel lies in a swizzled level (a volume's: in its first slice) */
static DWORD port_bytes_place(struct port_sampler const *s, DWORD x, DWORD y)
{
	return s->depth > 1 ? port_swizzle3(x, y, 0, s->width, s->height, s->depth) : port_swizzle(x, y, s->width, s->height);
}

/* a level's rows, for one kind */
static inline __attribute__((always_inline)) void port_bytes_rows(struct port_sampler const *s, int kind, int narrow,
	uint32_t *out)
{
	DWORD bytes = narrow ? 2 : port_wide_bytes(kind), x, y, side = 0;
	int steps = !(s->width & (s->width - 1));   /* a column's bits are all of width - 1's */
	if (s->swizzled)
		side = port_bytes_place(s, s->width - 1, 0);
	for (y = 0; y < s->height; y++, out += s->width)
	{
		BYTE const *row = s->bits + (s->swizzled ? port_bytes_place(s, 0, y) * bytes : y * s->pitch);
		DWORD across = 0;
		for (x = 0; x < s->width; x++)
		{
			BYTE const *p = row + (s->swizzled ? across : x) * bytes;
			out[x] = narrow ? port_bytes_narrow(kind, p[0] | (uint32_t)p[1] << 8) :
				port_bytes_turned(port_wide_word(s, kind, p));
			/* (the next column's bits, the row's lying apart) */
			across = steps || !s->swizzled ? (across - side) & side : port_bytes_place(s, x + 1, 0);
		}
	}
}

/* Four 32-bit texels are contiguous in a linear row. In swizzled order
   they come in pairs. The column bits of width - 4 leave the two low
   bits out, so across advances by four columns. */
static void port_bytes_words(struct port_sampler const *s, uint32_t *out)
{
	__m128i const alpha = _mm_set1_epi32(s->kind == PORT_TEXEL_XRGB8888 ? (int)0xff000000u : 0);
	DWORD x, y, side = port_bytes_place(s, s->width - 4, 0), second = port_bytes_place(s, 2, 0);
	for (y = 0; y < s->height; y++, out += s->width)
	{
		BYTE const *row = s->bits + (s->swizzled ? port_bytes_place(s, 0, y) * 4 : y * s->pitch);
		DWORD across = 0;
		for (x = 0; x < s->width; x += 4)
		{
			__m128i v;
			if (s->swizzled)
			{
				BYTE const *pair = row + 4 * across;
				v = _mm_unpacklo_epi64(_mm_loadl_epi64((__m128i const *)(void const *)pair),
					_mm_loadl_epi64((__m128i const *)(void const *)(pair + 4 * second)));
				across = (across - side) & side;
			}
			else
				v = _mm_loadu_si128((__m128i const *)(void const *)(row + 4 * x));
			_mm_storeu_si128((__m128i *)(void *)(out + x), _mm_or_si128(port_bytes_red_first(v), alpha));
		}
	}
}

/* a compressed level whose last row or column of blocks lies partly past it,
   the smallest levels among them */
static inline __attribute__((always_inline)) void port_block_bytes(struct port_sampler const *s, int kind, uint32_t *out)
{
	DWORD const block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	DWORD x, y, j;
	for (y = 0; y < s->height; y += 4)
	{
		BYTE const *block = s->bits + (size_t)(y / 4) * s->pitch;
		for (x = 0; x < s->width; x += 4, block += block_bytes)
		{
			uint32_t __attribute__((aligned(16))) texels[16];
			port_wide_block_texels(texels, block, kind, 0);
			for (j = 0; j < 4 && y + j < s->height; j++)
			{
				uint32_t *to = out + (size_t)(y + j) * s->width + x;
				__m128i v = _mm_load_si128((__m128i const *)(void const *)(texels + 4 * j));
				v = port_bytes_red_first(v);
				if (x + 4 <= s->width)
					_mm_storeu_si128((__m128i *)(void *)to, v);
				else
				{
					_mm_store_si128((__m128i *)(void *)(texels + 4 * j), v);
					memcpy(to, texels + 4 * j, (s->width - x) * sizeof(*to));
				}
			}
		}
	}
}

/* a compressed level: whole blocks have four complete rows to write */
static inline __attribute__((always_inline)) void port_bytes_blocks(struct port_sampler const *s, int kind, uint32_t *out)
{
	DWORD x, y, width = s->width;
	if ((width | s->height) & 3)
	{
		port_block_bytes(s, kind, out);
		return;
	}
	for (y = 0; y < s->height; y += 4)
	{
		BYTE const *block = s->bits + (size_t)(y / 4) * s->pitch;
		for (x = 0; x < width; x += 4, block += kind == PORT_TEXEL_DXT1 ? 8 : 16)
		{
			uint32_t texels[16], *to = out + (size_t)y * width + x;
			port_wide_block_texels(texels, block, kind, 1);
			memcpy(to, texels, 16);
			memcpy(to + width, texels + 4, 16);
			memcpy(to + 2 * width, texels + 8, 16);
			memcpy(to + 3 * width, texels + 12, 16);
		}
	}
}

/* the check: the level the long way, each channel's whole number the
   nearest to its value times its divisor */
static void port_bytes_checked(struct port_sampler const *sampler, DWORD level, DWORD face, size_t texels,
	float const divisors[4], BYTE const *got)
{
	static unsigned long levels, wrong;
	float *values = (float *)malloc(texels * 4 * sizeof(float));
	size_t i;
	if (!values)
		return;
	port_sampler_decode(sampler, level, face, values);
	for (i = 0; i < 4 * texels; i++)
		if ((float)got[i] / divisors[i & 3] != values[i])
			break;
	levels++;
	if (i < 4 * texels)
		wrong++;
	if (i < 4 * texels ? wrong <= 20 : !(levels & (levels - 1)))
		fprintf(stderr, "pixel bytes check: %lu levels compared, %lu different\n", levels, wrong);
	free(values);
}

/* the face's texels of the level S, each channel as the whole number the
   texture has for it; 0, with nothing written, for a kind with none (a depth,
   a pair of signed bytes) */
static int port_bytes_level(struct port_sampler *s, DWORD face, uint32_t *out)
{
	s->bits += (size_t)face * s->face_bytes;
	switch (s->kind)
	{
	case PORT_TEXEL_ARGB8888: case PORT_TEXEL_XRGB8888:
		if (!(s->width & 3) && !(s->swizzled && (s->width & (s->width - 1))))
			port_bytes_words(s, out);
		else
			port_bytes_rows(s, s->kind, 0, out);
		break;
	case PORT_TEXEL_Y8: port_bytes_rows(s, PORT_TEXEL_Y8, 0, out); break;
	case PORT_TEXEL_AY8: port_bytes_rows(s, PORT_TEXEL_AY8, 0, out); break;
	case PORT_TEXEL_A8: port_bytes_rows(s, PORT_TEXEL_A8, 0, out); break;
	case PORT_TEXEL_A8Y8: port_bytes_rows(s, PORT_TEXEL_A8Y8, 0, out); break;
	case PORT_TEXEL_P8: port_bytes_rows(s, PORT_TEXEL_P8, 0, out); break;
	case PORT_TEXEL_ARGB4444: port_bytes_rows(s, PORT_TEXEL_ARGB4444, 1, out); break;
	case PORT_TEXEL_ARGB1555: port_bytes_rows(s, PORT_TEXEL_ARGB1555, 1, out); break;
	case PORT_TEXEL_XRGB1555: port_bytes_rows(s, PORT_TEXEL_XRGB1555, 1, out); break;
	case PORT_TEXEL_RGB565: port_bytes_rows(s, PORT_TEXEL_RGB565, 1, out); break;
	case PORT_TEXEL_DXT1: port_bytes_blocks(s, PORT_TEXEL_DXT1, out); break;
	case PORT_TEXEL_DXT3: port_bytes_blocks(s, PORT_TEXEL_DXT3, out); break;
	case PORT_TEXEL_DXT5: port_bytes_blocks(s, PORT_TEXEL_DXT5, out); break;
	default: return 0;
	}
	return 1;
}

/* one level's face of a texture into OUT, four bytes a texel (red, green,
   blue, alpha), each the whole number that over its channel's of DIVISORS is
   port_sampler_decode's value. 0, with nothing written, for a texture it
   does not take, including signed parts and other divisors than the kind's */
int port_sampler_bytes(struct port_sampler const *sampler, DWORD level, DWORD face, float const divisors[4], BYTE *out)
{
	struct port_sampler s;
	float red = 255.0f, green = 255.0f, blue = 255.0f, alpha = 255.0f;
	int on = port_decode_blocks();
	if (!on || sampler->volume || sampler->signs)
		return 0;
	port_sampler_level_of(sampler, level, &s);
	if (s.kind == PORT_TEXEL_ARGB4444)
		red = green = blue = alpha = 15.0f;
	else if (s.kind == PORT_TEXEL_ARGB1555 || s.kind == PORT_TEXEL_XRGB1555 || s.kind == PORT_TEXEL_RGB565)
	{
		red = blue = 31.0f;
		green = s.kind == PORT_TEXEL_RGB565 ? 63.0f : 31.0f;
	}
	if (divisors[0] != red || divisors[1] != green || divisors[2] != blue || divisors[3] != alpha ||
		(s.swizzled && (s.depth > 1 || (s.width & (s.width - 1)))) || !port_bytes_level(&s, face, (uint32_t *)(void *)out))
		return 0;
	if (on == 2)
		port_bytes_checked(sampler, level, face, (size_t)s.width * s.height, divisors, out);
	return 1;
}

/* the same for a caller that knows each kind's divisors itself; it takes a
   swizzled volume's first slice too, and a swizzled width that is no power of
   two, but no level wider than PORT_BYTES_WIDEST */
#define PORT_BYTES_WIDEST 4096
int port_sampler_decode_bytes(struct port_sampler const *sampler, DWORD level, DWORD face, uint32_t *out)
{
	struct port_sampler s;
	port_sampler_level_of(sampler, level, &s);
	return port_decode_blocks() && !s.volume && !s.signs && s.width <= PORT_BYTES_WIDEST && port_bytes_level(&s, face, out);
}

/* a level's texels four together for an image of fours: each with the one
   after it, the one below and the one below and after (the last column's
   after it the first's, the last row's below it the first's) */
void port_texels_fours(uint32_t const *texels, DWORD width, DWORD height, BYTE *out)
{
	DWORD x, y;
	for (y = 0; y < height; y++)
	{
		uint32_t const *row = texels + (size_t)y * width, *below = y + 1 < height ? row + width : texels;
		for (x = 0; x + 5 <= width; x += 4, out += 64)
		{
			__m128i a = _mm_loadu_si128((__m128i const *)(void const *)(row + x));
			__m128i b = _mm_loadu_si128((__m128i const *)(void const *)(row + x + 1));
			__m128i c = _mm_loadu_si128((__m128i const *)(void const *)(below + x));
			__m128i d = _mm_loadu_si128((__m128i const *)(void const *)(below + x + 1));
			__m128i top = _mm_unpacklo_epi32(a, b), bottom = _mm_unpacklo_epi32(c, d);
			_mm_storeu_si128((__m128i *)(void *)out, _mm_unpacklo_epi64(top, bottom));
			_mm_storeu_si128((__m128i *)(void *)(out + 16), _mm_unpackhi_epi64(top, bottom));
			top = _mm_unpackhi_epi32(a, b);
			bottom = _mm_unpackhi_epi32(c, d);
			_mm_storeu_si128((__m128i *)(void *)(out + 32), _mm_unpacklo_epi64(top, bottom));
			_mm_storeu_si128((__m128i *)(void *)(out + 48), _mm_unpackhi_epi64(top, bottom));
		}
		for (; x < width; x++, out += 16)
		{
			DWORD after = x + 1 < width ? x + 1 : 0;
			uint32_t four[4];
			four[0] = row[x];
			four[1] = row[after];
			four[2] = below[x];
			four[3] = below[after];
			memcpy(out, four, sizeof(four));
		}
	}
}
