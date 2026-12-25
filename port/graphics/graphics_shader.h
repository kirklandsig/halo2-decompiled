/* port/graphics/graphics_shader.h: the backend's shaders (graphics_shader_*.c): a draw's shape, from which
   its shader is written, and the numbers the shaders and the backend must agree on (the uniform
   block, a triangle in the corners' buffer, a depth word as a fraction). */
#ifndef PORT_GRAPHICS_SHADER_H
#define PORT_GRAPHICS_SHADER_H

#include "graphics_pixel.h"

/* a depth word's 24 bits as the fraction a depth buffer of the host
   device holds. The shaders, the
   clear and the copies from and to the game's memory must make the same
   fraction of the same word, bit for bit, or a pass that asks for an
   equal depth misses. The interface lets a card round a division two and
   a half steps of the last place off, and many multiply by a reciprocal,
   so no fraction is made by a division: a floating-point depth buffer
   holds the word times PORT_DEPTH_STEP (2 to the power -24: exact in
   every float arithmetic, and the word comes back by the same power); a
   24-bit one is handed the nearest float to the word over the largest
   word, which is that product plus the product times PORT_DEPTH_REST
   (the nearest float to one over the largest word), two exact products
   and one sum (host/fraction_test.c holds both against the division for
   every word) */
#define PORT_DEPTH_STEP 0x1p-24f
#define PORT_DEPTH_REST 0x1.000002p-24f
/* the kind of the host device's depth buffer, told before the first shader is made for it: 1 a
   floating-point one */
void port_shader_depth_float(int on);
/* and whether the device's own division gives the nearest float to every
   quotient, as the processor's does: 1 for the driver that draws on the
   processor alone. Else the shaders put each quotient they have right
   (port_inverse) */
void port_shader_divider(int exact);
/* one over a constant in two parts, as a list of two floats: a whole number
   times the first is exact, so that product plus the number times the
   second is the nearest float to the number over the constant, with no
   division: for every whole number up to the constant (127: 128 too; 127.5:
   one and a half to 127.5; 32767: 32768 too), and below nothing
   (graphics_shader_spirv.c's port_over_constant; host/fraction_test.c holds each) */
#define PORT_OVER_255 0x1.0p-8f, 0x1.010102p-16f
#define PORT_OVER_63 0x1.04p-6f, 0x1.041042p-18f
#define PORT_OVER_31 0x1.08p-5f, 0x1.08421p-15f
#define PORT_OVER_15 0x1.1p-4f, 0x1.111112p-12f
#define PORT_OVER_127 0x1.0p-7f, 0x1.020408p-14f
#define PORT_OVER_127_5 0x1.0p-7f, 0x1.010102p-15f
#define PORT_OVER_65535 0x1.0p-16f, 0x1.0001p-32f
#define PORT_OVER_32767 0x1.0p-15f, 0x1.0002p-30f
/* and the four kinds of divisors (red first) their channels may have */
extern unsigned char const port_four_divisors[4][4];
/* a draw's pixel stage by its shape alone (its constants and references
   are a uniform buffer's, filled per draw): the texture modes and the
   stages with a texture to read (a bit each, stage 0 the lowest; a stage
   without one reads zero), the pixel program's combiner words, the alpha
   test's compare function (0 none) and the depth mode (2 on w) */
struct port_shader_key
{
	int program;
	int fog;                     /* the fog register's alpha is the fog factor weighed across the triangle */
	int depth;                   /* the depth the shader writes: 2 on w, 1 on z from port_triangle_z_plane
	                                (with the depth offset on), 0 none (the host device's own) */
	DWORD alpha_function;
	DWORD modes[PORT_TEXTURE_STAGES];
	DWORD reads;
	DWORD dot_mappings[PORT_TEXTURE_STAGES];
	DWORD input_textures[PORT_TEXTURE_STAGES];
	DWORD combiners;
	DWORD stage_rgb_in[8], stage_rgb_out[8], stage_alpha_in[8], stage_alpha_out[8];
	DWORD final_abcd, final_efg;
	/* each stage's shadow function where it reads a depth texture through
	   the shadow compare under mode 1 or 2: 0x201 to 0x207, or
	   0x200 for every other value (no texel passes); 0 where it does not */
	DWORD shadow_functions[PORT_TEXTURE_STAGES];
	/* 1: the shader blends the pixel with the target's itself, in the
	   software path's steps (port_pixel_finish), reading the target's
	   pixel as an input attachment (binding 6) in the order the pixels
	   are drawn; with the game's blend factors and operation. 0: the host
	   device's blend unit, or no blend (graphics_vulkan.c sets it) */
	int blend;
	DWORD blend_source, blend_destination, blend_operation;
	/* the early depth test. The draw's depth compare function (0x201
	   to 0x204 or 0x206) where the shader works out its own depth (depth
	   1 or 2), reads the depth buffer's stored word at its pixel (an
	   input attachment of the depth part alone, binding 7, in the order
	   the pixels are drawn) and leaves the pixel out before its weighing
	   and its texture reads when the pixel is sure to fail the test (by
	   more than PORT_DEPTH_READ_MARGIN steps: the stored word comes back
	   as a fraction, which the shader takes back to steps). The host
	   device's own test after it then fails the pixel as well, so no
	   pixel changes. 0: no early test. graphics_vulkan.c sets it, in the
	   pass with the colour image, on a host device that reads the depth
	   attachment in order, where the stencil leaves a pixel that fails
	   the depth test as it was (the stencil test off, or keep both when
	   the stencil test fails and when the depth test does) */
	DWORD depth_read;
	/* 1 where the shader reads the triangle's flat numbers (its
	   place in the corners' buffer among them) from its subgroup's first
	   lane, so the host device reads the corners once for all its lanes:
	   on a host device whose subgroup holds one triangle's pixels alone
	   (llvmpipe), opened for Vulkan 1.1, unless
	   HALO2_PORT_VULKAN_FIRST_LANE is 0 (graphics_vulkan.c sets it) */
	DWORD first_lane;
	/* 1 where the draw goes through a stipple pattern with a hole in it
	   (port_stipple_rows): the shader leaves out the pixels whose bit is 0
	   before anything else */
	DWORD stipple;
	/* what the draw settles of each stage's texel reads (its
	   filters, its address modes, the kind of its image, whether it has
	   levels: the PORT_FIXED_ bits), so that the shader holds them as
	   constants and the host device's compiler leaves out every way the
	   draw does not take (ways behind branches llvmpipe works out all the
	   same, for eight pixels at a time). 0 for a stage that is not read, or
	   with HALO2_PORT_VULKAN_FIXED_STATE=0, where the shader reads the
	   uniform block's (port_vk_fixed_of sets it) */
	DWORD fixed[PORT_TEXTURE_STAGES];
	/* a bit for each stage with its alpha kill on (struct port_pixel_state's
	   kill): the shader leaves out a pixel whose texel there has an alpha of 0 */
	DWORD kill;
	/* the colour sign of the stages that read an image of bytes, one the
	   game has drawn into (the water's ripples), four bits each
	   (port_sampler_signs): the shader takes those parts as signed numbers.
	   A texture's own image holds them so already */
	DWORD signs;
	/* 1: a shader of the lighter way (graphics_shader_light.c). Its numbers
	   above then mean: depth 1, the shader writes the depth, as the depth buffer
	   holds the other kind (port_vulkan_depth_over); fixed, the kind of the
	   stage's image, or PORT_FIXED_SET and the rest for a read it makes by
	   hand; blend, depth_read and first_lane are 0 */
	int light;
};
/* the kind of a stage's image in the lighter way, two bits of its number */
enum { PORT_LIGHT_FLAT, PORT_LIGHT_CUBE, PORT_LIGHT_VOLUME };
#define PORT_FIXED_LIGHT_KIND 29
#define PORT_LIGHT_KIND_OF(fixed) ((int)((fixed) >> PORT_FIXED_LIGHT_KIND & 3u))
#define PORT_FIXED_SET 1u             /* the stage's numbers below are the key's */
#define PORT_FIXED_MAG_LINEAR 2u
#define PORT_FIXED_MIN_LINEAR 4u
#define PORT_FIXED_TEXELS 8u          /* coordinates in texels */
#define PORT_FIXED_BYTES 0x10u        /* an image of bytes */
#define PORT_FIXED_POWERS 0x20u       /* level 0's sizes are powers of two: remainders by the low bits */
#define PORT_FIXED_MIP_LINEAR 0x40u
#define PORT_FIXED_MIP_READS 0x80u    /* port_stage_lod_numbers' sixth */
#define PORT_FIXED_HELD 0x100u        /* and its seventh */
#define PORT_FIXED_NO_BIAS 0x200u     /* no level bias */
#define PORT_FIXED_ONE_LEVEL 0x400u   /* one level alone: no other is read */
#define PORT_FIXED_FOURS 0x800u       /* an image of fours: each texel holds its own bytes and its three neighbours' */
#define PORT_FIXED_ADDRESS_U 12       /* the address modes, four bits each from here (1 wrap, 2 mirror, 4 border, 3 clamp) */
#define PORT_FIXED_ADDRESS_V 16
#define PORT_FIXED_ADDRESS_W 20
#define PORT_FIXED_DIVISORS 24        /* an image of fours' divisors, two bits (graphics_shader_texture.c's port_four_divisors) */
/* an open shape: how its levels of detail are read is the draw's, from the
   uniform buffer, and the bits for it are 0. It draws as each of the shapes
   that settle them does (vulkan/pipelines.h, port_vk_open_shape) */
#define PORT_FIXED_LEVELS_OPEN 0x4000000u
/* the most reads along the slant, less one, two bits (port_sampler_spread):
   a material's own, so an open shape has it too, and a shape whose other
   numbers are the uniform buffer's */
#define PORT_FIXED_SPREAD 27
#define PORT_FIXED_SPREAD_OF(fixed) (((fixed) >> PORT_FIXED_SPREAD & 3u) + 1u)
#define PORT_FIXED_LEVELS (PORT_FIXED_MIP_LINEAR | PORT_FIXED_MIP_READS | PORT_FIXED_HELD | PORT_FIXED_NO_BIAS | \
	PORT_FIXED_ONE_LEVEL)
/* the steps a stored depth word read back may lie from its own value:
   1 where the host turns it into a fraction by a product with the
   nearest float to one over the largest word (every 24-bit value
   checked), 0 where it divides once; the early test takes 2 */
#define PORT_DEPTH_READ_MARGIN 2
void port_shader_key_of(struct port_pixel_state const *state, struct port_shader_key *key);
/* a pixel stage triangle in the corners' buffer (graphics_vulkan.c writes
   it; the vertex shader reads its corners and its record, and the
   fragment shader its three corners when it weighs them itself): the
   triangle's three corners of PORT_PIXEL_CORNER_FLOATS each, one after
   another, then its record of PORT_PIXEL_RECORD_FLOATS, the numbers that
   are the whole triangle's. The triangle's first float is its number in the
   buffer (counted from the part's start), on a whole triangle's step, so
   the vertex shader finds it from the vertex's own number alone.
   A corner: the place (0 to 3, its w at 3), the colour (4), the specular
   colour (8), the four texture coordinates (12), the fog factor (28);
   for a triangle weighed through 1/w, one over the corner's w
   (29), as the software path works it out once a triangle
   (graphics_raster.c); the corner's x and y in the window as the software
   rasteriser takes them (30 and 31: its place for a triangle with one w,
   its place in steps, port_raster_snap, for one weighed through 1/w). */
#define PORT_PIXEL_CORNER_FLOATS 32
#define PORT_PIXEL_CORNER_W 3
#define PORT_PIXEL_CORNER_COLOR 4
#define PORT_PIXEL_CORNER_SPECULAR 8
#define PORT_PIXEL_CORNER_TEXTURE 12
#define PORT_PIXEL_CORNER_FOG 28
#define PORT_PIXEL_CORNER_OVER_W 29
#define PORT_PIXEL_CORNER_X 30
#define PORT_PIXEL_CORNER_Y 31
/* the record, after the three corners: the triangle's level of detail on the four stages (0); its depth plane or its plane of
   1/w (4 to 8, port_triangle_depth_plane's five); the triangle's first float in the buffer (9) and 1 for a triangle weighed through
   1/w (10); for one weighed through 1/w, one over its area in steps as the software path takes it, with the area's sign (11: the
   shader turns no edge), for one weighed by its planes one over their denominator, as graphics_raster.c takes it; its planes of
   each coordinate over w on the four stages (12 to 59, port_lod_planes's numbers in order); with the depth on z, the window z at
   the triangle's first corner (the depth offset in it) and its changes across a pixel in x and in y (60 to 62,
   port_triangle_z_plane's first three; the place less a half is the plane's at 7 and 8). The vertex shader passes all of it on
   flat. */
#define PORT_PIXEL_RECORD (3 * PORT_PIXEL_CORNER_FLOATS)
#define PORT_PIXEL_RECORD_FLOATS 64
#define PORT_PIXEL_TRIANGLE_FLOATS (PORT_PIXEL_RECORD + PORT_PIXEL_RECORD_FLOATS)
#define PORT_PIXEL_RECORD_LODS 0
#define PORT_PIXEL_RECORD_PLANE 4
#define PORT_PIXEL_RECORD_FIRST 9
#define PORT_PIXEL_RECORD_THROUGH_W 10
#define PORT_PIXEL_RECORD_OVER_AREA 11
#define PORT_PIXEL_RECORD_LOD_PLANES 12
#define PORT_PIXEL_RECORD_Z_PLANE 60
/* the uniform block: vectors of four floats, which the backend fills for each draw
   (port_vk_pixel_uniforms) and the shaders read by these numbers */
enum
{
	PORT_U_C0 = 0,           /* 8: each combiner stage's first constant */
	PORT_U_C1 = 8,           /* 8: its second */
	PORT_U_FINAL = 16,       /* 2: the final combiner's two */
	PORT_U_FOG = 18,         /* the fog colour, alpha 1 */
	PORT_U_BLEND = 19,       /* the blend colour (port_word_color's parts) */
	PORT_U_TESTS = 20,       /* the alpha test's reference (a byte), the depth clip planes, the depth offset on w */
	PORT_U_DEPTH = 21,       /* each stage's volume depth at level 0, a part a stage (1 for others) */
	PORT_U_ADDRESS_W = 22,   /* each stage's third address mode (D3DTSS_ADDRESSW), a part a stage */
	PORT_U_LOD = 23,         /* 2 a stage: its eight numbers for the level of detail (port_stage_lod_numbers) */
	/* the lighter way has no use for the last three, but for these: what makes a stage's first coordinate a
	   fraction of the texture's size, a part a stage, and in the next its second; and 2 a stage: what each
	   channel the card read is multiplied by, and what is added to it */
	PORT_U_LIGHT_PLACE = PORT_U_DEPTH,
	PORT_U_LIGHT_SCALE = PORT_U_LOD,
	PORT_U_TEXEL = 31,       /* 3 a stage: level 0's width and height and the two address modes; the magnifying and
	                            minifying filters (1 linear), 1 for coordinates in texels (a linear texture), 1 for
	                            an image of bytes; the border colour */
	PORT_U_PUSH = 43,        /* 1 a stage: its four numbers under texture mode 6 (D3DTSS_BUMPENVMAT00, 01, 10, 11) */
	PORT_U_OVER = 47,        /* 1 a stage: one over the divisors of an image of bytes' four channels (255 for a
	                            render target's own, else port_vk_texture_divisors'), the first of the two parts
	                            port_over_constant takes it in */
	PORT_U_OVER_REST = 51,   /* 3 for the four stages: the second parts, three a stage (port_shader_over_parts) */
	PORT_U_VECTORS = 54,
	/* after them, in the block of a shape with a stipple pattern alone: 8 vectors of whole numbers, the pattern's
	   32 rows, a bit a column, the lowest the first column's (port_stipple_rows) */
	PORT_U_STIPPLE = 54,
	PORT_U_STIPPLE_VECTORS = 8
};
/* the SPIR-V words (count of them in count), from malloc; NULL when out
   of memory. The vertex shader passes twenty-four vectors on (the
   place, then twenty-three to the fragment shader at locations 0 to 22:
   the colour, the specular colour, the four texture coordinates; flat,
   the triangle's four levels of detail and its depth plane or plane of
   1/w in two vectors; the fog factor in the next one's first part; and
   flat, the planes of the four coordinates over w on the four stages in
   twelve, and the plane of the window z in one). */
uint32_t *port_shader_vertex(size_t *count);
uint32_t *port_shader_fragment(struct port_shader_key const *key, size_t *count);
/* the lighter way's vertex shader; the fragment shader's key says which way it is */
uint32_t *port_shader_light_vertex(size_t *count);
/* one over a stage's divisors of an image of bytes, among the numbers of the
   draw's uniform vectors (u): worked out here once, not at every read */
void port_shader_over_parts(int stage, float const divisors[4], float *u);
/* the shaders no draw's shape changes, the same way (graphics_shader_fixed.c): one colour, and the
   compute shaders that make a depth buffer's words and that put a swizzled target's in the other order */
uint32_t *port_shader_fill_vertex(size_t *count);
uint32_t *port_shader_fill_fragment(size_t *count);
#define PORT_SHADER_WORDS_GROUP 64    /* words a group of either works on */
#define PORT_WORDS_FLOAT 1            /* the depths are floats, not whole numbers of 24 bits */
#define PORT_WORDS_RAW 2              /* the result is the depth alone, as a float */
#define PORT_WORDS_OVER 4             /* the floats are one over the word (port_vulkan_depth_over) */
uint32_t *port_shader_depth_words(size_t *count);
#define PORT_SHADER_SIDE_BITS 12      /* of a swizzled target's side: 4,096 pixels at most */
uint32_t *port_shader_pixel_order(size_t *count);
/* whether the shaders pass no more parts from one to the next than every
   device takes (set before the first is made) */
void port_shader_few_parts(int few);

#endif
