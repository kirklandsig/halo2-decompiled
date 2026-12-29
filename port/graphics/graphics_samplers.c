/* port/graphics/graphics_samplers.c builds a sampler for each of a draw's four
   texture stages that reads a texture. Each struct port_sampler combines the texture's format, size
   and levels with the stage's settings. The software path uses it to read
   texels in graphics_texel_reads.c.

   Start with port_sampler_setup. It selects how port_sampler_setup_by finds
   the levels. port_level_chain_of caches their layout. port_sampler_setup_mips
   copies the cached levels when they fit or finds them one at a time.

   The anisotropic filter section gives the settings and tables for taking
   several texture samples along a slant. Names with "spread" refer to these
   samples. Start with port_pixel_spreads to see which stages can take them.

   What the game's code shows:
   - The loading text (text_draw_characters through interface_quad_set_material) sets its font
     on stage 0: the 256 x 256 bitmap font_render_cache_initialize makes (bitmap format 9,
     flags 0x810: linear), which g_texture_hardware_format_table makes device format 0x1d, 16 bits
     a pixel (g_bitmap_bits_per_pixel_table). font_render_cache_add_character writes each glyph into it through
     the lock, row after row at the pitch the lock gives. It clears the border
     around the glyph except in the bitmap's last row and column. It uses
     0x0fff words: a transparent white, so the top four bits are
     the alpha and the other three groups of four the colour.
   - A linear texture's coordinates are in texels and a swizzled one's in
     fractions of its size: text_draw_characters sets the texture coordinate
     scales to 1 when the bitmap's flags have 0x10 (linear)
     and to one over the width and height when not. interface_quad_set_material
     copies the scales from material +0x40 and +0x44 to the program's register 85.
   - A swizzled texture's texels are in the order bitmap_get_swizzled_offsets gives: the
     column's bits on the even bits of the offset, the row's on the odd
     ones, as far as the shorter side's bits go, then the longer side's
     remaining bits above them.
   - The stage states the game sets (interface_quad_set_material): the address modes
     1 (wrap) or 3 (clamp), the filters 1 (point) or 2 (linear).
   - A cube map's header has bit 2 of the format word set
     (texture_cache_bitmap_build_texture: 0xd for bitmap type 2); the
     game makes its own cube maps with texture_build_cubemap and locks a face
     and a level. In the whole game a few draws have a
     cube map on a stage whose mode reads a flat texture, with a program
     that takes the stage's texel: read as the first face (a choice,
     port_sampler_face_count).
   - The mip levels: texture_cache_bitmap_build_texture gives a map's
     texture one level more than bitmap_get_mipmap_count's number, over
     the map's pixel data, where the levels follow one another with
     nothing between (bitmap_locate_pixel finds a level's pixel by adding up
     the levels before it, halving the width and height separately down to
     one texel each, or four texels each for a compressed bitmap).
     texture_stage_set_sampler_flags sets the mip filter with the other two (1 point or 2
     linear), render_filter_depth_of_field and most of fullscreen_passes.cpp's draws set it to 0
     (no levels), and the level bias and the largest level are 0 wherever the
     code gives a value (shader_state_apply_samplers passes a material's own).

   What each format code's channels hold, and a cube map's faces, follow the public,
   open-source descriptions of the graphics unit and the public texture
   specifications, said here in the port's own words; every value above agrees with
   them. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_settings.h"
#include "graphics_plan.h"
#include "graphics_shader.h"   /* flat, cube and volume image kinds */

struct port_pixel_counts port_pixel_counts;
struct port_pixel_unread port_pixel_unread;

/* ---- texture formats ----

   port_texel_kind gives how a device format's texels are read, or
   PORT_TEXEL_NONE for a format the pixel stage does not read. Where a line
   has two codes, the first is the swizzled format and the second the linear
   one (port_format_linear). */

static enum port_texel_kind port_texel_kind(DWORD format)
{
	switch (format)
	{
	case 0x06: case 0x12: return PORT_TEXEL_ARGB8888;
	case 0x07: case 0x1e: return PORT_TEXEL_XRGB8888;
	case 0x04: case 0x1d: return PORT_TEXEL_ARGB4444;
	case 0x02: case 0x10: return PORT_TEXEL_ARGB1555;
	case 0x03: case 0x1c: return PORT_TEXEL_XRGB1555;
	case 0x05: case 0x11: return PORT_TEXEL_RGB565;
	case 0x00: case 0x13: return PORT_TEXEL_Y8;
	case 0x01: case 0x1b: return PORT_TEXEL_AY8;
	case 0x19: case 0x1f: return PORT_TEXEL_A8;
	case 0x1a: case 0x20: return PORT_TEXEL_A8Y8;
	case 0x0b: return PORT_TEXEL_P8;
	case PORT_SHADOW_FORMAT: return PORT_TEXEL_DEPTH24;
	case 0x28: case 0x17: return PORT_TEXEL_PAIR;
	case 0x0c: return PORT_TEXEL_DXT1;
	case 0x0e: return PORT_TEXEL_DXT3;
	case 0x0f: return PORT_TEXEL_DXT5;
	}
	return PORT_TEXEL_NONE;
}

/* how a format is read, for a sampler made by hand (a test's) */
int port_sampler_kind_of(DWORD format)
{
	return port_texel_kind(format);
}

/* Returns which parts of a texel are signed numbers: bit 0 the alpha, bit 1
   the red, bit 2 the green, bit 3 the blue. They are the top four bits of
   SIGN (D3DTSS_COLORSIGN). A depth texture gives 0. A pair (PORT_TEXEL_PAIR,
   two bytes a texel) does not come here, as its kind holds its signs.

   Public tests on the
   console's hardware, for each kind of format the game has, the compressed
   ones too: each bit changes its own part alone, after the format is
   decoded and before the filter; and a part the format does not hold (an
   alpha that is always 1, the white of an alpha alone) is the byte 255 and
   so read as -1 over 127.5. A depth stays as it is (not tested there, and
   the game sets no sign for one). A map's material asks for it: the water's
   sets the sign for its ripples, which are a pair, and draws a few times
   under it with a compressed texture in their place while the level is new */
static unsigned port_sampler_signs(int kind, DWORD sign)
{
	return kind == PORT_TEXEL_DEPTH24 ? 0 : sign >> 28;
}

/* Bytes between the starts of two cube faces. The device aligns each
   level to 128 bytes (graphics_formats.c). For a cube map in the game's
   map data (texture_cache_bitmap_build_texture), the levels are packed
   together and only the whole face is rounded up to 128 bytes, as in
   the public descriptions of the graphics unit. */
static DWORD port_face_bytes(struct D3DPixelContainer const *texture)
{
	struct port_level level;
	DWORD const levels = port_container_levels(texture->Format);
	DWORD bytes = 0, i;
	if (port_resource_lookup(texture))
		return port_container_level(texture, 1, 0, &level) ? level.offset : 0;
	for (i = 0; i < levels; i++)
		if (port_container_level(texture, 0, i, &level))
			bytes += level.size;
	return (bytes + 127u) & ~127u;
}

/* ---- cached texture layouts ----

   Finding a level walks all the levels before it (port_container_level
   in graphics_formats.c). To avoid repeating that walk at every draw,
   the device caches layouts for textures with no size word.

   The key is the format word, whether the device made the texture and
   whether the stage reads a cube map. The texture's address matters only
   when checking that the levels fit in video memory. If the cached layout
   extends past the end, port_sampler_setup_mips checks each level in turn.

   HALO2_PORT_PIXEL_LEVELS defaults to 1. Set it to 0 to work out the layout
   at every draw, or to check to compare both samplers byte for byte and
   report the counts on the error output. */
struct port_level_chain
{
	DWORD format;                 /* the header's format word */
	int key;                      /* 0 empty; else 1 with 2 for a cube map read, 4 for a texture the device made */
	DWORD face_bytes;             /* port_face_bytes, for a cube map read as one */
	DWORD mip_levels;
	unsigned long long reach;     /* the bytes from the texture's place to the furthest end of a level after level 0 */
	struct port_level first;      /* level 0 */
	struct port_sampler_level mips[PORT_SAMPLER_LEVELS];   /* from level 1 (level 0's are the sampler's own) */
};

#define PORT_LEVEL_CHAINS 128
#define PORT_LEVEL_MISMATCH_LIMIT 20
#define PORT_LEVEL_REPORT_INTERVAL (1ul << 20)
static struct port_level_chain port_level_chains[PORT_LEVEL_CHAINS];
static int port_level_chain_mode = -1;
/* the check's: samplers compared, and those that differed */
static unsigned long port_level_chain_checked, port_level_chain_different;

static __attribute__((noinline)) int port_level_chain_read(void)
{
	port_level_chain_mode = port_graphics_check_mode(getenv("HALO2_PORT_PIXEL_LEVELS"));
	return port_level_chain_mode;
}

/* What port_next_mip needs to find where a texture's next level starts.
   The device aligns levels separately. Map data packs them end to end,
   including every slice of a volume before the next level. PACKED_OFFSET is
   where the next packed level starts, in bytes from the start of level 0. */
struct port_mip_layout
{
	int device_created, volume, separate_faces;
	DWORD face_bytes, first_offset, packed_offset;
};

/* Fills the next level, advances the packed offset and returns 1.
   Returns 0 if the previous level is already one texel, the next level
   is missing or empty, or it would extend past the end of a cube face. */
static inline __attribute__((always_inline)) int port_next_mip(struct port_mip_layout *layout,
	struct D3DPixelContainer const *texture, DWORD i, struct port_sampler_level const *previous,
	struct port_sampler_level *mip)
{
	struct port_level next;
	DWORD offset;
	if (previous->width == 1 && previous->height == 1 && previous->depth <= 1)
		return 0;
	if (!port_container_level(texture, 0, i, &next) || !next.width || !next.height)
		return 0;
	offset = layout->device_created ? next.offset - layout->first_offset : layout->packed_offset;
	if (layout->separate_faces && (unsigned long long)offset + next.size > layout->face_bytes)
		return 0;
	layout->packed_offset += next.size;
	mip->offset = offset;
	mip->width = next.width;
	mip->height = next.height;
	mip->pitch = next.pitch;
	mip->size = next.size;
	mip->depth = layout->volume ? next.depth : 1;
	mip->slice = next.slice;
	return 1;
}

/* Return the cached level layout for a texture with no size word.
   Build it on a cache miss. Return NULL if level 0 is missing or empty.
   The cache key records a cube lookup even if all six directions repeat a single face.
   Only the device's thread calls this function. A later lookup that uses
   the same cache slot can replace the layout. */
static struct port_level_chain const *port_level_chain_of(struct D3DPixelContainer const *texture, int cube,
	int device_created, int volume_texture, DWORD faces)
{
	int key = 1 | (cube ? 2 : 0) | (device_created ? 4 : 0);
	DWORD format = texture->Format;
	DWORD hash = (format ^ (DWORD)key << 4) * 0x9e3779b1u;
	struct port_level_chain *c = &port_level_chains[(hash >> 16) % PORT_LEVEL_CHAINS];
	DWORD levels = (format >> 16) & 0xf, i;
	if (c->key == key && c->format == format)
		return c;
	c->key = 0;
	if (!port_container_level(texture, 0, 0, &c->first) || !c->first.width || !c->first.height)
		return NULL;
	c->format = format;
	c->face_bytes = faces > 1 ? port_face_bytes(texture) : 0;
	c->mip_levels = 1;
	c->reach = 0;
	memset(c->mips, 0, sizeof(c->mips));
	c->mips[0].width = c->first.width;
	c->mips[0].height = c->first.height;
	c->mips[0].depth = volume_texture ? c->first.depth : 1;
	/* Cache the furthest byte needed so a draw can check all levels at once. */
	struct port_mip_layout layout = { device_created, volume_texture, faces > 1,
			c->face_bytes, c->first.offset, c->first.size };
	for (i = 1; i < levels && i < PORT_SAMPLER_LEVELS; i++)
	{
		struct port_sampler_level *mip = &c->mips[i];
		unsigned long long end;
		if (!port_next_mip(&layout, texture, i, &c->mips[i - 1], mip))
			break;
		end = c->first.offset + (unsigned long long)(faces - 1) * c->face_bytes + mip->offset + mip->size;
		if (end > c->reach)
			c->reach = end;
		c->mip_levels = i + 1;
	}
	c->key = key;
	return c;
}

/* ---- the anisotropic filter ----

   This part has the filter's settings, its tables and the stages it serves.
   "Spread" in a name means the several reads that a pixel takes along the
   slant. port_spread_of (graphics_pixel.c) works out their count, level and
   step, and port_sample_flat (graphics_texel_reads.c) takes them for one pixel.

   A pixel that sees a texture at a slant covers a long, narrow strip of
   its texels. The linear filter goes by the longer side alone: it takes a
   level so small that the strip is one texel long, and what lies across it
   is blurred away. A material's stage can ask for more (shader_state_apply_samplers
   passes its record's numbers on): the filter 3 with a largest count of
   reads, 4 in every map. (No stage record of any map has a filter value of
   4.) The device then reads several times along the longer side, at the
   level the shorter one asks for, and takes the mean.

   How many and where follows the public description of anisotropic
   filtering. With A and B the texels a pixel's step across and its step
   down go, the longer and the shorter of the two:
     - reads: longer over shorter, rounded up, the largest count at most;
       one where the longer is no more than a texel;
     - the level: that of the shorter, or of the longer over the largest
       count where that is more, by the stage's rule (port_stage_lod);
     - the places: along the longer step, read I of N at I / (N + 1) less a
       half of it (I from 1).
   What the console's own unit does beyond that is not described anywhere
   public; the numbers here are the port's choice where that says nothing.

   The mean is the first read plus the others' differences from it over the
   count, so reads of one colour give that colour's own bits. Every way
   here takes the same steps: one pixel (port_spread_of: port_pixel_shade
   and the plan's reads), and four or eight side by side (PORT_W(lods),
   PORT_W(spread)). port/speed/host/several_reads_test.c holds them against the
   rule in double. HALO2_PORT_PIXEL_SPREAD=0: one read (for a comparison). */
#define PORT_FILTER_SPREAD 3

/* For N reads, port_spread_at[I - 1][N] is read I's offset from the
   pixel centre in units of the longer step. port_spread_over[N] is 1/N. */
float const __attribute__((aligned(32))) port_spread_at[PORT_SPREAD_READS][8] = {
	{ 0.0f, 0.0f, -1.0f / 6.0f, -0.25f, -0.3f, 0.0f, 0.0f, 0.0f },
	{ 0.0f, 0.0f, 1.0f / 6.0f, 0.0f, -0.1f, 0.0f, 0.0f, 0.0f },
	{ 0.0f, 0.0f, 0.0f, 0.25f, 0.1f, 0.0f, 0.0f, 0.0f },
	{ 0.0f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.0f, 0.0f }
};
float const __attribute__((aligned(32))) port_spread_over[8] = {
	1.0f, 1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f, 1.0f, 1.0f
};

static int port_pixel_spread_value = -1;

/* whether eight pixels' several reads of a flat stage are taken together:
   the level and its filters worked out once, for they are the same in each
   read, and the sums kept in the texels' larger scale (port_wide8_flat_spread).
   HALO2_PORT_PIXEL_SPREAD_TOGETHER: unset or 1, so; 0, a read at a time.
   The bits are the same */
static int port_pixel_together_value = -1;

int port_pixel_spread_together(void)
{
	if (port_pixel_together_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_SPREAD_TOGETHER");
		port_pixel_together_value = !(asked && strcmp(asked, "0") == 0);
	}
	return port_pixel_together_value;
}

static void port_sampler_spread_set(struct port_sampler *s, DWORD most)
{
	if (port_pixel_spread_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_SPREAD");
		port_pixel_spread_value = !(asked && strcmp(asked, "0") == 0);
	}
	if (s->kind != PORT_TEXEL_DEPTH24 && port_pixel_spread_value)
		s->spread = most < PORT_SPREAD_READS ? most : PORT_SPREAD_READS;
}

/* the stages (a bit each) whose pixels may take several reads: flat
   textures at their own coordinates. Their level, count and step are
   worked out at the pixel unless the rasterizer can settle them for the band (graphics_raster.c) */
unsigned port_pixel_spreads(struct port_pixel_state const *state)
{
	unsigned stage, spreads = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &state->samplers[stage];
		if (state->texture_modes[stage] == PORT_MODE_FLAT && s->on && !s->cube && !s->volume && port_sampler_spread(s) > 1)
			spreads |= 1u << stage;
	}
	return spreads;
}

/* ---- a stage's sampler, built from its texture and states ---- */

/* 1 while a state is gathered ahead of its draw (port_pixel_begin_ahead).
   That state may never be drawn, so port_pixel_note writes nothing. */
int port_pixel_ahead;

void port_pixel_note(char const *message)
{
	if (!port_pixel_ahead)
		port_graphics_note(message);
}

/* The first level and the layout shared by the remaining levels.
   FACES counts distinct images, so a cube read can have just one. */
struct port_sampler_layout
{
	struct port_level first;
	struct port_level_chain const *chain;
	DWORD faces;
	int volume_texture, device_created;
};

/* Fills the sampler's mip level table with the available levels that fit in the table and video memory,
   stopping at one texel or the end of a face.
   A linear texture has one level. Device textures use the device's offsets (graphics_formats.c).
   The game's map data packs levels together. Each level has the same offset within each face. */
static void port_sampler_setup_mips(struct port_sampler *s, struct D3DPixelContainer const *texture,
	struct port_sampler_layout const *layout)
{
	struct port_level const *level = &layout->first;
	struct port_level_chain const *chain = layout->chain;
	s->mips[0].width = level->width;
	s->mips[0].height = level->height;
	s->mips[0].pitch = level->pitch;
	s->mips[0].size = level->size;
	s->mips[0].depth = s->depth;
	s->mips[0].slice = level->slice;
	s->mip_levels = 1;
	if (chain && texture->Data + chain->reach <= PORT_VIDEO_PHYSICAL_END)
	{
		if (chain->mip_levels > 1)
			memcpy(&s->mips[1], &chain->mips[1], (chain->mip_levels - 1) * sizeof(s->mips[0]));
		s->mip_levels = chain->mip_levels;
	}
	else if (!texture->Size)
	{
		struct port_mip_layout next = { layout->device_created, layout->volume_texture, layout->faces > 1,
			s->face_bytes, level->offset, level->size };
		DWORD i;
		for (i = 1; i < s->levels && i < PORT_SAMPLER_LEVELS; i++)
		{
			struct port_sampler_level mip;
			if (!port_next_mip(&next, texture, i, &s->mips[i - 1], &mip))
				break;
			if ((unsigned long long)texture->Data + level->offset + (unsigned long long)(layout->faces - 1) * s->face_bytes +
				mip.offset + mip.size > PORT_VIDEO_PHYSICAL_END)
				break;
			s->mips[i] = mip;
			s->mip_levels = i + 1;
		}
	}
}

#define PORT_LOD_BIAS_LIMIT 16.0f   /* exclusive magnitude */

/* Sets up the sampler's address modes and filters from the stage's texture state.
   Replaces an invalid level bias with zero and counts it unless counted is zero for the comparison run. */
static void port_sampler_setup_filters(struct port_sampler *s, DWORD stage, unsigned long counted)
{
	s->address_u = D3D__TextureState[stage][D3DTSS_ADDRESSU];
	s->address_v = D3D__TextureState[stage][D3DTSS_ADDRESSV];
	/* the map data gives 3 (the anisotropic filter) with an anisotropy of 4:
	   each of its reads is the linear one's, and how many a pixel takes at most
	   goes with the sampler (the part headed "the anisotropic filter") */
	s->mag_filter = D3D__TextureState[stage][D3DTSS_MAGFILTER];
	if (s->mag_filter > D3DTEXF_LINEAR)
		s->mag_filter = D3DTEXF_LINEAR;
	s->min_filter = D3D__TextureState[stage][D3DTSS_MINFILTER];
	if (s->min_filter > D3DTEXF_LINEAR)
	{
		if (s->min_filter == PORT_FILTER_SPREAD)
			port_sampler_spread_set(s, D3D__TextureState[stage][D3DTSS_MAXANISOTROPY]);
		s->min_filter = D3DTEXF_LINEAR;
	}
	s->border = D3D__TextureState[stage][D3DTSS_BORDERCOLOR];
	s->mip_filter = D3D__TextureState[stage][D3DTSS_MIPFILTER];
	s->max_level = D3D__TextureState[stage][D3DTSS_MAXMIPLEVEL];
	/* the level bias: a float's bits in the state's word, as the public
	   description of that state gives it (0 is 0 either way) */
	memcpy(&s->lod_bias, &D3D__TextureState[stage][D3DTSS_MIPMAPLODBIAS], sizeof(float));
	if (!(fabsf(s->lod_bias) < PORT_LOD_BIAS_LIMIT))
	{
		s->lod_bias = 0.0f;
		port_pixel_counts.lod_biases_unknown += counted;
	}
}

/* Count mismatches between the texture and the kind the stage reads.
   Return six for separate cube faces and one for every other read.

   The game sometimes reads a cube map as a flat texture. Its code leaves
   the result open. The port uses the first face at each level.
   Likewise, a flat read of a volume uses each level's first slice.
   A cube read repeats the flat image or first slice on all six faces.
   A volume read treats a flat image or first cube face as one slice.
   Depth textures use the shadow compare under texture mode 2
   (PORT_MODE_VOLUME). */
static DWORD port_sampler_face_count(struct D3DPixelContainer const *texture, DWORD format,
	int read_kind, int volume_texture, unsigned long counted)
{
	int const cube_map = (texture->Format & PORT_FORMAT_CUBEMAP) != 0;
	if (read_kind != PORT_IMAGE_CUBE && cube_map)
		port_pixel_counts.cube_faces_flat += counted;
	if (read_kind == PORT_IMAGE_FLAT && volume_texture)
		port_pixel_counts.volume_as_flat += counted;
	if (read_kind == PORT_IMAGE_VOLUME && !volume_texture && format != PORT_SHADOW_FORMAT)
		port_pixel_counts.flat_as_volume += counted;
	if (read_kind != PORT_IMAGE_CUBE)
		return 1;
	if (cube_map && !volume_texture)
		return 6;
	if (volume_texture)
		port_pixel_counts.volume_as_cube += counted;
	else
		port_pixel_counts.flat_as_cube += counted;
	return 1;
}

/* how the texture's texels lie and what they hold, from its header, its first LEVEL
   and the stage's states */
static void port_sampler_setup_format(struct port_sampler *s, DWORD stage, struct D3DPixelContainer const *texture,
	struct port_level const *level, unsigned long counted)
{
	DWORD const format = s->format;
	/* a pair's parts are signed where the stage's colour sign says so (one
	   device format serves the game's bitmap formats 22 and 23,
	   port_format_table) */
	if (s->kind == PORT_TEXEL_PAIR)
		s->kind += (int)(D3D__TextureState[stage][D3DTSS_COLORSIGN] >> 28);
	else
		s->signs = port_sampler_signs(s->kind, D3D__TextureState[stage][D3DTSS_COLORSIGN]);
	s->width = level->width;
	s->height = level->height;
	s->pitch = level->pitch;
	s->bytes = (DWORD)port_format_bits(format) / 8;
	s->size = level->size;
	s->levels = (texture->Format >> 16) & 0xf;
	s->linear = port_format_linear(format);
	/* a depth texture: linear where its header has a size word, as the
	   shadow map's does, entry 9 of the game's render targets
	   (render_target_create sets it for a linear surface alone; texture_pack_format
	   gives the format to both kinds); its coordinates are then in texels
	   (the light's vertex constants scale them by the map's 512,
	   shadow_map_fit_window). One level, and the shadow function the stage reads
	   it under */
	if (s->kind == PORT_TEXEL_DEPTH24)
	{
		s->linear = texture->Size != 0;
		s->levels = 1;
		s->shadow_function = D3D__RenderState[D3DRS_SHADOWFUNC];
		port_pixel_counts.shadow_stages += counted;
	}
	s->swizzled = !s->linear && s->kind < PORT_TEXEL_DXT1;
	if (s->kind == PORT_TEXEL_P8)
	{
		struct D3DPalette const *palette = port_graphics.palettes[stage];
		if (palette && palette->Data >= PORT_PHYSICAL_START &&
			(unsigned long long)palette->Data + PORT_PALETTE_ENTRIES * sizeof(D3DCOLOR) <= PORT_VIDEO_PHYSICAL_END)
			s->palette = (DWORD const *)port_video_pointer(palette->Data);
	}
}

/* Find level 0 and return 1 if it has pixels. Only flat and cube reads
   of textures without a size word can use a cached chain. A volume read
   may need to reduce level 0 to one slice. */
static inline __attribute__((always_inline)) int port_sampler_find_layout(struct port_sampler_layout *layout,
	struct D3DPixelContainer const *texture, int read_kind, int mode)
{
	layout->chain = NULL;
	layout->device_created = 0;
	if (!texture->Size)
	{
		layout->device_created = port_resource_lookup(texture) != NULL;
		if (mode > 0 && read_kind != PORT_IMAGE_VOLUME)
			layout->chain = port_level_chain_of(texture, read_kind == PORT_IMAGE_CUBE, layout->device_created,
				layout->volume_texture, layout->faces);
	}
	if (layout->chain)
	{
		layout->first = layout->chain->first;
		return 1;
	}
	return port_container_level(texture, 0, 0, &layout->first) && layout->first.width && layout->first.height;
}

/* Set the slice and face sizes for the requested read. Return 0 if a
   separate cube face is too small for level 0. */
static inline __attribute__((always_inline)) int port_sampler_setup_read(struct port_sampler *s,
	struct port_sampler_layout *layout, struct D3DPixelContainer const *texture, DWORD stage, int read_kind)
{
	struct port_level *level = &layout->first;
	/* Even a flat read needs the whole swizzled volume because the slices interleave. */
	s->depth = layout->volume_texture ? level->depth : 1;
	s->slice = level->slice;
	/* Mode 2 reads a depth texture as a flat shadow map (port_sample_shadow). */
	if (read_kind == PORT_IMAGE_VOLUME && s->kind != PORT_TEXEL_DEPTH24)
	{
		s->volume = 1;
		s->address_w = D3D__TextureState[stage][D3DTSS_ADDRESSW];
		if (!layout->volume_texture)
			level->size = level->slice;
	}
	if (read_kind == PORT_IMAGE_CUBE)
	{
		s->cube = 1;
		if (layout->faces == 1)
			return 1;   /* A zero stride repeats the first face. */
		s->face_bytes = layout->chain ? layout->chain->face_bytes : port_face_bytes(texture);
		return s->face_bytes >= level->size;
	}
	return 1;
}

/* Return 1 if level 0 of every face fits in the game's or the device's
   physical memory. Both use the cached view (graphics_core.h).
   Compute the end in 64 bits so it cannot wrap. */
static inline __attribute__((always_inline)) int port_sampler_fits(struct port_sampler_layout const *layout,
	DWORD data, DWORD face_bytes)
{
	return data >= PORT_PHYSICAL_START && (unsigned long long)data + layout->first.offset +
		(unsigned long long)(layout->faces - 1) * face_bytes + layout->first.size <= PORT_VIDEO_PHYSICAL_END;
}

/* Builds the stage's sampler from its texture, levels, address modes and filters.
   READ_KIND selects a flat, cube or volume lookup. The texture header
   can describe a different shape. The sampler's kind describes its texels.

   MODE selects how to find the levels. 0 works them out directly. 1 allows
   a cached layout for flat and cube reads of textures without a size word.
   The comparison run uses -1 to work them out directly without adding to
   the counts. The drawing threads update the same counts during the check,
   so restoring the old counts afterward would lose their updates. */
static void port_sampler_setup_by(DWORD stage, struct port_sampler *s, int read_kind, int mode)
{
	struct D3DPixelContainer const *texture = (struct D3DPixelContainer const *)port_graphics.textures[stage];
	struct port_sampler_layout layout;
	DWORD format;
	unsigned long counted = mode >= 0;
	memset(s, 0, sizeof(*s));
	if (!texture || !texture->Data)
		return;
	format = (texture->Format >> 8) & 0xff;
	s->kind = port_texel_kind(format);
	if (s->kind == PORT_TEXEL_NONE)
	{
		port_pixel_counts.formats_unknown += counted;
		port_pixel_unread.formats[format] += counted;
		port_pixel_note("graphics: a texture format the pixel stage does not read yet: counted, read as 0");
		return;
	}
	/* Bits 4 to 7 give the number of dimensions, three for a volume
	   (graphics_resources.c and the game's bitmaps of type 1). */
	layout.volume_texture = ((texture->Format >> 4) & 0xf) == 3;
	layout.faces = port_sampler_face_count(texture, format, read_kind, layout.volume_texture, counted);
	if (!port_sampler_find_layout(&layout, texture, read_kind, mode) ||
		!port_sampler_setup_read(s, &layout, texture, stage, read_kind) ||
		!port_sampler_fits(&layout, texture->Data, s->face_bytes))
		return;
	/* a texture the device draws into as well (a render target the game
	   reads back as a texture): with the drawing backend on, its image
	   holds the pixels; the backend reads that image as it is, and the
	   software path brings it to the memory first (graphics_target_draw.c) */
	s->physical = texture->Data + layout.first.offset;
	s->bits = (BYTE const *)port_video_pointer(s->physical);
	s->format = format;
	port_sampler_setup_format(s, stage, texture, &layout.first, counted);
	port_sampler_setup_mips(s, texture, &layout);
	port_sampler_setup_filters(s, stage, counted);
	s->mip_reads = s->mip_levels > 1 && s->mip_filter != D3DTEXF_NONE;
	s->on = 1;
}

/* Builds a stage's sampler for a flat, cube or volume read (READ_KIND).
   The sampler's ON stays 0 when the stage has no texture it can read.
   The mode here is HALO2_PORT_PIXEL_LEVELS: 0 works the levels out at every
   draw, 1 uses the cached layouts, and 2 (check) uses them, then builds the
   sampler again without them and compares the two. */
void port_sampler_setup(DWORD stage, struct port_sampler *s, int read_kind)
{
	int mode = port_level_chain_mode < 0 ? port_level_chain_read() : port_level_chain_mode;
	port_sampler_setup_by(stage, s, read_kind, mode != 0);
	if (mode == 2)
	{
		/* the check: the sampler worked out without the chain as well */
		static struct port_sampler plain;
		port_sampler_setup_by(stage, &plain, read_kind, -1);
		port_level_chain_checked++;
		if (memcmp(&plain, s, sizeof(plain)) != 0 && ++port_level_chain_different <= PORT_LEVEL_MISMATCH_LIMIT)
			fprintf(stderr, "pixel levels check: stage %lu: the levels from the shape's chain differ\n",
				(unsigned long)stage);
		/* Report at powers of two and at regular intervals thereafter. */
		if (!(port_level_chain_checked & (port_level_chain_checked - 1)) ||
			port_level_chain_checked % PORT_LEVEL_REPORT_INTERVAL == 0)
			fprintf(stderr, "pixel levels check: %lu samplers compared, %lu different\n", port_level_chain_checked,
				port_level_chain_different);
	}
}

/* the counts of the texture kinds read as another kind and of the volume
   reads, for the tests: flat as a cube map, a volume as flat, flat as a
   volume, pixels read from a volume, a volume as a cube map, the stages
   set up with a depth texture and the pixels read through the shadow compare */
void port_pixel_kind_counts(unsigned long counts[7])
{
	counts[0] = port_pixel_counts.flat_as_cube;
	counts[1] = port_pixel_counts.volume_as_flat;
	counts[2] = port_pixel_counts.flat_as_volume;
	counts[3] = port_pixel_counts.volume_lookups;
	counts[4] = port_pixel_counts.volume_as_cube;
	counts[5] = port_pixel_counts.shadow_stages;
	counts[6] = port_pixel_counts.shadow_lookups;
}

/* Counts triangles with a calculated triangle level of detail above 0.25 on any stage, for the tests.
   Both paths count them when port_raster_counts is on. */
unsigned long port_pixel_past_level0_count(void)
{
	return port_pixel_counts.past_level0;
}
