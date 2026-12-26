/* port/graphics/vulkan/texel_formats.h: a texture's texels as an image holds them: bytes, fours or four floats */

/* textures as images of bytes. The software path's texel reads
   (graphics_samplers.c's port_texel_bytes and port_block_texel, which
   port_sampler_decode runs over a level) give each channel of the formats
   below as a whole number k over that channel's divisor d, k from 0 to d:
   its tables port_over_255, port_over_63, port_over_31 and port_over_15 hold
   the single-precision divisions (1.0 is 255 over 255, 0.0 is 0 over 255).
   Such a texture's image is one of bytes (VK_FORMAT_R8G8B8A8_UNORM, red
   first) holding each k; the fragment shaders take each k back from the byte
   read and divide it by its channel's divisor (graphics_shader_texture.c's
   port_shader_texel_of_bytes, as for a render target's own image, with each stage's
   divisors in the uniforms: port_vk_pixel_uniforms), the same
   single-precision division, so the same value as the software path's. A
   texel is a quarter of the bytes. llvmpipe reads a byte texel for eight
   pixels with one gather instruction and a four-float texel a pixel at a
   time with plain loads; on the host measured the gather is the slower, and
   with the division the byte images cost it 2 to 7% more time in a level,
   so they are off by default there.

   A graphics card has them by default. It keeps the texels it has just read
   close by, so four reads side by side cost it little, and an image of
   fours is four times the bytes to write, to send to the card and to keep
   in its memory: where a view turns or something new comes in sight, up to
   108 MB of them in one frame, which used the ring up three times over with
   a wait for the card each time. And a shape is then the same whatever the
   bitmap's format is (the divisors come with the draw), so a level has fewer
   shapes to make ahead, and a particle whose bitmap is of another format
   than its material's draws with one that is there.

   The byte readers give k directly. Where both decline, every channel is
   checked (k over d must be the decoded value, bit for bit). If one fails,
   the texture is made again of four floats, and its format is not made of
   bytes again. Four floats stay for a volume (port_shader_volume_level reads its own
   texels), a depth texture's raw depths and any other format.
   HALO2_PORT_VULKAN_TEXTURE_BYTES: 1, images of bytes; 0, of fours, or four
   floats where those are off too; unset, 1 on a card and 0 where the
   processor draws (port_vk_texture_bytes_mode, above). The lighter way has
   them always: a card filters no fours */
static unsigned char port_vk_bytes_refused[256];     /* formats found not whole numbers (made of floats since) */
/* the counts (port_vulkan_texture_byte_counts): images made of bytes, of
   four floats (not a render target's own), fillings of bytes, textures
   made again of floats (a channel not a whole number over its divisor) */
static unsigned long long port_vk_byte_counts[4];
static float port_vk_over[4][256];                   /* k / 255, 63, 31 and 15: port_over_255 and the rest */
static int port_vk_over_made;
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

/* textures as images of fours. A filtered read weighs four texels, and a
   fetch is what a read costs on the driver that draws on the processor: in a
   level the texel reads are three quarters of its threads' time, and as much
   for a texel of four bytes as for one of four floats. So each texel of such an image
   holds the bytes of the four texels a read there weighs: its own, the one
   after it, the one below and the one below and after, the texture taken to
   repeat (graphics_shader_texture.c's port_shader_fetch_fours says how a read that does
   not repeat uses it): one fetch where there were four, in the memory of
   the four floats. The bytes are the images of bytes'
   (port_vulkan_texture_level), and the same formats have them. The shaders
   must know of it, so it goes with the constants in the shader's key
   (HALO2_PORT_VULKAN_FIXED_STATE); HALO2_PORT_VULKAN_TEXTURE_BYTES=1 comes
   before it */
static unsigned long long port_vk_four_counts[2];    /* images made, fillings */

static int port_vk_texture_fours_on(void)
{
	if (port_vk_texture_fours_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_FOURS");
		port_vk_texture_fours_mode = !(v && v[0] == '0' && !v[1]);
	}
	return port_vk_texture_fours_mode && port_vk_fixed_state;
}

/* whether a texture's bytes are the nearest ones to its values and no more: a
   volume, a format whose channels are no whole numbers over their divisors, and
   one with signed parts */
static int port_vk_rounds(struct port_sampler const *s)
{
	return s->volume || (s->signs & 15) || s->format >= 256 || port_vk_bytes_refused[s->format];
}

/* the divisors of a sampler's texture's four channels (red, green, blue, alpha) when its image is
   one of bytes, 4 (the bytes a texel), or of fours, PORT_VK_FOURS; else 16 (four floats; divisors
   untouched). The formats as graphics_samplers.c's port_texel_kind lists them */
static DWORD port_vk_texture_divisors(struct port_sampler const *s, float divisors[4])
{
	float d[4] = {255.0f, 255.0f, 255.0f, 255.0f};
	/* the lighter way has every texture in bytes, as a small chip filters no
	   four floats: port_vk_texels_rounded where they are not exact */
	if (port_vk_light && s->format != PORT_SHADOW_FORMAT && port_vk_rounds(s))
	{
		memcpy(divisors, d, sizeof(d));
		return 4;
	}
	/* (signed parts are no whole number over a divisor) */
	if (!(port_vk_texture_bytes_on() || port_vk_texture_fours_on()) || s->volume || s->signs || s->format >= 256 ||
		port_vk_bytes_refused[s->format])
		return 16;
	switch (s->format)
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
	case 0x06: case 0x12: case 0x07: case 0x1e:   /* 8-8-8-8 words, the greys, alpha alone, the palette and */
	case 0x00: case 0x13: case 0x01: case 0x1b:   /* the blocks: port_over_255 */
	case 0x19: case 0x1f: case 0x1a: case 0x20:
	case 0x0b: case 0x0c: case 0x0e: case 0x0f:
		break;
	default:                                      /* the shadow compare's raw depths, a format not read */
		return 16;
	}
	memcpy(divisors, d, sizeof(d));
	return port_vk_texture_bytes_on() ? 4 : PORT_VK_FOURS;
}

/* one level's face (a volume's slice) of a texture, as the software path reads
   it, written as bytes at out: each channel's k with its value k over the
   channel's divisor. The column table in port_sampler_decode_bytes also takes a
   swizzled volume read as flat. What neither reader takes is decoded to values
   (port_sampler_decode), and 0 is the answer where one is not such a k over its
   divisor, bit for bit (nothing else to be trusted then) */
static int port_vk_texels_to_bytes(struct port_sampler const *s, DWORD level, DWORD face, size_t texels,
	float const divisors[4], unsigned char *out)
{
	size_t i, values = texels * 4;
	int c, table[4];
	if (port_sampler_decode_bytes(s, level, face, (uint32_t *)(void *)out))
		return 1;
	if (!port_vk_over_made)
	{
		static float const by[4] = {255.0f, 63.0f, 31.0f, 15.0f};
		int t, k;
		for (t = 0; t < 4; t++)
			for (k = 0; k < 256; k++)
				port_vk_over[t][k] = k <= (int)by[t] ? (float)k / by[t] : -1.0f;
		port_vk_over_made = 1;
	}
	for (c = 0; c < 4; c++)
	{
		table[c] = divisors[c] == 255.0f ? 0 : divisors[c] == 63.0f ? 1 : divisors[c] == 31.0f ? 2 :
			divisors[c] == 15.0f ? 3 : -1;
		if (table[c] < 0)
			return 0;
	}
	if (values > port_vk_decoded_room)
	{
		float *more = realloc(port_vk_decoded, values * sizeof(float));
		if (!more)
			return 0;
		port_vk_decoded = more;
		port_vk_decoded_room = values;
	}
	port_sampler_decode(s, level, face, port_vk_decoded);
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
		memcpy(&wanted, &port_vk_over[table[i & 3]][k], 4);
		if (got != wanted)
			return 0;
		out[i] = (unsigned char)k;
	}
	return 1;
}

/* The lighter way: one level's face (a volume's slice) as the bytes nearest to
   its values, k over 255. A signed part, twice a signed byte over 255, is held
   as that byte and 128 more, so that the card's filter meets no jump from 127
   to -128 (vulkan/light_reads.h takes it back). 0 with no memory */
static int port_vk_texels_rounded(struct port_sampler const *s, DWORD level, DWORD face, unsigned char *out)
{
	size_t const values = 4 * (size_t)(level ? s->mips[level].width : s->width) * (level ? s->mips[level].height : s->height);
	size_t i;
	if (values > port_vk_decoded_room)
	{
		float *more = realloc(port_vk_decoded, values * sizeof(float));
		if (!more)
			return 0;
		port_vk_decoded = more;
		port_vk_decoded_room = values;
	}
	port_sampler_decode(s, level, face, port_vk_decoded);
	for (i = 0; i < values; i++)
	{
		int const biased = s->signs & ((i & 3) == 3 ? 1u : 2u << (i & 3));
		float const k = biased ? port_vk_decoded[i] * 127.5f + 128.0f : port_vk_decoded[i] * 255.0f;
		out[i] = (unsigned char)(k > 0.0f ? k < 255.0f ? k + 0.5f : 255.0f : 0.0f);
	}
	return 1;
}

/* One face in the staging buffer. Only fours need an intermediate row
   of texels for each row of the image. Refill it even for a texture at
   the same address, since the game can rewrite it or its palette. */
int port_vulkan_texture_level(struct port_sampler const *s, DWORD level, DWORD face, float const divisors[4],
	int fours, BYTE *out)
{
	static uint32_t *bytes;
	static size_t room;
	DWORD width = level ? s->mips[level].width : s->width, height = level ? s->mips[level].height : s->height;
	size_t texels = (size_t)width * height;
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
		port_texels_fours(bytes, width, height, out);
	return 1;
}
