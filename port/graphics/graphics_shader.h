/* port/graphics/graphics_shader.h declares the backend's shaders (graphics_shader_*.c) and the numbers that the shaders
   and the backend must agree on: a depth word as a fraction, a triangle in the corners' buffer, the uniform block.

   Start with struct port_shader_key, a draw's shape. port_shader_fragment writes the draw's fragment shader from it.

   There are two ways to draw. The exact shaders repeat the software path's arithmetic. The lighter ones, for small
   graphics chips, leave the interpolation, the blend and most of the filtering to the card (graphics_shader_light.c). */
#ifndef PORT_GRAPHICS_SHADER_H
#define PORT_GRAPHICS_SHADER_H

#include "graphics_pixel.h"

/* ---- quotients that are the same number on every card ---- */

/* An equal-depth test can miss a pixel unless shaders, clears and copies agree bit for bit.
   The card may round a division by up to 2.5 units in the last place, so the exact shaders
   convert a 24-bit depth word to a fraction without dividing.

   Let p = word * PORT_DEPTH_STEP. A floating-point depth buffer takes p exactly.
   A 24-bit buffer takes p + p * PORT_DEPTH_REST, the nearest float to word / 16777215.
   The processor can use division directly for the latter (port_vulkan_depth_fraction).

   host/fraction_test.c checks both conversions for every word. */
#define PORT_DEPTH_STEP 0x1p-24f
#define PORT_DEPTH_REST 0x1.000002p-24f
/* The backend sets these four properties before building the first shader.
   on is 1 for a floating-point depth buffer. */
void port_shader_depth_float(int on);
/* on is 1 when a shader with the depth on w tells the card that it never writes a depth nearer than the corners'
   (port_vk_nearest in vulkan/corners.h). It is 1 unless this is called. */
void port_shader_nearest_told(int on);
/* exact is 1 when the device is known to round division to the nearest float.
   On other devices the exact shaders normally correct rounding in port_inverse
   and port_root where possible. The lighter shaders use the same rule for
   port_inverse when converting depth. */
void port_shader_divider(int exact);
/* few is 1 when the device cannot pass all 96 components from the vertex to the fragment shader.
   The vertex shader then passes the index of the triangle record's first vector in place of the
   record's flat rows (graphics_shader_vertex.c). */
void port_shader_set_few_outputs(int few);
/* Each pair of floats lets port_over_constant compute k divided by a constant without division.
   Multiplying k by the first float gives an exact result. Adding k times the second gives the
   nearest float to the quotient.
   For 255, 63, 31, 15 and 65535, k is any integer from 0 through the divisor.
   For 127, k runs from -128 through 128. For 32767, it runs from -32768 through 32768.
   For 127.5, k runs from -127.5 through 127.5 in steps of 0.5.
   host/fraction_test.c checks every value in these ranges. */
#define PORT_OVER_255 0x1.0p-8f, 0x1.010102p-16f
#define PORT_OVER_63 0x1.04p-6f, 0x1.041042p-18f
#define PORT_OVER_31 0x1.08p-5f, 0x1.08421p-15f
#define PORT_OVER_15 0x1.1p-4f, 0x1.111112p-12f
#define PORT_OVER_127 0x1.0p-7f, 0x1.020408p-14f
#define PORT_OVER_127_5 0x1.0p-7f, 0x1.010102p-15f
#define PORT_OVER_65535 0x1.0p-16f, 0x1.0001p-32f
#define PORT_OVER_32767 0x1.0p-15f, 0x1.0002p-30f

/* ---- a draw's shape ---- */

/* the divisors of an image of fours' channels, red first, by the kind in PORT_FIXED_DIVISORS */
extern unsigned char const port_four_divisors[4][4];
/* A draw's pixel stage by its shape alone; its constants and references go into the uniform block. The first part is the
   draw's own state (port_shader_key_of); the backend adds what hangs on the card and on the textures' images
   (vulkan/shaders.h) */
struct port_shader_key
{
	int program;                 /* 0: no pixel program, the vertex color alone */
	int fog;                     /* the fog register's alpha is the fog factor weighed across the triangle */
	int depth;                   /* the depth the shader writes: 2 on w, 1 on z (port_triangle_z_plane), 0 none */
	DWORD alpha_function;        /* the alpha test's compare function, 0x200 to 0x206; 0 where every pixel passes */
	DWORD modes[PORT_TEXTURE_STAGES];            /* the stages' texture modes */
	DWORD reads;                 /* a bit for each stage with a texture to read */
	DWORD dot_mappings[PORT_TEXTURE_STAGES];     /* for the dot-product modes: how a texel is made a vector, */
	DWORD input_textures[PORT_TEXTURE_STAGES];   /* and the earlier stage whose texel it is */
	/* the pixel program's words */
	DWORD combiners;
	DWORD stage_rgb_in[8], stage_rgb_out[8], stage_alpha_in[8], stage_alpha_out[8];
	DWORD final_abcd, final_efg;
	/* the shadow function of each stage that reads a depth texture through the shadow compare, under mode 1 or 2: 0x201
	   to 0x207, or 0x200 for every other value (no texel passes); 0 for the other stages */
	DWORD shadow_functions[PORT_TEXTURE_STAGES];
	/* 1: the shader blends the pixel with the target's itself, in the software path's steps (port_pixel_finish), with
	   the game's factors and operation. It reads the target's pixel as an input attachment (binding 6), in the order
	   the pixels are drawn. 0: the host device's blend unit, or no blend */
	int blend;
	DWORD blend_source, blend_destination, blend_operation;
	/* the early depth test: the draw's depth compare function (0x201 to 0x204 or 0x206), 0 for no such test. The shader
	   reads the stored depth word at its pixel as an input attachment (binding 7) and leaves the pixel out, before its
	   weighing and its texture reads, where it is sure to fail (PORT_DEPTH_READ_MARGIN). The host device's own test
	   would fail it too, so no pixel changes. (Where the backend asks for it: port_vk_depth_read_of) */
	DWORD depth_read;
	/* When set, broadcast the row containing the triangle's buffer offset from the first lane.
	   All lanes then share the corner reads. This requires a subgroup of pixels from one triangle
	   (llvmpipe with Vulkan 1.1 and HALO2_PORT_VULKAN_FIRST_LANE enabled). */
	DWORD first_lane;
	/* 1: the draw goes through a stipple pattern with a hole in it (port_stipple_rows), and the shader leaves out the
	   pixels whose bit is 0 */
	DWORD stipple;
	/* The PORT_FIXED_ bits give each stage's filters, address modes, image kind
	   and level settings. The shader uses these constants so the device's compiler
	   can drop the paths the draw does not take. An unread stage has zero here.
	   With HALO2_PORT_VULKAN_FIXED_STATE=0, the exact shader takes these settings
	   from the uniform block. The maximum number of reads along the slant
	   stays in the key as PORT_FIXED_SPREAD. */
	DWORD fixed[PORT_TEXTURE_STAGES];
	/* One bit per stage with alpha kill still to do after port_pixel_begin_kill. Discard the pixel
	   if that stage's texel alpha lies in [-PORT_ALPHA_KILLED, PORT_ALPHA_KILLED). */
	DWORD kill;
	/* the color sign (port_sampler_signs) of the stages that read an image the game has drawn into (the water's
	   ripples), four bits each: the shader takes those parts as signed numbers. A texture's own image has them so
	   already */
	DWORD signs;
	/* PORT_LIGHT_VERSION selects the lighter shader (graphics_shader_light.c).
	   When the draw and the buffer use different encodings, depth names the one to write:
	   1 converts reciprocal w to a fraction, 2 converts a fraction to reciprocal w (port_vulkan_depth_over).
	   Otherwise depth is 0 and the card tests the interpolated value directly.
	   fixed gives the stage's image kind when the card samples it. When the shader reads the texels
	   itself, fixed holds PORT_FIXED_SET and the other sampling settings.
	   blend, depth_read and first_lane are 0. */
	int light;
	/* 1: the draw's blue goes to the image of the depth buffer's stencil bytes, which has one channel (the first:
	   vulkan/stencil_bytes.h) */
	int stencils;
};
/* the shape's part that the pixel state gives, all the rest 0 */
void port_shader_key_of(struct port_pixel_state const *state, struct port_shader_key *key);

/* ---- the bits of a stage's fixed ---- */

/* These numbers identify the kind of texture a stage reads. The software path
   and the exact shaders use them too. In the lighter shader, when PORT_FIXED_SET
   is clear, two bits starting at PORT_FIXED_LIGHT_KIND give the image kind.
   This includes shadow maps, whose comparisons the shader filters itself.
   When PORT_FIXED_SET is set, those two bits do not give the image kind. */
enum { PORT_IMAGE_FLAT, PORT_IMAGE_CUBE, PORT_IMAGE_VOLUME };
#define PORT_FIXED_LIGHT_KIND 29
#define PORT_LIGHT_KIND_OF(fixed) ((int)((fixed) >> PORT_FIXED_LIGHT_KIND & 3u))
#define PORT_FIXED_SET 1u             /* the stage's numbers below are the key's */
#define PORT_FIXED_MAG_LINEAR 2u
#define PORT_FIXED_MIN_LINEAR 4u
#define PORT_FIXED_TEXELS 8u          /* coordinates in texels */
#define PORT_FIXED_BYTES 0x10u        /* an image of bytes: its texels are four bytes each, not four floats */
#define PORT_FIXED_POWERS 0x20u       /* level 0's sizes are powers of two: remainders by the low bits */
#define PORT_FIXED_MIP_LINEAR 0x40u
#define PORT_FIXED_MIP_READS 0x80u    /* the stage can read levels beyond level 0 */
#define PORT_FIXED_HELD 0x100u        /* max_level excludes level 0 and forces the minifying filter */
#define PORT_FIXED_NO_BIAS 0x200u     /* level bias is zero or has no effect */
#define PORT_FIXED_ONE_LEVEL 0x400u   /* one level alone: no other is read */
#define PORT_FIXED_FOURS 0x800u       /* an image of fours: each texel holds its own bytes and its three neighbors' */
#define PORT_FIXED_ADDRESS_U 12       /* the address modes, four bits each from here (1 wrap, 2 mirror, 4 border, 3 clamp) */
#define PORT_FIXED_ADDRESS_V 16
#define PORT_FIXED_ADDRESS_W 20
#define PORT_FIXED_DIVISORS 24        /* an image of fours' divisors, two bits (port_four_divisors) */
/* an open shape: how its levels of detail are read is the draw's, from the uniform block, and the bits for it are 0. It
   draws as each of the shapes that settle them does (vulkan/pipelines.h, port_vk_open_shape) */
#define PORT_FIXED_LEVELS_OPEN 0x4000000u
/* the most reads along the slant, less one, two bits (port_sampler_spread). It is the material's own, so a shape that
   settles nothing else has it too */
#define PORT_FIXED_SPREAD 27
#define PORT_FIXED_SPREAD_OF(fixed) (((fixed) >> PORT_FIXED_SPREAD & 3u) + 1u)
#define PORT_FIXED_LEVELS (PORT_FIXED_MIP_LINEAR | PORT_FIXED_MIP_READS | PORT_FIXED_HELD | PORT_FIXED_NO_BIAS | \
	PORT_FIXED_ONE_LEVEL)
/* the steps by which the early depth test holds back: a stored word read back may lie 1 from its own value, where the
   host device makes its fraction by a product with one over the largest word (every 24-bit value tried) */
#define PORT_DEPTH_READ_MARGIN 2

/* ---- a triangle in the corners' buffer ----

   In the exact path, vulkan/corners.h writes three corners followed by a record shared by the triangle.
   Each triangle starts at a multiple of PORT_PIXEL_TRIANGLE_FLOATS, so the vertex index locates it.
   The vertex shader passes on one corner and either the record or the index of its first vector.
   The fragment shader reads all three corners to interpolate their values. */
#define PORT_PIXEL_CORNER_FLOATS 32
#define PORT_PIXEL_CORNER_W 3           /* (its place is 0 to 3) */
#define PORT_PIXEL_CORNER_COLOR 4
#define PORT_PIXEL_CORNER_SPECULAR 8
#define PORT_PIXEL_CORNER_TEXTURE 12    /* four coordinates on each of the four stages */
#define PORT_PIXEL_CORNER_FOG 28
#define PORT_PIXEL_CORNER_OVER_W 29     /* one over its w, in a triangle weighed through 1/w */
#define PORT_PIXEL_CORNER_X 30          /* window x and y, in rasterizer steps for perspective interpolation */
#define PORT_PIXEL_CORNER_Y 31          /* and in pixels otherwise (vulkan/corners.h) */
/* The triangle record, shared by all three corners. The places count floats from its start. A number before a colon
   is how many floats a part has. A part without one is a single float. */
#define PORT_PIXEL_RECORD (3 * PORT_PIXEL_CORNER_FLOATS)
#define PORT_PIXEL_RECORD_FLOATS 64
#define PORT_PIXEL_TRIANGLE_FLOATS (PORT_PIXEL_RECORD + PORT_PIXEL_RECORD_FLOATS)
#define PORT_PIXEL_RECORD_LODS 0        /* 4: each stage's level of detail. A negative value requests a calculation
                                           at the pixel. Cube maps and dot-product lookups store 0 and
                                           calculate the level at the pixel too. */
#define PORT_PIXEL_RECORD_PLANE 4       /* 5: its depth plane or its plane of 1/w (port_triangle_depth_plane) */
#define PORT_PIXEL_RECORD_FIRST 9       /* offset of the triangle's first corner from the ring part's start, in floats */
#define PORT_PIXEL_RECORD_THROUGH_W 10  /* 1 where it is weighed through 1/w, else 0 */
#define PORT_PIXEL_RECORD_OVER_AREA 11  /* one over what its weighing divides by: through 1/w its area in steps, with the
                                           area's sign; else its planes' denominator (graphics_planes.c) */
#define PORT_PIXEL_RECORD_LOD_PLANES 12 /* 48: the plane of each coordinate over w on each stage (port_lod_planes's p) */
#define PORT_PIXEL_RECORD_Z_PLANE 60    /* 3: with the depth on z, the window z at its first corner, the depth offset in it,
                                           and the change across a pixel in x and in y (port_triangle_z_plane) */

/* ---- the uniform block ----

   Vectors of four floats, which the backend fills for each draw (port_vk_pixel_uniforms) and the shaders read by these
   numbers. A number before a colon is how many vectors a part has. */
enum
{
	PORT_U_C0 = 0,           /* 8: each combiner stage's first constant */
	PORT_U_C1 = 8,           /* 8: its second */
	PORT_U_FINAL = 16,       /* 2: the final combiner's two */
	PORT_U_FOG = 18,         /* the fog color, alpha 1 */
	PORT_U_BLEND = 19,       /* the blend color (port_word_color's parts) */
	PORT_U_TESTS = 20,       /* the alpha test's reference (a byte), the depth clip planes, the depth offset on w */
	PORT_U_DEPTH = 21,       /* each stage's volume depth at level 0, a part a stage (1 for others) */
	PORT_U_ADDRESS_W = 22,   /* each stage's third address mode (D3DTSS_ADDRESSW), a part a stage */
	PORT_U_LOD = 23,         /* 2 a stage: its eight numbers for the level of detail (port_stage_lod_numbers) */
	/* The lighter path reuses these slots for stages sampled by the card (port_vk_light_numbers).
	   PLACE holds the multipliers that normalize u and v, one vector per axis, one component per stage.
	   SCALE holds two vectors per stage, the channel multipliers followed by the channel offsets. */
	PORT_U_LIGHT_PLACE = PORT_U_DEPTH,
	PORT_U_LIGHT_SCALE = PORT_U_LOD,
	PORT_U_TEXEL = 31,       /* 3 a stage: level 0's width and height and the two address modes; the magnifying and
	                            minifying filters (1 linear), 1 for coordinates in texels (a linear texture), 1 for
	                            an image of bytes; the border color */
	PORT_U_PUSH = 43,        /* 1 a stage: its four numbers under texture mode 6 (D3DTSS_BUMPENVMAT00, 01, 10, 11) */
	/* Each channel divisor has a reciprocal in two parts (port_shader_store_reciprocals).
	   Render targets use 255 for every divisor. Blue always shares red's divisor. */
	PORT_U_OVER = 47,        /* first parts in RGBA order, one vector per stage */
	PORT_U_OVER_REST = 51,   /* second parts in RGA order, four stages packed into three vectors */
	PORT_U_VECTORS = 54,
	/* after them, in the block of a shape with a stipple pattern alone: 8 vectors of whole numbers, the pattern's
	   32 rows, a bit a column, the lowest the first column's (port_stipple_rows) */
	PORT_U_STIPPLE = 54,
	PORT_U_STIPPLE_VECTORS = 8
};
/* Writes the stage's reciprocals in two parts at PORT_U_OVER and PORT_U_OVER_REST.
   Blue shares red's second part. Unknown divisors use 15. u is the start of the whole block. */
void port_shader_store_reciprocals(int stage, float const divisors[4], float *u);

/* The key's light for a lighter shape, also in the saved shapes: raise it when the layout of a corner changes. */
#define PORT_LIGHT_VERSION 2

/* The exact path has one vertex shader. For a lighter shape, port_light_layout
   lists the fragment input at each successive vector after position. The
   locations also name the source fields in port_vertex_out, in order.
   See docs/shaders.md for the record and the two forms of position. */
enum { PORT_LIGHT_COLOR, PORT_LIGHT_SPECULAR, PORT_LIGHT_TEXTURE,
	PORT_LIGHT_FOG = PORT_LIGHT_TEXTURE + PORT_TEXTURE_STAGES, PORT_LIGHT_PARTS };
struct port_light_layout
{
	unsigned vectors;                    /* including position */
	unsigned input[PORT_LIGHT_PARTS];     /* vectors - 1 entries */
};
struct port_light_layout port_light_layout(struct port_shader_key const *key);

/* ---- the shaders ----

   Each function returns a newly allocated array of SPIR-V words and writes its length in words
   to *count. The caller frees the array. Allocation failure returns NULL. */

uint32_t *port_shader_vertex(size_t *count);
uint32_t *port_shader_light_vertex(struct port_shader_key const *key, size_t *count, int chip);
uint32_t *port_shader_fragment(struct port_shader_key const *key, size_t *count);
/* Fixed shaders (graphics_shader_fixed.c). First the single-color fill. */
uint32_t *port_shader_fill_vertex(size_t *count);
uint32_t *port_shader_fill_fragment(size_t *count);
/* the window triangle and its brightness table */
uint32_t *port_shader_window_vertex(size_t *count);
uint32_t *port_shader_window_fragment(size_t *count);
/* Two compute shaders. One makes a depth buffer's words, one reorders a swizzled target. */
#define PORT_SHADER_WORDS_GROUP 64    /* words a group of either works on */
#define PORT_WORDS_FLOAT 1            /* the depths are floats, not whole numbers of 24 bits */
#define PORT_WORDS_RAW 2              /* the result is the depth alone, as a float from 0 to PORT_DEPTH_MAX */
#define PORT_WORDS_OVER 4             /* reciprocal depth (port_vulkan_depth_over), a float: set PORT_WORDS_FLOAT too. Zero maps to 1 and PORT_DEPTH_MAX to 0. */
uint32_t *port_shader_depth_words(size_t *count);
#define PORT_SHADER_SIDE_BITS 12      /* of a swizzled target's side: 4,096 pixels at most */
uint32_t *port_shader_pixel_order(size_t *count);

#endif
