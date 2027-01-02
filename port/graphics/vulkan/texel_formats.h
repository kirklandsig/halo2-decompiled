/* port/graphics/vulkan/texel_formats.h: a texture's texels as an image holds them: bytes, fours or four floats.
   Start at port_vk_texel_encoding to see which representation a sampler uses.
   Part of graphics_vulkan.c. */

#include "../graphics_plan.h"   /* PORT_TEXEL_PAIR */

/* Textures as images of bytes. The software path reads each channel of most formats as a
   whole number k over that channel's divisor d, and an image of bytes holds each k. On
   the exact path the shaders recover k over d (port_shader_texel_of_bytes), so the value
   is the software path's, bit for bit. Where the card supports the formats,
   HALO2_PORT_VULKAN_TEXTURE_BYTES selects bytes with 1 and fours with 0, or four floats
   where fours are off too. Unset, it is 1 on a card and 0 where the processor draws
   (port_vk_texture_bytes_mode in draw_rings.h). The lighter path ignores this setting and
   prefers bytes because the card cannot filter fours. Raw shadow depths and some other formats still use floats.
   ../docs/vulkan.md, "The texels of an image", has which format becomes what, and why each driver has its own default */
static unsigned char port_vk_bytes_refused[256];     /* formats whose byte encoding failed */
/* the counts (port_vulkan_texture_byte_counts): images made of bytes, of
   four floats (not a render target's own), fillings of bytes, retries
   with four floats after byte encoding fails */
enum { PORT_VK_BYTES_MADE, PORT_VK_FLOATS_MADE, PORT_VK_BYTES_FILLED, PORT_VK_BYTES_FAILED, PORT_VK_BYTE_COUNTS };
static unsigned long long port_vk_byte_counts[PORT_VK_BYTE_COUNTS];
static float *port_vk_decoded;                       /* a level's decoded texels, before their bytes */
static size_t port_vk_decoded_room;

static int port_vk_texture_bytes_on(void)
{
	if (port_vk_texture_bytes_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_BYTES");
		port_vk_texture_bytes_mode = port_vk_light || (v && (*v == '0' || *v == '1') && !v[1] ? *v == '1' : !port_vk_processor);
	}
	return port_vk_texture_bytes_mode;
}

/* Textures as images of fours. Each texel holds the bytes of the four texels that a
   filtered read there weighs: its own, the one after it, the one below and the one below and
   after. One fetch takes the place of four when port_shader_quick_address handles both axes.
   Otherwise the shader still makes four fetches (../docs/vulkan.md, "The texels of an image").
   The shaders must know of it, so it goes with the constants in the shader's key
   (HALO2_PORT_VULKAN_FIXED_STATE). HALO2_PORT_VULKAN_TEXTURE_FOURS: 0 turns fours off, unset or 1
   allows them. HALO2_PORT_VULKAN_TEXTURE_BYTES=1 comes before it */
enum { PORT_VK_FOURS_MADE, PORT_VK_FOURS_FILLED, PORT_VK_FOUR_COUNTS };
static unsigned long long port_vk_four_counts[PORT_VK_FOUR_COUNTS];

static int port_vk_texture_fours_on(void)
{
	if (port_vk_texture_fours_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_FOURS");
		port_vk_texture_fours_mode = !(v && v[0] == '0' && !v[1]);
	}
	return port_vk_texture_fours_mode && port_vk_fixed_state;
}

/* Return 1 if the volume, signed channels or format rule out exact byte encoding. */
PORT_VK_INLINE int port_vk_lacks_exact_bytes(struct port_sampler const *s, unsigned signs)
{
	return s->volume || signs || s->format >= sizeof(port_vk_bytes_refused) || port_vk_bytes_refused[s->format];
}

PORT_VK_INLINE int port_vk_cannot_filter_floats(struct port_sampler const *s)
{
	return !port_vk_float_linear && (s->mag_filter == D3DTEXF_LINEAR || s->min_filter == D3DTEXF_LINEAR ||
		s->mip_filter == D3DTEXF_LINEAR);
}

PORT_VK_INLINE unsigned port_vk_byte_signs(struct port_sampler const *s)
{
	return port_wide_kind(s->kind) == PORT_TEXEL_PAIR ? (unsigned)(s->kind - PORT_TEXEL_PAIR) : s->signs & 15;
}

/* The lighter path rounds volumes, signed textures other than pairs and formats
   that failed exact byte encoding or fall outside its table, even with a border.
   Round other pairs only if the card cannot filter floats as requested and
   neither U nor V uses a border. Hardware borders lack the sign bias.
   The game's signed reads are flat and wrap on both axes. */
PORT_VK_INLINE int port_vk_rounds(struct port_sampler const *s)
{
	return port_vk_lacks_exact_bytes(s, s->signs & 15) ||
		(port_wide_kind(s->kind) == PORT_TEXEL_PAIR && port_vk_cannot_filter_floats(s) &&
		 s->address_u != D3DTADDRESS_BORDER && s->address_v != D3DTADDRESS_BORDER);
}

/* Set the divisors for an exact byte image or return 0 for an unsupported format.
   The caller starts all four at 255. The format numbers follow port_texel_kind in graphics_samplers.c. */
PORT_VK_INLINE int port_vk_texture_divisors(DWORD format, float d[4])
{
	switch (format)
	{
	case 0x04: case 0x1d:                         /* 4-4-4-4: port_over_15 */
		d[0] = d[1] = d[2] = d[3] = 15.0f;
		break;
	case 0x02: case 0x10: case 0x03: case 0x1c:   /* 1-5-5-5: port_over_31, the alpha 1 or 0 */
		d[0] = d[1] = d[2] = 31.0f;
		break;
	case 0x05: case 0x11:                         /* 5-6-5: port_over_31 and port_over_63, the alpha 1 */
		d[0] = d[2] = 31.0f;
		d[1] = 63.0f;
		break;
	case 0x06: case PORT_VK_LINEAR_ARGB8888:      /* 8-8-8-8 words, the grays, alpha alone, the palette and */
	case 0x07: case PORT_VK_LINEAR_XRGB8888:      /* the blocks: port_over_255 */
	case 0x00: case 0x13: case 0x01: case 0x1b:
	case 0x19: case 0x1f: case 0x1a: case 0x20:
	case 0x0b: case 0x0c: case 0x0e: case 0x0f:
		break;
	default:                                      /* Raw shadow depths, two-byte pairs and unrecognized formats have no byte divisors here. */
		return 0;
	}
	return 1;
}

/* Like PORT_VK_FOURS, these encodings give the texel size in their low byte. */
enum { PORT_VK_BYTE_TEXEL = 4, PORT_VK_FLOAT_TEXEL = 16 };

/* Chooses how the image stores each texel. Returns 4 for four bytes,
   PORT_VK_FOURS for four neighboring texels packed together, or 16 for
   four floats. For either byte encoding, fills divisors in red, green,
   blue, alpha order. For floats, leaves divisors untouched. */
static DWORD port_vk_texel_encoding(struct port_sampler const *s, float divisors[4])
{
	float d[4] = {255.0f, 255.0f, 255.0f, 255.0f};
	/* The lighter way favors bytes for filtering.
	   port_vk_texels_rounded rounds the values where needed. */
	if (port_vk_light && s->format != PORT_SHADOW_FORMAT && port_vk_rounds(s))
	{
		memcpy(divisors, d, sizeof(d));
		return PORT_VK_BYTE_TEXEL;
	}
	/* Rounding looks only at the four channel bits. Exact encoding requires the whole sign field to be zero. */
	if (!(port_vk_texture_bytes_on() || port_vk_texture_fours_on()) || port_vk_lacks_exact_bytes(s, s->signs) ||
		!port_vk_texture_divisors(s->format, d))
		return PORT_VK_FLOAT_TEXEL;
	memcpy(divisors, d, sizeof(d));
	return port_vk_texture_bytes_on() ? PORT_VK_BYTE_TEXEL : PORT_VK_FOURS;
}

/* Decode one face or volume slice into the shared float buffer. Return 0 if it cannot grow. */
PORT_VK_INLINE int port_vk_decode_face(struct port_sampler const *s, DWORD level,
	DWORD face, size_t values)
{
	if (values > port_vk_decoded_room)
	{
		float *more = realloc(port_vk_decoded, values * sizeof(float));
		if (!more)
			return 0;
		port_vk_decoded = more;
		port_vk_decoded_room = values;
	}
	port_sampler_decode(s, level, face, port_vk_decoded);
	return 1;
}

/* Write one byte per channel for this face or volume slice. Return 0 if a byte k divided by
   the channel's divisor cannot reproduce the software value bit for bit, or if allocation fails.
   Volumes and signed channels need the float decoder when port_sampler_decode_bytes declines. */
static int port_vk_texels_to_bytes(struct port_sampler const *s, DWORD level, DWORD face, size_t texels,
	float const divisors[4], unsigned char *out)
{
	static float const by[] = {255.0f, 63.0f, 31.0f, 15.0f};
	enum { tables = sizeof(by) / sizeof(by[0]) };
	static float fractions[tables][256];
	static int initialized;
	size_t i, values = texels * 4;
	int c, table[4];
	if (port_sampler_decode_bytes(s, level, face, (uint32_t *)(void *)out))
		return 1;
	if (!initialized)
	{
		int t, k;
		for (t = 0; t < tables; t++)
			for (k = 0; k < 256; k++)
				fractions[t][k] = k <= (int)by[t] ? (float)k / by[t] : -1.0f;
		initialized = 1;
	}
	for (c = 0; c < 4; c++)
	{
		int t = 0;
		while (t < tables && divisors[c] != by[t])
			t++;
		if (t == tables)
			return 0;
		table[c] = t;
	}
	if (!port_vk_decode_face(s, level, face, values))
		return 0;
	for (i = 0; i < values; i++)
	{
		float value = port_vk_decoded[i], d = divisors[i & 3], scaled = value * d + 0.5f;
		uint32_t got, wanted;
		int k;
		/* the k nearest value * d (a value that is k over d is within far
		   less than a half of it), then its division compared bit for bit */
		if (!(scaled >= 0.0f && scaled < d + 1.0f))
			return 0;
		k = (int)scaled;
		memcpy(&got, &value, 4);
		memcpy(&wanted, &fractions[table[i & 3]][k], 4);
		if (got != wanted)
			return 0;
		out[i] = (unsigned char)k;
	}
	return 1;
}

/* Return the size of one face or slice. Level zero uses the sampler's own dimensions. */
PORT_VK_INLINE VkExtent2D port_vk_level_extent(struct port_sampler const *s, DWORD level)
{
	if (!level)
		return (VkExtent2D){ s->width, s->height };
	return (VkExtent2D){ s->mips[level].width, s->mips[level].height };
}

/* Map an RGBA channel index to its sign bit. The sampler stores the bits in ARGB order, alpha lowest. */
PORT_VK_INLINE unsigned port_vk_channel_sign_bit(unsigned channel)
{
	return channel == 3 ? 1u : 2u << channel;
}

/* Writes one face of a mip level or one volume slice as rounded bytes for the lighter path.
   Returns 1 on success and 0 if the decode buffer cannot grow.
   Each unsigned channel gets the nearest byte k whose value is k divided by 255.
   A signed channel represents twice a signed byte divided by 255. Adding 128 to that byte
   keeps the card's filter from crossing a jump from 127 to -128. vulkan/light_reads.h
   removes the offset. */
static int port_vk_texels_rounded(struct port_sampler const *s, DWORD level, DWORD face, unsigned char *out)
{
	unsigned const signs = port_vk_byte_signs(s);
	VkExtent2D const extent = port_vk_level_extent(s, level);
	size_t const values = 4 * (size_t)extent.width * extent.height;
	size_t i;
	if (!port_vk_decode_face(s, level, face, values))
		return 0;
	for (i = 0; i < values; i++)
	{
		int const biased = signs & port_vk_channel_sign_bit(i & 3);
		float const k = biased ? port_vk_decoded[i] * 127.5f + 128.0f : port_vk_decoded[i] * 255.0f;
		out[i] = (unsigned char)(k > 0.0f ? k < 255.0f ? k + 0.5f : 255.0f : 0.0f);
	}
	return 1;
}

/* Writes one face of a mip level to the staging buffer. Returns 1 on
   success or 0 if the caller needs to try another encoding.
   Supply the format's own divisors. Only fours need an intermediate
   face of bytes. Refill it even for a texture at the same address,
   since the game can rewrite it or its palette. */
int port_vulkan_texture_level(struct port_sampler const *s, DWORD level, DWORD face, float const divisors[4],
	int fours, BYTE *out)
{
	static uint32_t *bytes;
	static size_t room;
	VkExtent2D const extent = port_vk_level_extent(s, level);
	size_t const texels = (size_t)extent.width * extent.height;
	BYTE *to = out;
	if (fours)
	{
		if (texels > room)
		{
			uint32_t *more = realloc(bytes, texels * sizeof(*bytes));
			if (!more)
				return 0;
			bytes = more;
			room = texels;
		}
		to = (BYTE *)bytes;
	}
	if (!port_sampler_bytes(s, level, face, divisors, to) &&
		!port_vk_texels_to_bytes(s, level, face, texels, divisors, to))
		return 0;
	if (fours)
		port_texels_fours(bytes, extent.width, extent.height, out);
	return 1;
}
