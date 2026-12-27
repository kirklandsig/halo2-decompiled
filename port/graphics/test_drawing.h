/* port/graphics/test_drawing.h supplies the drawing helpers shared by the graphics tests.
   Start at present_parameters for device setup and load_own_program for the test vertex program.
   begin_pixel_count starts a visibility test. The sections below the vertex program cover random
   numbers, the order of texels in a swizzled texture, reading pixels back and sampling textures.
   test.h supplies the checks and includes the device's own counts. */
#ifndef PORT_GRAPHICS_TEST_DRAWING_H
#define PORT_GRAPHICS_TEST_DRAWING_H

#include "test.h"
#include "graphics_draw_internal.h"
#include "graphics_visibility.h"

/* like render_device_configure's block for a display of this size, but with discard and immediate presentation */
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

   The game's programs end with the same steps (g_vertex_shader_builtin_code), so these do: the
   corner's place times constant 10 over its w, plus constant 11. An instruction is four words. */

/* the last three instructions, the place: 12 words */
static inline void own_program_end(DWORD *words)
{
	/* v0, the corner's place, to temporary 12, the position */
	words[0] = 0;
	words[1] = (1u << 21) | (0u << 9) | 0x1bu;
	words[2] = 2u << 26;
	words[3] = (0xfu << 24) | (12u << 20);
	/* the position's x, y and z times constant 10 (the scale); with it
	   the reciprocal of temporary 12's w (into temporary 1) */
	words[4] = 0;
	words[5] = (3u << 25) | (2u << 21) | (10u << 13) | 0x1bu;
	words[6] = (12u << 28) | (1u << 26) | (3u << 11) | (0x1bu << 17) | (0xffu << 2) | 3u;
	words[7] = (1u << 28) | (1u << 16) | (0xeu << 12) | (1u << 11) | (0u << 3);
	/* the position times temporary 1's w, plus constant 11 (the centre);
	   the last */
	words[8] = 0;
	words[9] = (4u << 21) | (11u << 13) | 0x1bu;
	words[10] = (12u << 28) | (1u << 26) | (1u << 11) | (1u << 13) | (0xffu << 17) | (0x1bu << 2);
	words[11] = (3u << 28) | (0xeu << 12) | (1u << 11) | (0u << 3) | 1u;
}

/* one instruction: a vertex register passed on whole to an output */
static inline void own_program_move(DWORD *words, DWORD from, DWORD to)
{
	words[0] = 0;
	words[1] = (1u << 21) | (from << 9) | 0x1bu;
	words[2] = 2u << 26;
	words[3] = (0xfu << 12) | (1u << 11) | (to << 3);
}

/* Write the last four instructions (16 words). Copy the corner's colour to output 3, then set its position. */
static inline void own_program_tail(DWORD *words, DWORD color_register = 9)
{
	own_program_move(words, color_register, 3);
	own_program_end(words + 4);
}

/* `from` is a vertex input register. `to` is an output register.
   Outputs 9 to 12 hold texture coordinates, 7 the back colour, 5 fog and 6 point size. */
struct own_move { DWORD from, to; };

enum { MAX_OWN_MOVES = 8 };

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
	D3DDevice_LoadVertexShaderProgram(own, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
}

/* Sets the vertex program's scale and center to map positions into the window and depth into [0, depth_steps].
   Window y increases downward. The call starts at register -96, the first constant, and clears the constants
   before the scale and center. */
static inline void set_window_constants(float width, float height, float depth_steps)
{
	float constants[48];
	memset(constants, 0, sizeof(constants));
	constants[40] = width * 0.5f;
	constants[41] = height * -0.5f;
	constants[42] = depth_steps;
	constants[44] = width * 0.5f + 0.5f;
	constants[45] = height * 0.5f + 0.5f;
	D3DDevice_SetVertexShaderConstant(-96, constants, 12);
}
#define DEPTH_STEPS 16777215.0f      /* the largest depth in 24 bits */

/* v2 to the first texture coordinate; v2 and v3 to the first two; and v8,
   v10, v11 and v12 to all four */
static own_move const texture_program[1] = { { 2, 9 } };
static own_move const two_textures_program[2] = { { 2, 9 }, { 3, 10 } };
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

static inline DWORD checksum(unsigned char const *bytes, DWORD size)
{
	DWORD sum = 2166136261u;
	for (DWORD i = 0; i < size; i++)
		sum = (sum ^ bytes[i]) * 16777619u;
	return sum;
}

/* Computes a checksum over the surface's pixels, skipping row padding.
   It applies the checksum step once per pixel. The byte overload applies it once per byte. */
static inline DWORD checksum(D3DSurface *surface, int width, int height)
{
	D3DLOCKED_RECT locked;
	DWORD sum = 2166136261u;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	for (int y = 0; y < height; y++)
		for (int x = 0; x < width; x++)
			sum = (sum ^ *(DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch + 4 * x)) * 16777619u;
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

/* the formats of a color target and of a depth buffer of 32 bits a pixel in rows */
enum { COLOR_SURFACE = 0x11229, DEPTH_SURFACE = 0x12e29 };

/* Builds a surface header for wide by high pixels at data in the device's memory.
   Supply a width that gives a whole number of 64-byte units per row.
   The size word stores the width and height in pixels and the row pitch in 64-byte units.
   Each field holds one less than its value. */
static inline void surface_at(D3DSurface *surface, DWORD data, DWORD format, DWORD wide, DWORD high)
{
	memset(surface, 0, sizeof(*surface));
	surface->Common = 0x50001;
	surface->Data = data;
	surface->Format = format;
	surface->Size = (wide * 4 / 64 - 1) << 24 | (high - 1) << 12 | (wide - 1);
}

static inline void set_viewport(DWORD x, DWORD y, DWORD width, DWORD height)
{
	D3DVIEWPORT8 viewport = { x, y, width, height, 0.0f, 1.0f };
	D3DDevice_SetViewport(&viewport);
}

/* stage 0 read with one filter (D3DTEXF_) and one address mode
   (D3DTADDRESS_) for U and V, leaving W and the border color alone */
static inline void stage_states(DWORD filter, DWORD address)
{
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, address);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSV, address);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, filter);
	D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, filter);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXANISOTROPY, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXMIPLEVEL, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
}

/* Sets up and selects a pixel program that shows register `reg` through the final combiner alone.
   The register can hold a texture sample or the vertex color. */
static inline void show_register(D3DPIXELSHADERDEF *program, DWORD modes, DWORD reg)
{
	memset(program, 0, sizeof(*program));
	program->PSTextureModes = modes;
	program->PSCombinerCount = 0x11100;
	program->PSFinalCombinerInputsABCD = reg;
	program->PSFinalCombinerInputsEFG = (0x10 | reg) << 8;
	D3DDevice_SetPixelShaderProgram(program);
}

#endif
