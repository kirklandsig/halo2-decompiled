/* port/graphics/test_drawing.h supplies the drawing helpers shared by the graphics tests.
   Start at present_parameters for device setup and load_own_program for the test vertex program.
   begin_pixel_count starts a visibility test. The sections below the vertex program cover random
   numbers, the order of texels in a swizzled texture, reading pixels back and sampling textures.
   The last part, from the texture modes on, names the words of a pixel program. Start there at show_register.
   test.h supplies the checks and includes the device's own counts. */
#ifndef PORT_GRAPHICS_TEST_DRAWING_H
#define PORT_GRAPHICS_TEST_DRAWING_H

#include "test.h"
#include "graphics_draw_internal.h"
#include "graphics_visibility.h"
#include "graphics_pixel.h"

/* Returns the parameters for a device with a lockable 32-bit back buffer of this size and a 24-bit depth buffer with
   stencil. They are like render_device_configure's block for a display of this size, but with discard and immediate
   presentation. */
static inline D3DPRESENT_PARAMETERS present_parameters(DWORD width, DWORD height)
{
	D3DPRESENT_PARAMETERS parameters;
	memset(&parameters, 0, sizeof(parameters));
	parameters.FullScreen_RefreshRateInHz = 60;
	parameters.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
	parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
	parameters.EnableAutoDepthStencil = true;
	parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
	parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	parameters.BackBufferWidth = width;
	parameters.BackBufferHeight = height;
	parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
	return parameters;
}

/* The high nibble counts components. A float attribute with no components leaves the register alone. */
enum
{
	ATTRIBUTE_EMPTY = PORT_ATTRIBUTE_FLOATS,
	ATTRIBUTE_FLOAT4 = (4 << 4) | PORT_ATTRIBUTE_FLOATS,
	ATTRIBUTE_PACKED_COLOR = (4 << 4) | PORT_ATTRIBUTE_COLOR
};

static D3DFORMAT const LINEAR_ARGB = (D3DFORMAT)0x12;   /* 32-bit pixels in rows */

/* Write the game's two consecutive visibility commands under one push header. */
static inline void write_visibility_commands(DWORD volatile *push)
{
	enum { CLEAR_REPORT = 1, ENABLE_PIXEL_COUNT = 1 };
	push[0] = D3DPUSH_ENCODE(PORT_PUSH_REPORT_CLEAR, 2);
	push[1] = CLEAR_REPORT;
	push[2] = ENABLE_PIXEL_COUNT;
}

/* Start counting pixels through the device's push pointer, as visibility_slots_draw does. */
static inline void begin_pixel_count(void *device)
{
	struct port_device_words *words = (struct port_device_words *)device;
	DWORD volatile *push = PORT_LOAD(DWORD *, words->push);
	if (push >= PORT_LOAD(DWORD *, words->push_limit))
	{
		DWORD const full_size = D3D::CDevice::m_PushSegmentSize;
		push = D3D::MakeRequestedSpace(full_size >> 1, full_size);
	}
	write_visibility_commands(push);
	words->push = PORT_STORE((DWORD *)(push + 3));
}

/* ---- a vertex program of the test's own ----

   These programs end like the game's built-in program (g_vertex_shader_builtin_code). The scale and center
   at indices 10 and 11 are registers -86 and -85. Multiply the corner's place by the scale, divide by w
   and add the center. An instruction is four words.
   The first comment of graphics_program.c lists the fields of those words by their bits. */

enum
{
	FIRST_VERTEX_CONSTANT = -96, WINDOW_SCALE_INDEX = 10, WINDOW_CENTER_INDEX = WINDOW_SCALE_INDEX + 1,
	WINDOW_SCALE_REGISTER = FIRST_VERTEX_CONSTANT + WINDOW_SCALE_INDEX
};

/* Each pair of bits selects a source component. The write mask has one bit per destination component. */
enum { SELECT_XYZW = 0x1b, SELECT_WWWW = 0xff, WRITE_XYZ = 0xe, WRITE_XYZW = 0xf };

/* the last three instructions, the place: 12 words */
static inline void own_program_end(DWORD *words)
{
	/* v0, the corner's place, to temporary 12, the position */
	words[0] = 0;
	words[1] = (1u << 21) | (0u << 9) | SELECT_XYZW;
	words[2] = 2u << 26;
	words[3] = (WRITE_XYZW << 24) | (12u << 20);
	/* the position's x, y and z times constant 10 (the scale); with it
	   the reciprocal of temporary 12's w (into temporary 1) */
	words[4] = 0;
	words[5] = (3u << 25) | (2u << 21) | (WINDOW_SCALE_INDEX << 13) | SELECT_XYZW;
	words[6] = (12u << 28) | (1u << 26) | (3u << 11) | (SELECT_XYZW << 17) | (SELECT_WWWW << 2) | 3u;
	words[7] = (1u << 28) | (1u << 16) | (WRITE_XYZ << 12) | (1u << 11) | (0u << 3);
	/* the position times temporary 1's w, plus constant 11 (the center);
	   the last */
	words[8] = 0;
	words[9] = (4u << 21) | (WINDOW_CENTER_INDEX << 13) | SELECT_XYZW;
	words[10] = (12u << 28) | (1u << 26) | (1u << 11) | (1u << 13) | (SELECT_WWWW << 17) | (SELECT_XYZW << 2);
	words[11] = (3u << 28) | (WRITE_XYZ << 12) | (1u << 11) | (0u << 3) | 1u;
}

/* one instruction: a vertex register passed on whole to an output */
static inline void own_program_move(DWORD *words, DWORD from, DWORD to)
{
	words[0] = 0;
	words[1] = (1u << 21) | (from << 9) | SELECT_XYZW;
	words[2] = 2u << 26;
	words[3] = (WRITE_XYZW << 12) | (1u << 11) | (to << 3);
}

enum { TEST_COLOR_INPUT = 9 };

/* Write the last four instructions (16 words). Copy the corner's color to output 3, then set its position. */
static inline void own_program_tail(DWORD *words, DWORD color_register = TEST_COLOR_INPUT)
{
	own_program_move(words, color_register, 3);
	own_program_end(words + 4);
}

/* `from` is a vertex input register. `to` is an output register.
   Outputs 9 to 12 hold texture coordinates, 7 the back color, 5 fog and 6 point size. */
struct own_move { DWORD from, to; };

enum { MAX_OWN_MOVES = 8 };

/* Load a vertex program at slot 0 and select it, as the game's vertex_shader_load and vertex_shader_apply do. */
static inline void load_and_select_program(DWORD const *program)
{
	D3DDevice_LoadVertexShaderProgram(program, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
}

/* Loads and selects a vertex program with the requested moves followed by the color and position instructions.
   Supply at most MAX_OWN_MOVES moves. The buffer reserves four more instructions for color and position.
   The program header holds the instruction count. */
static inline void load_own_program(own_move const *moves, DWORD count)
{
	static DWORD own[1 + 4 * (MAX_OWN_MOVES + 4)];
	DWORD *words = own + 1;
	own[0] = (count + 4) << 16;
	for (DWORD i = 0; i < count; i++, words += 4)
		own_program_move(words, moves[i].from, moves[i].to);
	own_program_tail(words);
	load_and_select_program(own);
}

/* Sets the vertex program's scale and center to map positions into the window and depth into [0, depth_steps].
   Window y increases downward. The call starts at register -96, the first constant, and clears the constants
   before the scale and center. */
static inline void set_window_constants(float width, float height, float depth_steps)
{
	float constants[WINDOW_CENTER_INDEX + 1][4];
	memset(constants, 0, sizeof(constants));
	constants[WINDOW_SCALE_INDEX][0] = width * 0.5f;
	constants[WINDOW_SCALE_INDEX][1] = height * -0.5f;
	constants[WINDOW_SCALE_INDEX][2] = depth_steps;
	constants[WINDOW_CENTER_INDEX][0] = width * 0.5f + 0.5f;
	constants[WINDOW_CENTER_INDEX][1] = height * 0.5f + 0.5f;
	D3DDevice_SetVertexShaderConstant(FIRST_VERTEX_CONSTANT, constants, WINDOW_CENTER_INDEX + 1);
}
#define DEPTH_STEPS 16777215.0f      /* the largest depth in 24 bits */

/* Undo the 640 by 480 window transform for x and y, so that whole coordinates lie on the edges of pixels. Supply z and w in
   clip coordinates. PLACE gets the four numbers that a vertex program takes. */
static inline __attribute__((always_inline)) void place_in_window(float place[4], float x, float y, float clip_z, float w)
{
	place[0] = (x - 320.5f) * w / 320.0f;
	place[1] = (y - 240.5f) * w / -240.0f;
	place[2] = clip_z;
	place[3] = w;
}

/* Send the place from place_in_window as the position of an immediate vertex. The position completes the vertex. */
static inline __attribute__((always_inline)) void set_window_vertex(float x, float y, float clip_z, float w)
{
	float place[4];
	place_in_window(place, x, y, clip_z, w);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, place[0], place[1], place[2], place[3]);
}

/* Set the test program's color input before sending the position that completes the vertex. */
static inline __attribute__((always_inline)) void set_colored_window_vertex(float x, float y, float clip_z, float w, DWORD color)
{
	D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
	set_window_vertex(x, y, clip_z, w);
}

/* v2 to the first texture coordinate; v2 and v3 to the first two; and v8,
   v10, v11 and v12 to all four */
static own_move const texture_program[1] = { { 2, 9 } };
enum { TWO_TEXTURES_FIRST_INPUT = 2 };
static own_move const two_textures_program[2] = { { TWO_TEXTURES_FIRST_INPUT, 9 }, { TWO_TEXTURES_FIRST_INPUT + 1, 10 } };
static own_move const textures_program[4] = { { 8, 9 }, { 10, 10 }, { 11, 11 }, { 12, 12 } };

/* ---- random numbers, the same for the same seed ---- */

static DWORD seed;                   /* a test sets it first: from 0 come zeros alone */

static inline DWORD next(void)
{
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return seed;
}

static inline float between(float low, float high)
{
	return low + (high - low) * (float)(next() & 0xffff) / 65535.0f;
}

/* ---- textures and pixels ---- */

/* Return the texel index in a swizzled level. Interleave the low bits of x, y and z first.
   Skip each coordinate once its dimension runs out of bits. */
static inline DWORD swizzled(DWORD x, DWORD y, DWORD z, DWORD width, DWORD height, DWORD depth)
{
	DWORD offset = 0;
	int place = 0;
	for (DWORD bit = 1; bit < width || bit < height || bit < depth; bit <<= 1)
	{
		if (bit < width)
			offset |= ((x & bit) ? 1u : 0u) << place++;
		if (bit < height)
			offset |= ((y & bit) ? 1u : 0u) << place++;
		if (bit < depth)
			offset |= ((z & bit) ? 1u : 0u) << place++;
	}
	return offset;
}

static inline DWORD swizzled(DWORD x, DWORD y, DWORD width, DWORD height)
{
	return swizzled(x, y, 0, width, height, 1);
}

static DWORD const FNV_PRIME = 16777619u;

/* Apply one FNV-1a step to a byte or a whole pixel, starting from PORT_HASH32. */
static inline __attribute__((always_inline)) constexpr DWORD checksum_step(DWORD sum, DWORD value)
{
	return (sum ^ value) * FNV_PRIME;
}

static_assert(checksum_step(PORT_HASH32, 'a') == 0xe40c292cu, "FNV-1a of one byte");
static_assert(checksum_step(PORT_HASH32, 0xff0055aau) == 0xf64f86bdu, "One step for a whole pixel");

static inline DWORD checksum(unsigned char const *bytes, DWORD size)
{
	DWORD sum = PORT_HASH32;
	for (DWORD i = 0; i < size; i++)
		sum = checksum_step(sum, bytes[i]);
	return sum;
}

/* Read one 32-bit color or depth and stencil word, allowing for padding between rows. */
static inline __attribute__((always_inline)) DWORD surface_word_at(D3DSurface *surface, int x, int y)
{
	D3DLOCKED_RECT locked;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	DWORD const word = ((DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch))[x];
	D3DSurface_UnlockRect(surface);
	return word;
}

/* Prints frame comparison counts, Vulkan draws and Vulkan fallbacks for frames_checked in picture_tests.py. */
static inline void print_draw_counts(void)
{
	unsigned long counts[PORT_BACKEND_COUNTS], drawn[PORT_VULKAN_PIXEL_COUNTS];
	port_backend_counts(counts);
	port_vulkan_pixel_counts(drawn);
	unsigned long const shader = drawn[PORT_VKP_SHADER], texture = drawn[PORT_VKP_TEXTURE];
	unsigned long const depth = drawn[PORT_VKP_DEPTH], other = drawn[PORT_VKP_OTHER];
	printf("frames checked %lu, different %lu, draws on the backend %lu, left to the software path %lu "
		"(%lu %lu %lu %lu)\n",
		counts[PORT_BACKEND_FRAMES_CHECKED], counts[PORT_BACKEND_FRAMES_DIFFERENT], drawn[PORT_VKP_DRAWN],
		shader + texture + depth + other, shader, texture, depth, other);
}

/* Computes a checksum over the surface's pixels, skipping row padding.
   Each pixel takes one checksum step. The byte overload takes one step per byte.
   If requested, count words different from the first pixel (left clear in
   the scenes that use this count) and find the largest low byte. Only the
   color accumulation test needs that maximum. In depth words it is stencil. */
static inline DWORD checksum(D3DSurface *surface, int width, int height, int *drawn = NULL, DWORD *most = NULL)
{
	int changed = 0;
	DWORD largest = 0;
	D3DLOCKED_RECT locked;
	DWORD sum = PORT_HASH32;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	for (int y = 0; y < height; y++)
	{
		DWORD const *row = (DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch);
		for (int x = 0; x < width; x++)
		{
			sum = checksum_step(sum, row[x]);
			if (drawn)
				changed += row[x] != *(DWORD const *)locked.pBits;
			if (most && (row[x] & 0xff) > largest)
				largest = row[x] & 0xff;
		}
	}
	if (drawn)
		*drawn = changed;
	if (most)
		*most = largest;
	D3DSurface_UnlockRect(surface);
	return sum;
}

/* Copies the surface's pixels into `to` row by row, omitting the row padding. */
static inline void keep(D3DSurface *surface, DWORD *to, int width, int height)
{
	D3DLOCKED_RECT locked;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	for (int y = 0; y < height; y++)
		memcpy(to + y * width, (BYTE const *)locked.pBits + y * locked.Pitch, (unsigned)width * 4);
	D3DSurface_UnlockRect(surface);
}

/* Clear takes one bit for each of the four color channels, one for depth and one for stencil.
   COLORWRITEENABLE takes one bit in each byte. */
enum
{
	CLEAR_COLOR = 0xf0, CLEAR_DEPTH = 1, CLEAR_STENCIL = 2,
	CLEAR_ALL = CLEAR_COLOR | CLEAR_DEPTH | CLEAR_STENCIL,
	WRITE_ALL = 0x01010101
};

/* Common and Format words for two-dimensional images (graphics_core.h). */
enum
{
	SURFACE_ONE_REFERENCE = PORT_COMMON_TYPE_SURFACE | 1,
	TEXTURE_ONE_REFERENCE = PORT_COMMON_TYPE_TEXTURE | 1,
	FORMAT_2D = PORT_FORMAT_BASE | (2 << 4),
	FORMAT_ONE_LEVEL = FORMAT_2D | (1 << 16),
	COLOR_SURFACE = FORMAT_ONE_LEVEL | (LINEAR_ARGB << 8),
	DEPTH_SURFACE = FORMAT_ONE_LEVEL | (PORT_SHADOW_FORMAT << 8)
};

/* Pack the size of tightly packed 32-bit rows. Width must be a positive multiple of 16 pixels
   so the pitch is a whole number of 64-byte units. Each field holds one less than its value. */
static inline __attribute__((always_inline)) DWORD surface_size_word(DWORD width, DWORD height)
{
	enum { PITCH_UNIT = 64, HEIGHT_SHIFT = 12, PITCH_SHIFT = 24 };
	DWORD const pitch = width * 4 / PITCH_UNIT;
	return ((pitch - 1) << PITCH_SHIFT) | ((height - 1) << HEIGHT_SHIFT) | (width - 1);
}

/* Fill in the header at `surface` for pixels at device address `data`.
   Supply the complete Format word. */
static inline void surface_at(D3DSurface *surface, DWORD data, DWORD format, DWORD wide, DWORD high)
{
	memset(surface, 0, sizeof(*surface));
	surface->Common = SURFACE_ONE_REFERENCE;
	surface->Data = data;
	surface->Format = format;
	surface->Size = surface_size_word(wide, high);
}

static inline void set_viewport(DWORD x, DWORD y, DWORD width, DWORD height)
{
	D3DVIEWPORT8 viewport = { x, y, width, height, 0.0f, 1.0f };
	D3DDevice_SetViewport(&viewport);
}

/* Set addressing and filtering without changing the stage's other sampling states. */
static inline __attribute__((always_inline)) void set_sampler_filters(DWORD stage, DWORD filter, DWORD mip,
	DWORD address_u, DWORD address_v)
{
	D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSU, address_u);
	D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSV, address_v);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAGFILTER, filter);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MINFILTER, filter);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MIPFILTER, mip);
}

/* Set one stage's filters and U and V address modes, resetting bias, maximum mip level, color sign and alpha kill.
   With anisotropic filtering, most limits the number of reads per pixel. */
static inline __attribute__((always_inline)) void set_sampler_states(DWORD stage, DWORD filter, DWORD most,
	DWORD mip, DWORD address_u, DWORD address_v)
{
	set_sampler_filters(stage, filter, mip, address_u, address_v);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAXANISOTROPY, most);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MIPMAPLODBIAS, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAXMIPLEVEL, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_COLORSIGN, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_ALPHAKILL, 0);
}

/* stage 0 read with one filter (D3DTEXF_) and one address mode
   (D3DTADDRESS_) for U and V, leaving W and the border color alone */
static inline void stage_states(DWORD filter, DWORD address)
{
	set_sampler_states(0, filter, 0, D3DTEXF_NONE, address, address);
}

/* How each stage of PSTextureModes reads its texture (enum port_texture_mode). The flat and the volume mode divide the
   coordinates by q, and the
   volume mode also reads shadow maps. MODE_COORDINATES returns the coordinates themselves as color. MODE_BUMP is a flat
   texture read at a place that an earlier texel moves. The last four work with dot products: a flat texture at two of
   them, a cube map at three or at the eye's reflection, and a product alone without a texture. */
enum
{
	MODE_FLAT = PORT_MODE_FLAT, MODE_VOLUME = PORT_MODE_VOLUME, MODE_CUBE = PORT_MODE_CUBE,
	MODE_COORDINATES = PORT_MODE_COORDINATES, MODE_BUMP = PORT_MODE_BUMP, MODE_DOT_FLAT = PORT_MODE_DOT_FLAT,
	MODE_DOT_CUBE = PORT_MODE_DOT_CUBE, MODE_REFLECTION = PORT_MODE_REFLECTION, MODE_DOT = PORT_MODE_DOT,
	TEXTURE_MODE_BITS = 5
};

/* Pack the four modes in stage order, starting at the low end. */
static inline __attribute__((always_inline)) constexpr DWORD pack_texture_modes(DWORD first, DWORD second,
	DWORD third = 0, DWORD fourth = 0)
{
	return first | second << TEXTURE_MODE_BITS | third << 2 * TEXTURE_MODE_BITS | fourth << 3 * TEXTURE_MODE_BITS;
}

/* PSDotMapping uses four bits per stage starting at stage 1. Mapping 1 treats each texel as a signed vector. */
enum
{
	DOT_SIGNED = 1, TWO_SIGNED_DOTS = DOT_SIGNED | (DOT_SIGNED << 4),
	THREE_SIGNED_DOTS = TWO_SIGNED_DOTS | (DOT_SIGNED << 8)
};

/* The registers of a pixel program: two constants, the fog color, the two colors of the corners, the texels of the four
   stages, and the two for results on the way. */
enum
{
	VERTEX_COLOR_REGISTER = 4, FIRST_TEXTURE_REGISTER = 8,
	C0 = 1, C1 = 2, FOG_REGISTER = 3, V0 = VERTEX_COLOR_REGISTER, V1,
	T0 = FIRST_TEXTURE_REGISTER, T1, T2, T3, R0, R1
};

/* PSCombinerCount: the number of general stages and three flags. MUX_ALPHA_MSB says which bit of R0's alpha chooses where a
   stage takes one of its two products instead of their sum: the high one instead of the low one. PER_STAGE_C0 and
   PER_STAGE_C1 give each stage a C0 and a C1 of its own. FINAL_COMBINER_ONLY has the three flags and no general stage. */
enum
{
	MUX_ALPHA_MSB = 0x100, PER_STAGE_C0 = 0x1000, PER_STAGE_C1 = 0x10000,
	COMBINER_FLAGS = MUX_ALPHA_MSB | PER_STAGE_C0 | PER_STAGE_C1, FINAL_COMBINER_ONLY = COMBINER_FLAGS
};

/* An input is a byte: the register, ALPHA_INPUT for its alpha, and above that the mapping. A general stage makes A*B and C*D,
   for the color each a dot product if its output word says so, and as a third result their sum or one of the two. The output
   word has four bits for the destination of each: C*D, A*B and the third, from the low end. The final stage makes
   A*B + (1-A)*C + D for the color and has G for the alpha (graphics_pixel_colors.c). */
enum
{
	ALPHA_INPUT = 0x10, MAPPING_SHIFT = 5,
	INVERT_INPUT = 1 << MAPPING_SHIFT, SIGNED_INPUT = 6 << MAPPING_SHIFT, INPUT_ONE = INVERT_INPUT,   /* inverted zero */
	AB_TO_R0 = R0 << 4, SUM_TO_R0 = R0 << 8, DOUBLE_OUTPUT = 2 << 15, HALF_OUTPUT = 6 << 15,
	R0_ALPHA = ALPHA_INPUT | R0, FINAL_ALPHA_FROM_R0 = R0_ALPHA << 8
};

/* PSFinalCombinerConstants as the game sets it for its weather and its water (render_filters_and_visibility.cpp,
   render_queue.cpp). The device does not look at it. */
enum { GAME_FINAL_CONSTANTS = 0x1ff };

/* Pack the four input bytes in the order the pixel program reads them. */
static inline __attribute__((always_inline)) constexpr DWORD combiner_inputs(DWORD a, DWORD b, DWORD c = 0, DWORD d = 0)
{
	return a << 24 | b << 16 | c << 8 | d;
}

/* Sets up and selects a pixel program that shows register `reg` through the final combiner alone.
   The register can hold a texture sample or the vertex color. dot_mapping selects the mapping for dot products.
   compare specifies how to compare texture coordinates with zero. The device supports no such comparisons.
   It only counts draws with a nonzero compare word. passed_test.cpp supplies one to test that count. */
static inline void show_register(D3DPIXELSHADERDEF *program, DWORD modes, DWORD reg, DWORD dot_mapping = 0, DWORD compare = 0)
{
	memset(program, 0, sizeof(*program));
	program->PSTextureModes = modes;
	program->PSDotMapping = dot_mapping;
	program->PSCompareMode = compare;
	program->PSCombinerCount = FINAL_COMBINER_ONLY;
	program->PSFinalCombinerInputsABCD = reg;
	program->PSFinalCombinerInputsEFG = (ALPHA_INPUT | reg) << 8;
	D3DDevice_SetPixelShaderProgram(program);
}

#endif
