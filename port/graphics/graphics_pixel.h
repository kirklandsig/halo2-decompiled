/* port/graphics/graphics_pixel.h describes the textures and state of a
   draw and the steps that turn a triangle's numbers into a pixel.
   Start with port_pixel_begin. Follow port_pixel_triangle for the
   triangle's texture levels, then port_pixel_lods_at when the levels
   vary across the triangle. port_pixel_shade computes the color and
   port_pixel_finish applies the alpha test and blending.
   The plan interface runs the same steps with a compiled pixel program.
   port_pixel_counts lists what the drawing code counts.
   port_sampler_decode, port_sampler_decode_bytes and port_sampler_bytes
   unpack whole texture levels for the drawing backend.
   "Both paths" below are the software path, which draws on the processor,
   and the drawing backend, which draws through Vulkan.
   See graphics_pixel.c, graphics_samplers.c, graphics_texel_reads.c,
   graphics_texels.c and graphics_plan.c. */
#ifndef PORT_GRAPHICS_PIXEL_H
#define PORT_GRAPHICS_PIXEL_H

#include "graphics_raster.h"

/* one level of a flat texture as the pixel stage reads it: where it starts
   after level 0's first byte, and its shape (a volume's: its depth in
   slices and the bytes of one) */
#define PORT_SAMPLER_LEVELS 16
#define PORT_PALETTE_ENTRIES 256
struct port_sampler_level
{
	DWORD offset, width, height, pitch, size;
	DWORD depth, slice;
};
/* a stage's texture as the pixel stage reads it: level 0 (of each face,
   for a cube map) and the levels after it (within each face, for a cube
   map: a level starts the same number of bytes after its face's first
   byte in all six). The level table is the last member: a copy up to it
   reads one level. */
struct port_sampler
{
	int on;
	int kind;                    /* how a texel is read (enum port_texel_kind in graphics_plan.h) */
	unsigned signs;              /* the parts of a texel that are signed numbers (port_sampler_signs; a pair's
	                                are in its kind) */
	BYTE const *bits;            /* level 0, at the cached view */
	int cube;                    /* the stage reads a cube map: six faces, face_bytes apart (face_bytes 0: a flat texture
	                                or a volume's first slice read as every face) */
	DWORD face_bytes;
	/* a volume: depth slices of slice bytes (a flat texture read as a volume:
	   one), the third coordinate through address_w (D3DTSS_ADDRESSW) */
	int volume;
	DWORD depth, slice, address_w;
	DWORD format, width, height, pitch, bytes;
	DWORD size;                  /* level 0's bytes (of one face) */
	DWORD levels;                /* levels from the format word, or 1 for depth */
	DWORD physical;              /* level 0's physical address (a render target's image is found by it) */
	int linear;                  /* coordinates in texels (else in fractions of the size) */
	int swizzled;                /* texels in bitmap_get_swizzled_offsets's order */
	DWORD address_u, address_v;  /* D3DTSS_ADDRESSU and V */
	DWORD mag_filter, min_filter;
	DWORD border;                /* D3DTSS_BORDERCOLOR */
	DWORD const *palette;        /* the stage's palette, for the palette format */
	/* a depth texture (PORT_SHADOW_FORMAT) is read through the shadow compare:
	   D3DRS_SHADOWFUNC (the game's 0x204 in shadow_compare_states_begin, 0x200 after it
	   in shadow_compare_states_end) and the reference the read is made at (the stage's
	   third coordinate over q, in depth units) */
	DWORD shadow_function;
	float shadow_reference;
	/* the mip levels: D3DTSS_MIPFILTER (0 level 0 alone, 1 the nearest
	   level, 2 two levels weighed: texture_stage_set_sampler_flags sets 1 or 2, render_filter_depth_of_field
	   0), D3DTSS_MIPMAPLODBIAS and D3DTSS_MAXMIPLEVEL (0 wherever the game's
	   code gives a value; shader_state_apply_samplers passes a material's own); whether
	   the stage reads past level 0 at all (more than one level and a mip
	   filter); and the levels found in the memory (1 for a linear
	   texture) */
	DWORD mip_filter, max_level;
	float lod_bias;
	int mip_reads;
	DWORD mip_levels;
	DWORD spread;                /* limit on reads along the slant under anisotropic minification.
	                                A zero here still allows one read (port_sampler_spread). */
	struct port_sampler_level mips[PORT_SAMPLER_LEVELS];
};

/* Stencil operations beyond zero, keep and replace. Saturating operations stop
   at 0 and 255. Wrapping operations keep the low byte of the result. */
enum
{
	PORT_PIXEL_STENCIL_INCREMENT_SATURATE = 0x1e02,
	PORT_PIXEL_STENCIL_DECREMENT_SATURATE = 0x1e03,
	PORT_PIXEL_STENCIL_INVERT = 0x150a,
	PORT_PIXEL_STENCIL_INCREMENT_WRAP = 0x8507,
	PORT_PIXEL_STENCIL_DECREMENT_WRAP = 0x8508
};

/* Input G of the final combiner supplies alpha. PORT_INPUT_ALPHA
   selects a register's alpha channel instead of its blue channel. */
enum { PORT_INPUT_ALPHA = 0x10, PORT_FINAL_G_SHIFT = 8 };

/* Pixel blend factors and operations in addition to those in graphics_device.h. */
enum
{
	PORT_BLEND_ZERO = 0,
	PORT_BLEND_SRC_COLOR = 0x300,
	PORT_BLEND_INV_SRC_COLOR = 0x301,
	PORT_BLEND_DEST_ALPHA = 0x304,
	PORT_BLEND_INV_DEST_ALPHA = 0x305,
	PORT_BLEND_DEST_COLOR = 0x306,
	PORT_BLEND_INV_DEST_COLOR = 0x307,
	PORT_BLEND_SRC_ALPHA_SAT = 0x308,
	PORT_BLEND_INV_CONSTANT_COLOR = 0x8002,
	PORT_BLEND_OP_MIN = 0x8007,
	PORT_BLEND_OP_MAX = 0x8008,
	PORT_BLEND_OP_SUBTRACT = 0x800a,
	PORT_BLEND_OP_REVERSE_SUBTRACT = 0x800b
};

/* Return 1 for operations that the pixel stage handles without a fallback. */
static inline __attribute__((always_inline)) int port_pixel_blend_known(DWORD operation)
{
	return operation == D3DBLENDOP_ADD || operation == PORT_BLEND_OP_MIN || operation == PORT_BLEND_OP_MAX ||
		operation == PORT_BLEND_OP_SUBTRACT || operation == PORT_BLEND_OP_REVERSE_SUBTRACT;
}

/* The console's texture modes. In the first four a stage uses its own coordinates: they read a flat texture, a volume or a
   cube map, or are the stage's answer themselves. The others go by an earlier stage's texel: PORT_MODE_BUMP moves the place
   in a flat texture by it, and the rest work with dot products. Two give the place in a flat texture, three a direction in a
   cube map or the direction about which the eye is reflected there, and PORT_MODE_DOT is a product alone, without a read. */
enum port_texture_mode
{
	PORT_MODE_FLAT = 1, PORT_MODE_VOLUME, PORT_MODE_CUBE, PORT_MODE_COORDINATES, PORT_MODE_BUMP = 6,
	PORT_MODE_DOT_FLAT = 9, PORT_MODE_DOT_CUBE = 11, PORT_MODE_REFLECTION = 12, PORT_MODE_DOT = 17
};

/* what a draw's pixels go through, taken from the device's state when the
   draw starts */
struct port_pixel_state
{
	int on;                      /* program, blend, alpha test, depth or stencil active */
	int program;                 /* a pixel program is set */
	D3DPIXELSHADERDEF definition;
	DWORD final_constants[2];
	DWORD texture_modes[PORT_TEXTURE_STAGES];   /* enum port_texture_mode, or 0 for a stage that is off or unsupported */
	/* the dot-product modes: how each stage maps the texel it reads to a
	   vector (PSDotMapping), and which earlier stage's texel it reads
	   (PSInputTexture) */
	DWORD dot_mappings[PORT_TEXTURE_STAGES];
	DWORD input_textures[PORT_TEXTURE_STAGES];
	/* a bit for each active stage that reads a texel with alpha kill on
	   (D3DTSS_ALPHAKILL 4). A pixel whose texel there has an alpha of 0
	   is left out. With one such stage, no alpha test and color writes
	   off, port_pixel_begin replaces the kill with an alpha test and
	   clears this mask. */
	unsigned kill;
	struct port_sampler samplers[PORT_TEXTURE_STAGES];
	/* port_pixel_triangle sets each stage's level of detail for the triangle.
	   planes->stages marks the stages whose levels the rasterizer
	   calculates per pixel.
	   Cube maps and dot-product lookups calculate their levels separately. */
	float lods[PORT_TEXTURE_STAGES];
	/* for a cube map, the dot-product reads and several reads along the
	   slant: each stage's four coordinates at the pixel
	   being drawn and their changes across one pixel in x and in y, from
	   the triangle's planes. port_pixel_lods_at sets them. Without planes,
	   point_set is 0. Then cube maps and dot-product reads use level 0, and
	   a flat texture that allows several reads along the slant gets one
	   read at the triangle's level. */
	float point[PORT_TEXTURE_STAGES][3][4];
	int point_set;
	/* fog: D3DRS_FOGENABLE is on and the program reads the fog register,
	   whose alpha is then the vertex program's fog output weighed across
	   the triangle (else 1). Replacing alpha kill clears this flag. */
	int fog;
	int blend;
	DWORD source_factor, destination_factor, operation, blend_color;
	int alpha_test;
	DWORD alpha_function, alpha_reference;
	/* the depth test: 0 off, 1 the window z, 2 w (D3DRS_ZENABLE), its
	   compare function and write, the depth target's words and the depth
	   clip planes (w within them is kept, in the game's 24-bit units) */
	int depth;
	DWORD depth_function;
	int writes_depth;
	BYTE *depth_bits;
	DWORD depth_physical, depth_pitch, depth_width, depth_height;
	float depth_near, depth_far;
	/* the near limit for a pixel's w, just before a positive near plane.
	   With a near plane of 0 or no valid pair, test at 0 and cut at 1. */
	float depth_near_test;
	/* the depth offset with the depth test on z
	   (D3DRS_SOLIDOFFSETENABLE; graphics_pixel.c): each triangle's depth
	   moved by units plus slope times its depth's largest change across a
	   pixel. On w, move each pixel's w by units, which can also come
	   from layer correction. */
	int depth_offset;
	float depth_offset_units, depth_offset_slope;
	/* the stencil test (D3DRS_STENCILENABLE): the compare function, the
	   reference and the mask both sides go through, the mask of the bits
	   written, and the operations when the stencil test fails, when it
	   passes and the depth test fails, and when both pass; on the depth
	   target's low byte (depth_bits and its size above). late means an
	   alpha test or kill is on and either failure operation differs from
	   KEEP. Defer stencil and depth tests until after alpha. */
	int stencil, stencil_late;
	DWORD stencil_function, stencil_reference, stencil_mask, stencil_write_mask;
	DWORD stencil_fail, stencil_depth_fail, stencil_pass;
	/* where the per-pixel counts go: port_pixel_counts, or a drawing
	   thread's own (graphics_bands.c adds them up after the draw) */
	struct port_pixel_counts *counts;
};
/* Gather a draw's state from the device's render states, textures and pixel
   program. Return 1 when its pixels need the pixel stage, else 0. The call
   adds to the counts and logs what the pixel stage does not read. */
int port_pixel_begin(struct port_pixel_state *state);

/* Texture sources in texture_stage_set_engine_source that need several shader shapes. */
enum
{
	PORT_LEVEL_SHADOW_DEPTH = 13,
	PORT_LEVEL_INTERFACE_PICTURE = 16
};

/* The font and some interface pictures use four bits per channel in linear rows. */
enum { PORT_DEVICE_ARGB4444_LINEAR = 0x1d };

/* Representative textures used to prepare pixel programs before a draw (graphics_level_tables.c). */
void port_level_header_swizzled(DWORD format, int type, int levels, DWORD *header, DWORD *size);
void port_level_bind_texture(struct D3DBaseTexture *headers, DWORD stage, DWORD format, DWORD size);

/* Resolve the level's depth comparison before taking the backend lock. The check draws. */
void port_pixel_layers_prepare(void);
/* Gather the state as port_pixel_begin does, without counting or logging the draw. */
int port_pixel_begin_ahead(struct port_pixel_state *state);
/* Whether the depth clip control leaves out a pixel outside the depth range.
   It is 0 when 0x10 (the clamp) is set without bit 0. With the depth test on
   z the triangles are then not cut at the range. On w, given valid
   planes, port_pixel_begin raises the far limit to 3.0e38. */
#define port_depth_culled() ((D3D__RenderState[D3DRS_DEPTHCLIPCONTROL] & 0x11) != 0x10)
/* one level of a sampler's texture (one face of a cube map or one slice of a volume) as
   the pixel stage reads its texels: four floats a texel (red, green, blue,
   alpha), the level's width a row, rows from the top (the drawing
   backend's copy of it) */
void port_sampler_decode(struct port_sampler const *sampler, DWORD level, DWORD face, float *out);
/* Decodes one face of a level into one word per texel, with red in the
   low byte. Divide each byte by its channel's divisor for this format
   to get the value port_sampler_decode gives. The caller knows the
   divisors. Returns 1 on success or 0 if it refuses the read.
   port_sampler_kind_of returns the kind used to read a format. */
int port_sampler_decode_bytes(struct port_sampler const *sampler, DWORD level, DWORD face, uint32_t *out);
int port_sampler_kind_of(DWORD format);
/* port_sampler_bytes writes the four channel bytes of each texel in
   red, green, blue, alpha order. The caller supplies the image's four
   divisors. Returns 1 on success. It returns 0 and writes nothing if
   the divisors do not match the format or it refuses the read.
   port_texels_fours groups each texel with its right, lower and lower
   right neighbors, wrapping at the last column and row. */
int port_sampler_bytes(struct port_sampler const *sampler, DWORD level, DWORD face, float const divisors[4], BYTE *out);
void port_texels_fours(uint32_t const *texels, DWORD width, DWORD height, BYTE *out);
/* Calculate each stage's texture level for the triangle. Return 1 if
   any level exceeds 0.25. dtdx and dtdy give the changes in texture
   coordinates across and down one pixel. Each stage applies its bias
   and level limits.
   Zero selects magnification. Cube maps and dot-product reads also
   get zero here because their levels are calculated at each pixel.
   A positive value selects minification. Without linear mip filtering,
   0.25 means level 0 alone. Mip filter 1 selects the nearest level
   and gives a whole number for later levels. Mip filter 2 gives the
   position between levels. Both paths use these results unless they
   calculate the level at each pixel. */
int port_pixel_lods(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
	float lods[PORT_TEXTURE_STAGES]);
/* the same, kept in the state for the triangle's pixels */
int port_pixel_triangle(struct port_pixel_state *state, float const dtdx[4][4], float const dtdy[4][4]);

/* Return 1 for the modes that read a flat texture: at the stage's coordinates, at these moved, or at two dot products.
   port_plan_texture_begin prepares their flat levels on its fast path. */
static inline __attribute__((always_inline)) int port_pixel_mode_reads_flat(DWORD mode)
{
	return mode == PORT_MODE_FLAT || mode == PORT_MODE_BUMP || mode == PORT_MODE_DOT_FLAT;
}

/* Return 1 for the modes that read a cube map: along the stage's coordinates, along three dot products or along the eye's
   reflection about these. */
static inline __attribute__((always_inline)) int port_pixel_mode_reads_cube(DWORD mode)
{
	return mode == PORT_MODE_CUBE || mode == PORT_MODE_DOT_CUBE || mode == PORT_MODE_REFLECTION;
}

/* Return 1 for modes whose level of detail comes from the lookup itself (port_lookup_lod): from the direction in a cube map
   or from the dot products. The other modes take the level of the stage's own coordinates. So does PORT_MODE_BUMP, although
   its place moves at each pixel. */
static inline __attribute__((always_inline)) int port_pixel_mode_uses_lookup_lod(DWORD mode)
{
	return port_pixel_mode_reads_cube(mode) || mode == PORT_MODE_DOT_FLAT;
}

/* Return 1 if a dot product with this mapping (PSDotMapping) takes a texel's alpha too, and 0 if it takes its color alone. */
static inline __attribute__((always_inline)) int port_dot_mapping_takes_alpha(DWORD mapping)
{
	return mapping >= 4;
}

/* Return 1 if the mode calls for a texel. Mode 0 disables the stage. */
static inline __attribute__((always_inline)) int port_pixel_mode_reads(DWORD mode)
{
	return mode == PORT_MODE_FLAT || mode == PORT_MODE_VOLUME || mode == PORT_MODE_BUMP ||
		port_pixel_mode_uses_lookup_lod(mode);
}

/* Does this stage discard the pixel when the texel's alpha rounds to zero?
   The draw and the center-pixel report both start from this test. */
static inline __attribute__((always_inline)) int port_pixel_stage_kills(struct port_pixel_state const *state, DWORD stage)
{
	return D3D__TextureState[stage][D3DTSS_ALPHAKILL] == 4 && state->samplers[stage].on &&
		port_pixel_mode_reads(state->texture_modes[stage]);
}

/* Returns 1 if a general combiner stage reads the fog register (3) in
   its color or alpha inputs, or if the final combiner reads it.
   port_pixel_begin checks that fog is on and counts these draws.
   The game enables fog at startup in render_device.cpp and sets no fog
   table mode, range or density. The vertex program supplies the fog
   factor. The pixel stage interpolates it across the triangle and
   clamps it to 0 through 1 for the fog register's alpha. */
static inline __attribute__((always_inline)) int port_pixel_reads_fog(D3DPIXELSHADERDEF const *definition)
{
	DWORD count = definition->PSCombinerCount & 0xff, i, shift;
	for (i = 0; i < count && i < 8; i++)
		for (shift = 0; shift < 32; shift += 8)
			if (((definition->PSRGBInputs[i] >> shift) & 15) == 3 ||
				((definition->PSAlphaInputs[i] >> shift) & 15) == 3)
				return 1;
	for (shift = 0; shift < 32; shift += 8)
		if (((definition->PSFinalCombinerInputsABCD >> shift) & 15) == 3 ||
			(shift && ((definition->PSFinalCombinerInputsEFG >> shift) & 15) == 3))
			return 1;
	return 0;
}

/* Return the stages whose coordinates the reads of cube maps and at dot
   products need at the pixel. READS has the stages that read a texture.
   Both have a bit for each stage. A cube map needs its own stage, a flat
   texture at two dot products stages 1 and 2, and a cube map at three dot
   products or along the eye's reflection stages 1 to 3. */
static inline __attribute__((always_inline)) DWORD port_pixel_lookup_needs(DWORD const modes[PORT_TEXTURE_STAGES],
	DWORD reads)
{
	DWORD needs = 0, stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		if (!(reads & (1u << stage)))
			continue;
		switch (modes[stage])
		{
		case PORT_MODE_CUBE: needs |= 1u << stage; break;
		case PORT_MODE_DOT_FLAT: needs |= 6u; break;
		case PORT_MODE_DOT_CUBE: case PORT_MODE_REFLECTION: needs |= 14u; break;
		default: break;
		}
	}
	return needs;
}
/* ---- the level of detail per pixel ----

   For a triangle weighed through 1/w (port_triangle_perspective), texture coordinate changes can vary
   across the triangle. Software and the exact shaders work out the level of detail per pixel from
   the same planes for the stages that need it. Lighter shaders can let the card choose the level.
   Use the 1/w plane (port_triangle_depth_plane's five) and the u/w and v/w planes, three numbers each (at the
   first corner, the change across one pixel in x and in y), both in the rasterizer's arithmetic. At a pixel, q
   = 1/w and p = u/w from their planes (summed as the depth is), then w = 1 / q, once for all stages, u = p * w,
   and u's change across the pixel is (p's change - u * q's change) * w, in x and in y; the same for v. The
   stage's texel scale, level bias and levels then give the level of detail as for a triangle, through
   port_log2.

   The planes hold all four coordinates of each stage needed. A triangle has them too for several reads along
   the slant, a cube map or a dot-product read, whatever its w. A cube map's or dot-product read's level of
   detail is worked out at the pixel (graphics_lod.h; in port_pixel_shade, where the vectors of the dot
   products are known). When the corners' w are not all above 0 and depth is not tested on w, the planes
   are the coordinates' own (one over w taken as 1). */
struct port_lod_planes
{
	float q[5];                                   /* the plane of 1/w: at the first corner, across x, across y,
	                                                 then that corner's x and y (port_triangle_depth_plane) */
	float p[PORT_TEXTURE_STAGES][4][3];           /* each coordinate over w: at the first corner, across x, across y */
	DWORD stages;                                 /* a bit per stage whose level port_pixel_lods_at calculates */
	DWORD needs;                                  /* a bit per stage whose coordinates a cube map or dot-product
	                                                 read needs at the pixel (port_pixel_lookup_needs),
	                                                 or that takes several reads along the slant */
};
/* Return the largest whole number no greater than x without calling
   floorf. A finite float of magnitude 2^23 or more is already whole.
   Return it, infinity and NaN unchanged. Two comparisons cover these
   cases without requiring math.h.
   For smaller finite values, truncate exactly and subtract 1 if
   truncation raises the value. Return x itself if it is whole, so
   -0 stays -0.
   Unlike floorf, this function leaves a signaling NaN unquieted.
   A caller that passes it on unchanged sees the signaling bit.
   Every caller in port/graphics first computes with the result or
   converts it. */
static inline float port_floorf(float x)
{
	float f;
	if (!(x < 8388608.0f && x > -8388608.0f))
		return x;
	f = (float)(long)x;
	if (f == x)
		return x;
	return f > x ? f - 1.0f : f;
}
/* Fill in the eight numbers that determine a stage's level of detail.
   The PORT_LOD_ names in graphics_shader_internal.h are their indices.
   The first two convert u and v to texels. They are the width and height,
   or both 1 for a linear texture. Next come the level bias (0 if the
   stage is off), the last level number and the first allowed level number.
   The last three numbers are switches, each 1 or 0. The first says
   whether the stage reads mip levels. The second says whether it does
   so with a first allowed level above 0, which forces minification.
   The third says whether the mip filter blends two levels.
   The backend passes the same eight numbers to its shader. */
void port_stage_lod_numbers(struct port_sampler const *sampler, float numbers[8]);
/* a stage's level of detail from rho (the squared length in level 0
   texels, usually the larger change across or down a pixel, sometimes
   shorter with anisotropic filtering), half its base 2 logarithm and
   the stage's eight numbers */
float port_stage_lod(float rho, float half_log, float const numbers[8]);
/* Approximate the base 2 logarithm for positive normal floats using the
   exact shader's single-precision steps (exponent from the bits, the rest
   from a polynomial, with no division). Exact for a normal power of two. */
float port_log2(float x);
/* These are the coefficients of P(x), starting with the constant term.
   The shader uses the same single-precision bits.
   With x equal to the mantissa minus 1, x * P(x) approximates log2(1 + x)
   from x = 0 to x = 1. The coefficients minimize the largest error over
   that interval subject to P(1) = 1. This keeps the logarithm from
   jumping as its input crosses a power of two. */
#define PORT_LOG2_P0 1.44266641f
#define PORT_LOG2_P1 -0.720554233f
#define PORT_LOG2_P2 0.47332418f
#define PORT_LOG2_P3 -0.325140178f
#define PORT_LOG2_P4 0.193029657f
#define PORT_LOG2_P5 -0.0785349682f
#define PORT_LOG2_P6 0.0152091086f
/* Calculate the levels of detail at the pixel in COLUMN and ROW.
   Update LODS only for stages in planes->stages. Leave the other levels
   unchanged.
   For each stage in planes->needs, store the pixel's coordinates and
   their changes across and down one pixel in state->point. Cube maps,
   dot products and multiple reads along the slant use these values.
   Set state->point_set to 1 if planes->needs is nonzero, else 0. */
void port_pixel_lods_at(struct port_pixel_state *state, struct port_lod_planes const *planes, float column,
	float row, float lods[PORT_TEXTURE_STAGES]);
/* a pixel's color (red, green, blue, alpha) from its colors, texture
   coordinates and fog factor: the textures and the pixel program.
   0 on alpha kill, with out untouched */
int port_pixel_shade(struct port_pixel_state const *state, float const diffuse[4], float const specular[4],
	float const texture[4][4], float fog, float out[4]);
/* port_pixel_fog_word returns the fog color word a draw reads on this thread:
   the word the thread holds, or the render state's when it holds none.
   port_pixel_fog_hold makes the thread hold WORD when HELD is 1, and hold none
   when HELD is 0. port_pixel_fog_holding returns 1 and gives the held word, or
   returns 0 when the thread holds none.
   A queued draw keeps the word as it stood when the draw was queued. Each
   thread that draws it holds that word, so the draw reads the color it would
   have read drawn at once. */
void port_pixel_fog_hold(int held, DWORD word);
int port_pixel_fog_holding(DWORD *word);
DWORD port_pixel_fog_word(void);
/* Alpha kill discards a pixel when the stage's alpha is at least
   -PORT_ALPHA_KILLED and less than PORT_ALPHA_KILLED. The threshold
   is half a step of a byte. */
#define PORT_ALPHA_KILLED (0.5f / 255.0f)
/* port_pixel_push_words writes the four numbers by which each stage of
   PORT_MODE_BUMP moves its lookup, taken from the device, as the bits of
   floats (graphics_pixel.c, "the water"). Both paths use them.
   port_pixel_push_hold makes this thread use WORDS in place of the device's
   numbers, for a queued draw. NULL goes back to the device's. It keeps the
   pointer, not a copy. port_pixel_push_holding returns the held pointer, or
   NULL when the thread holds none. */
void port_pixel_push_words(DWORD words[PORT_TEXTURE_STAGES][4]);
void port_pixel_push_hold(DWORD const (*words)[4]);
DWORD const (*port_pixel_push_holding(void))[4];
/* Run the alpha test, then blend COLOR with the target's word DESTINATION if
   blending is on. Return 0 if the test fails: the pixel is not written and
   COLOR stays as it was. Otherwise return 1 with the result in COLOR. */
int port_pixel_finish(struct port_pixel_state const *state, float color[4], DWORD destination);
/* port_pixel_plan_begin builds a compiled pixel program for one draw
   from its state (graphics_plan.c). Both begin functions return NULL
   if plans are off, the draw needs the ordinary pixel path or the
   selected plan is busy. In that case use the ordinary pixel path.
   Otherwise call port_pixel_plan_band for each drawing band, up to
   PORT_RASTER_BANDS (graphics_stages.h). Call port_pixel_plan_end
   after the draw to release the plan.
   The plan runs the same steps as port_pixel_shade, port_pixel_lods_at
   and port_pixel_finish. Only wide spans handle alpha kill in a plan.
   When state->kill is nonzero, use port_pixel_shade for individual pixels.
   HALO2_PORT_PIXEL_PLAN selects the mode.
   port_pixel_plan_mode returns 0 for no plans, 1 for plans and 2 for plans
   checked against the ordinary path. port_pixel_plan_checking returns 1 for
   a plan that is checked. port_pixel_plan_bytes counts one checked pixel's
   packed bytes for BAND. SAME is 1 if both ways of packing agree.
   port_pixel_rounds_nearest returns 1 if the host rounds a channel's
   byte to the nearest integer with ties to even. */
struct port_pixel_plan;
int port_pixel_plan_mode(void);
struct port_pixel_plan *port_pixel_plan_begin(struct port_pixel_state const *state);
/* Builds a plan for a queued draw. Selects slot WHICH modulo the pool
   size. The same rules for returning NULL apply as for port_pixel_plan_begin. */
struct port_pixel_plan *port_pixel_plan_begin_at(struct port_pixel_state const *state, unsigned which);
void port_pixel_plan_band(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state);
void port_pixel_plan_end(struct port_pixel_plan *plan);
int port_pixel_plan_checking(struct port_pixel_plan const *plan);
void port_pixel_plan_shade(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state,
	float const diffuse[4], float const specular[4], float const texture[4][4], float fog, float out[4]);
void port_pixel_plan_lods_at(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state,
	struct port_lod_planes const *planes, float column, float row, float lods[PORT_TEXTURE_STAGES]);
int port_pixel_plan_finish(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state,
	float color[4], DWORD destination);
void port_pixel_plan_bytes(unsigned band, int same);
int port_pixel_rounds_nearest(void);
/* port_pixel_plan_spans returns 1 if the plan shades a row's pixels
   in groups called spans. port_pixel_span_mode reports whether
   HALO2_PORT_PIXEL_SPAN enables spans.
   port_pixel_plan_span_pixel reads one pixel's textures and saves its
   inputs in the given lane. port_pixel_plan_span_shade shades the span
   together and writes each color to out in lane order.
   The caller must provide room for PORT_RASTER_SPAN colors even for
   a short span. Unused lanes repeat the first pixel. PORT_RASTER_SPAN
   equals PORT_SPAN in graphics_plan.h. */
#define PORT_RASTER_SPAN 4
int port_pixel_span_mode(void);
int port_pixel_plan_spans(struct port_pixel_plan const *plan);
void port_pixel_plan_span_pixel(struct port_pixel_plan *plan, unsigned band, unsigned lane,
	struct port_pixel_state const *state, float const diffuse[4], float const specular[4], float const texture[4][4],
	float fog);
void port_pixel_plan_span_shade(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state const *state, float out[][4]);
/* Set out the triangle's planes for port_pixel_plan_lods_at.
   The plain rasterizer does this once per triangle in each band.
   port_wide_alone does it for each group of pixels with planes. */
void port_pixel_plan_lods_triangle(struct port_pixel_plan *plan, unsigned band, struct port_lod_planes const *planes);
/* with the alpha test on, how close the color's alpha, as the byte the
   test compares, is to its reference: PORT_CLOSE_ALPHA within one step,
   PORT_CLOSE_ALPHA_FOUR within four, else 0 */
unsigned port_pixel_alpha_close(struct port_pixel_state const *state, float const color[4]);
/* the depth test of a pixel at a depth (24 bits) against the depth
   target's word there: 1 when it passes */
int port_pixel_depth_passes(struct port_pixel_state const *state, DWORD depth, DWORD word);
/* the stencil test against the depth target's word there (its low byte):
   1 when it passes */
int port_pixel_stencil_passes(struct port_pixel_state const *state, DWORD word);
/* the word after a stencil operation (D3DRS_STENCILFAIL, ZFAIL or PASS's
   value) on its low byte, the bits the write mask covers alone */
DWORD port_pixel_stencil_word(struct port_pixel_state const *state, DWORD operation, DWORD word);
/* every member an unsigned long (graphics_bands.c adds the bands' counts
   up member by member) */
struct port_pixel_counts
{
	unsigned long shaded;               /* pixels through a pixel program */
	unsigned long blended;              /* pixels blended */
	unsigned long alpha_tested_out;     /* pixels the alpha test kept out */
	unsigned long culled;               /* triangles the cull mode dropped */
	unsigned long formats_unknown;      /* stages with a texture of a format the stage does not read */
	unsigned long volume_as_cube;       /* stages that use the first slice of a volume
	                                       texture for every face of a cube map */
	unsigned long texture_modes_unknown;/* stages in a texture mode the stage does not run */
	unsigned long software_for_backend; /* draws the drawing backend handed to this path */
	unsigned long depth_tested_out;     /* pixels the depth test kept out */
	unsigned long depth_clipped;        /* pixels outside the depth clip planes */
	unsigned long near_cut;             /* triangles the near plane cut (the depth test on w) */
	unsigned long stencil_draws;        /* draws with the stencil test on */
	unsigned long stencil_tested_out;   /* pixels the stencil test kept out */
	unsigned long perspective;          /* triangles whose colors and texture coordinates were weighed through 1/w */
	unsigned long cube_lookups;         /* pixels read from a cube map */
	unsigned long dot_lookups;          /* attempted dot-product texture lookups, even with the sampler off */
	unsigned long fog_reads;            /* draws with fog on whose pixel program reads the fog register */
	unsigned long fog_unwritten;        /* vertices whose program wrote no fog output (the factor read as 1) */
	/* The plain rasterizer counts these two for the triangles it processes.
	   With counts off, band setup can skip triangles that cover no pixels.
	   The wide rasterizer does extra work to count them with a frame file
	   unless HALO2_PORT_RASTER_COUNTS=0, with HALO2_PORT_RASTER_COUNTS=1
	   or with HALO2_PORT_PIXEL_WIDE=check. */
	unsigned long past_level0;          /* triangles with a stage's triangle level of detail above 0.25 */
	unsigned long lod_per_pixel;        /* triangles whose level of detail is worked out at each pixel (in memory) */
	unsigned long lod_biases_unknown;   /* stages with NaN or |bias| >= 16 (read as 0) */
	unsigned long mip_weighed;          /* reads from two levels weighed (the linear mip filter). The software path
	                                       reads and counts none in the stretches of a row whose colors it leaves as
	                                       they are. Counting past_level0 disables the dark_end shortcut except
	                                       with HALO2_PORT_PIXEL_WIDE=check. */
	/* cube map and dot-product reads under the minifying filter (in
	   memory), and those with a level of detail above 0.25. Linear mip
	   filtering can also read level 1 at smaller positive values and at
	   0.25. A read whose level cannot matter (no level but the first read,
	   one filter near and far) is in neither, on any path */
	unsigned long lookups_minified, lookups_past_level0;
	unsigned long cube_faces_flat;      /* stages reading a cube map as flat or as a volume (its first face) */
	/* stages with a flat texture where a cube map is read (as
	   every face), with a volume where a flat texture is read (its first
	   slice), with a flat texture or cube map where a volume is read (as
	   one slice; a cube map's first face); reads from a volume */
	unsigned long flat_as_cube, volume_as_flat, flat_as_volume;
	unsigned long volume_lookups;
	unsigned long guard_cut;            /* triangles cut at the guard lines (a corner far outside the window) */
	/* stages set up with a depth texture, and the reads
	   through the shadow compare */
	unsigned long shadow_stages, shadow_lookups;
	/* triangles cut at the depth range on z (port_clip_depth_range) */
	unsigned long depth_range_cut;
	/* with no depth test or with the depth range cut on z, the triangles cut at the
	   eye's plane (port_clip_eye: a corner below PORT_EYE_NEAR) and
	   those left out with a corner of no finite place; the triangles with
	   a corner at or behind the eye (w at or below 0) in the draws on z
	   without the cut at the depth range. These bypass the eye cut too. */
	unsigned long eye_cut, eye_placeless, behind_eye_z;
};
extern struct port_pixel_counts port_pixel_counts;
/* what the pixel stage does not read yet, by its number (the
   stages a texture mode, 0 to 31, or a texture's format code, 0
   to 255, was counted for), for the frame notes; the draw's own thread
   sets the pixel state, so these are not shared with the drawing
   threads */
struct port_pixel_unread
{
	unsigned long modes[32];
	unsigned long formats[256];
};
extern struct port_pixel_unread port_pixel_unread;
/* the depth surface the game makes itself, 0x2e: texture_pack_format gives it for depth surfaces,
   and render_targets_initialize makes entry 9 so (render_target_create_permanent(9, 512, 512, 1, true): 512 x
   512, a linear surface of four bytes a pixel). The level's light passes draw a shadow map into it (render mode
   10, surface_select_with_viewport's target 9: g_render_shadow_map_color_surface, format 0x12, over the same
   memory as the color target, entry 9 as the depth target, the depth cleared to 1.0) and read it back as a
   texture under D3DRS_SHADOWFUNC (render mode 11, shadow_compare_states_begin). The device takes its word as
   0x2a's: the depth in the top 24 bits, the stencil in the low 8 */
#define PORT_SHADOW_FORMAT 0x2e
/* a shadow function no game value takes: the texel read gives the texel's depth
   itself, a whole number, in all four parts, with no compare (the drawing
   backend's image of a depth texture: its shaders compare each texel
   themselves) */
#define PORT_SHADOW_RAW 0x10000u
/* At most four reads along the longer side for a flat, non-depth texture
   with anisotropic minification. D3DTSS_MAXANISOTROPY limits the count.
   HALO2_PORT_PIXEL_SPREAD=0 restricts it to one. */
#define PORT_SPREAD_READS 4
static inline DWORD port_sampler_spread(struct port_sampler const *s)
{
	return s->spread > 1 ? s->spread : 1;
}

#endif
