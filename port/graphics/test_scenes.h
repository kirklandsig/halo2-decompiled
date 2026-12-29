/* port/graphics/test_scenes.h supplies what several graphics tests draw their scenes with: the game's
   random sequence, corners in window coordinates and a quad with coordinates for four texture stages.
   set_window_registers prepares the built-in vertex program, and send_position sends it a corner.
   The texture tests supply their own program and send four sets of texture coordinates per corner
   with draw_textured_quad. */
#ifndef PORT_GRAPHICS_TEST_SCENES_H
#define PORT_GRAPHICS_TEST_SCENES_H

#include "test_drawing.h"

/* Advance the game's 32-bit random sequence, including wraparound. */
static inline __attribute__((always_inline)) constexpr DWORD next_scene_seed(DWORD state)
{
	return state * 1664525u + 1013904223u;
}

static_assert(next_scene_seed(20261211) == 0x847f4efeu, "First seed after frame_test starts drawing random clears");
static_assert(next_scene_seed(0xffffffffu) == 0x3c558d52u, "Scene seeds wrap at 32 bits");

/* Return the upper 24 bits. Each scene keeps its own seed. */
static inline __attribute__((always_inline)) DWORD next_24_bits(DWORD &state)
{
	state = next_scene_seed(state);
	return state >> 8;
}

/* Sets the window and quad constants for the game's vertex program.
   As in render_view_set_constants, registers -86 and -85 map positions to a
   window at the origin with scale 1. The scale uses half the width, negative
   half the height and the 24-bit depth range. The center includes a half-pixel
   offset. As in interface_quad_set_material, registers 81 through 84 hold the
   transform, here the identity. Register 85 holds the scale for the first
   texture coordinates. */
static inline void set_window_registers(DWORD width, DWORD height)
{
	set_window_constants(width, height, DEPTH_STEPS);
	static float const rows[5][4] = {
		{ 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 },
		{ 0, 0, 0, 0 }
	};
	D3DDevice_SetVertexShaderConstant(81, rows, 5);
}

/* Converts a point in a window of 640 by 480 pixels to the built-in program's range of -1 to 1 and puts
   the result, multiplied by w, into place. Whole coordinates land at pixel centers.
   Supply z before division by w. The default depth is 0.5. */
static inline __attribute__((always_inline)) void window_position(float x, float y, float place[4],
	float z = 0.5f, float w = 1.0f)
{
	place[0] = (x - 320.0f) / 320.0f * w;
	place[1] = (240.0f - y) / 240.0f * w;
	place[2] = z;
	place[3] = w;
}

/* Convert window coordinates and send the position to complete the vertex.
   Use D3DVSDE_VERTEX or D3DVSDE_POSITION. Both keep the current color. */
static inline __attribute__((always_inline)) void send_position(int reg, float x, float y,
	float z = 0.5f, float w = 1.0f)
{
	float place[4];
	window_position(x, y, place, z, w);
	D3DDevice_SetVertexData4f(reg, place[0], place[1], place[2], place[3]);
}

/* The spread and water tests use a fixed vertex color that stands out if the pixel program is skipped.
   Its blue byte is even. Every texel in the water test's colors array has an odd blue byte. */
struct texture_test_corner
{
	float x, y, w, sets[4][4];
	static DWORD const color = 0xff0055aau;
};

/* Draw four corners with coordinates for each texture stage. The division test's
   corners also record which edges they lie on while it builds the coordinates. */
template <typename Corner>
static inline __attribute__((always_inline)) void draw_textured_quad(Corner const corners[4])
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		Corner const &c = corners[i];
		for (int stage = 0; stage < 4; stage++)
		{
			float const *coordinates = c.sets[stage];
			D3DDevice_SetVertexData4f(textures_program[stage].from, coordinates[0], coordinates[1], coordinates[2], coordinates[3]);
		}
		set_colored_window_vertex(c.x, c.y, 0.0f, c.w, c.color);
	}
	D3DDevice_End();
}

#endif
