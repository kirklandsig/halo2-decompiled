/* port/graphics/graphics_texels.c converts a texture level to bytes for the
   images that graphics_vulkan.c fills.

   Start with port_sampler_bytes to see how the decoder checks the caller's
   channel divisors. Use port_sampler_decode_bytes when the caller already
   knows which divisors to use. It skips that check. Both use
   port_bytes_level to choose a decoder. For an image of fours,
   port_texels_fours packs each decoded texel with three neighbors.

   The backend's image of a texture holds each channel as a whole number, which
   over the channel's divisor is the value the software path reads. Most formats
   have that number in the texel itself, so it is taken from there: a new level's
   textures are ready much sooner than by way of the values
   (port_sampler_decode), and nothing is rounded. Recovering the bytes from the
   values takes a multiply, a table lookup and a comparison per channel.
   Measurements put that work at 50 to 150 ms on the game thread in the
   frame that loads a new level's textures. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_plan.h"

/* The byte readers and port_sampler_decode share the mode. Only port_sampler_bytes runs the check.
   See host/decode_test.c and port/speed/host/card_bytes_test.c. */
enum { PORT_DECODE_OFF, PORT_DECODE_BLOCKS, PORT_DECODE_CHECK };

/* Returns the texture decoding mode selected by HALO2_PORT_PIXEL_DECODE.
   The default allows whole blocks and direct decoding to bytes. Setting it to 0 disables both.
   With check, port_sampler_bytes also compares its bytes with the decoded values. */
int port_decode_mode(void)
{
	static int value = -1;
	if (value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_DECODE");
		value = asked && !strcmp(asked, "0") ? PORT_DECODE_OFF :
			asked && !strcmp(asked, "check") ? PORT_DECODE_CHECK : PORT_DECODE_BLOCKS;
	}
	return value;
}

/* a word's four bytes in the image's order: red first */
static inline __attribute__((always_inline)) uint32_t port_word_red_first(uint32_t word)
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

/* Locate a texel in a swizzled level, where the column and row bits interleave.
   For a volume, use the first slice. */
static DWORD port_bytes_place(struct port_sampler const *s, DWORD x, DWORD y)
{
	return s->depth > 1 ? port_swizzle3(x, y, 0, s->width, s->height, s->depth) : port_swizzle(x, y, s->width, s->height);
}

/* a level a texel at a time, for one kind. narrow: its channels have fewer than
   8 bits (port_bytes_narrow) */
static inline __attribute__((always_inline)) void port_bytes_rows(struct port_sampler const *s, int kind, int narrow,
	uint32_t *out)
{
	DWORD bytes = narrow ? 2 : port_wide_bytes(kind), x, y, side = 0;
	/* in a swizzled level whose width is a power of two, SIDE has the bits a column's number is spread over. A
	   subtraction of SIDE under that mask goes on to the next column; otherwise each column's place is worked out */
	int power_of_two = !(s->width & (s->width - 1));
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
				port_word_red_first(port_wide_word(s, kind, p));
			across = power_of_two || !s->swizzled ? (across - side) & side : port_bytes_place(s, x + 1, 0);
		}
	}
}

/* Converts a level of 32-bit texels to rows of red, green, blue and alpha bytes, four texels at a time.
   In swizzled order the texels come in pairs, the second pair SECOND texels after the first.
   SIDE leaves out the low column bits so each step advances by four columns (port_bytes_rows). */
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

/* Decode a level with partial 4 x 4 blocks. Copy only the texels inside its edges. */
static inline __attribute__((always_inline)) void port_bytes_clipped_blocks(struct port_sampler const *s,
	int kind, DWORD block_bytes, uint32_t *out)
{
	DWORD x, y, j;
	for (y = 0; y < s->height; y += 4)
	{
		BYTE const *block = s->bits + (size_t)(y / 4) * s->pitch;
		for (x = 0; x < s->width; x += 4, block += block_bytes)
		{
			DWORD const remaining = s->width - x;
			uint32_t texels[16];
			port_wide_block_texels(texels, block, kind, 1);
			for (j = 0; j < 4 && y + j < s->height; j++)
			{
				uint32_t *to = out + (size_t)(y + j) * s->width + x;
				/* Keep the full row a constant-size copy so it compiles to a vector load and store. */
				if (remaining >= 4)
					memcpy(to, texels + 4 * j, 4 * sizeof(*to));
				else
					memcpy(to, texels + 4 * j, remaining * sizeof(*to));
			}
		}
	}
}

/* Decode a compressed level. When both dimensions are multiples of four, copy four full rows per block. */
static inline __attribute__((always_inline)) void port_bytes_blocks(struct port_sampler const *s,
	int kind, uint32_t *out)
{
	DWORD const block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	DWORD x, y, width = s->width;
	if ((width | s->height) & 3)
	{
		port_bytes_clipped_blocks(s, kind, block_bytes, out);
		return;
	}
	for (y = 0; y < s->height; y += 4)
	{
		BYTE const *block = s->bits + (size_t)(y / 4) * s->pitch;
		for (x = 0; x < width; x += 4, block += block_bytes)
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

/* Compare each byte divided by its channel's divisor with the value from
   port_sampler_decode. Print the counts of levels compared and levels that
   differ after each of the first 20 mismatches. Also print them after a
   match when the number compared is a power of two. */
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

/* Writes the texels of a level's face to out, each channel as the whole number
   the texture has for it. Returns 1, or 0 with nothing written for a kind that
   has none (a depth, a pair of bytes). Advances s->bits to the face even on
   refusal. Most cases give their kind as a constant to a reader that is always
   inlined, so each of these kinds gets a loop of its own */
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

/* Write one face of a texture level to OUT in red, green, blue, alpha
   order. Return 1 on success. Each byte divided by its channel's divisor
   gives the value from port_sampler_decode.
   Return 0 without writing if direct decoding is off, the format has no
   byte decoder, the texture is a volume or has signed channels, or
   DIVISORS do not match the format. Also refuse a swizzled level with
   more than one slice or a width that is not a power of two. */
int port_sampler_bytes(struct port_sampler const *sampler, DWORD level, DWORD face, float const divisors[4], BYTE *out)
{
	struct port_sampler s;
	float red = 255.0f, green = 255.0f, blue = 255.0f, alpha = 255.0f;
	int const mode = port_decode_mode();
	if (mode == PORT_DECODE_OFF || sampler->volume || sampler->signs)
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
	if (mode == PORT_DECODE_CHECK)
		port_bytes_checked(sampler, level, face, (size_t)s.width * s.height, divisors, out);
	return 1;
}

/* Writes one face of a level as one word per texel, with red in the low byte.
   The caller knows the channel divisors. Returns 1 on success or 0 without
   writing on refusal. The sampler must read a flat texture or a cube map.
   If a flat texture has several slices in storage, this reads the first.
   A swizzled width need not be a power of two. This reader uses the same
   width limit as D3DDevice_CreateTexture2. For wider levels its caller
   port_vk_texels_to_bytes falls back to decoding floats. */
#define PORT_BYTES_WIDEST 4096
int port_sampler_decode_bytes(struct port_sampler const *sampler, DWORD level, DWORD face, uint32_t *out)
{
	struct port_sampler s;
	port_sampler_level_of(sampler, level, &s);
	return port_decode_mode() && !s.volume && !s.signs && s.width <= PORT_BYTES_WIDEST &&
		port_bytes_level(&s, face, out);
}

/* a level's texels for an image of fours, 16 bytes each: the texel, the one
   after it, the one below it and the one after that. After the last column and
   below the last row come the first ones */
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
