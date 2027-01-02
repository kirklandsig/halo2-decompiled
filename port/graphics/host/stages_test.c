/* Test texture stages, queued draws and copies, and the report of the states
   that the device passes over (graphics_passed.c).
   Start with main for the checks on saved pixel inputs, texture levels,
   bitmap and picture headers, depth ramps, memory ranges and rounding.
   bitmap_headers builds the bitmap tag and its entries in device memory.
   check_ramp examines each pass that port_own_passes visits. */
#define _GNU_SOURCE
#include <fenv.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../graphics_level_internal.h"
#include "../graphics_combiners.h"
#include "../graphics_queue.h"
#include "../graphics_passed.h"
#include "../graphics_shapes.h"

#define TEST_NAME "stages"
#include "host_test.h"

/* Write a table word without assuming the field is aligned. */
static void put_word(BYTE *at, DWORD value)
{
	memcpy(at, &value, sizeof(value));
}

/* Expected two-dimensional headers, with one level. Swizzled headers store the
   log2 of each side (32 texels) in the format word. Linear ones use the size word. */
enum
{
	HEADER_2D_ONE_LEVEL = PORT_FORMAT_BASE | (2 << 4) | (1 << 16),
	HEADER_SWIZZLED_32 = HEADER_2D_ONE_LEVEL | (5 << 20) | (5 << 24),
	HEADER_OVERRIDE_SWIZZLED = HEADER_SWIZZLED_32 | (0x33 << 8),
	HEADER_OVERRIDE_LINEAR = HEADER_2D_ONE_LEVEL | (0x36 << 8),
	HEADER_PICTURE_SWIZZLED = HEADER_SWIZZLED_32 | (D3DFMT_A8R8G8B8 << 8),
	HEADER_PICTURE_LINEAR = HEADER_2D_ONE_LEVEL | (0x12 << 8)
};

/* Check the texture headers that port_level_bitmap makes from a bitmap tag, and port_level_other's search for a
   bitmap of another channel precision. Cover both layouts and the special 32-bit formats.
   A header stands for all textures of one shader shape, so its sides are fixed: 32 texels when swizzled, 64 when
   linear with sides that are powers of two. port_level_bitmap returns 2 if the caller must also try a single level. */
static void bitmap_headers(void)
{
	/* The tag table points to a bitmap tag, whose last two words describe the bitmap entries. */
	enum {
		TAG_ENTRY_BYTES = 16, TAG_ADDRESS = 8,
		BITMAP_TAG_BYTES = 0x4c, BITMAP_COUNT = 0x44, BITMAP_ADDRESS = 0x48,
		BITMAP_ENTRY_BYTES = 0x74, BITMAP_WIDTH = 4, BITMAP_HEIGHT = 6, BITMAP_DEPTH = 8,
		BITMAP_FORMAT = 0xc, BITMAP_FLAGS = 0xe, BITMAP_SMALLER_LEVELS = 0x14,
		BITMAP_RGB_565 = 6, BITMAP_COLOR_8 = 10, BITMAP_ALPHA_8_COLOR_8 = 11,
		BITMAP_DXT1 = 14, BITMAP_DXT5 = 16, BITMAP_FORMAT_COUNT = 24,
		FORMAT_OVERRIDE = 0x20, LINEAR_LAYOUT = 0x10, MAX_TABLE_ENTRIES = 0x100000
	};
	BYTE *tags = port_video_alloc(1024, 4);
	BYTE *tag, *first, *second;
	DWORD format = 0, size = 0;
	int bitmap;
	test_check("room for a bitmap tag", tags != NULL);
	if (!tags)
		return;
	port_level_tags = PORT_STORE(tags);
	tag = tags + TAG_ENTRY_BYTES;
	first = tag + BITMAP_TAG_BYTES;
	second = first + BITMAP_ENTRY_BYTES;
	put_word(tags + TAG_ADDRESS, (DWORD)(uintptr_t)tag);
	put_word(tag + BITMAP_COUNT, 2);
	put_word(tag + BITMAP_ADDRESS, (DWORD)(uintptr_t)first);
	first[BITMAP_WIDTH] = first[BITMAP_HEIGHT] = 32;
	first[BITMAP_DEPTH] = 1;
	second[BITMAP_FORMAT] = BITMAP_RGB_565;
	for (bitmap = BITMAP_COLOR_8; bitmap <= BITMAP_ALPHA_8_COLOR_8; bitmap++)
	{
		first[BITMAP_FORMAT] = (BYTE)bitmap;
		first[BITMAP_FLAGS] = FORMAT_OVERRIDE;
		test_check("swizzled format override", port_level_bitmap(0, 0, &format, &size) == 1 &&
			format == HEADER_OVERRIDE_SWIZZLED && size == 0);
		first[BITMAP_FLAGS] = FORMAT_OVERRIDE | LINEAR_LAYOUT;
		test_check("linear format override", port_level_bitmap(0, 0, &format, &size) == 1 &&
			format == HEADER_OVERRIDE_LINEAR && size == port_linear_size_word(64, 64, 256));
	}
	first[BITMAP_HEIGHT] = 31;
	test_check("a linear bitmap with one irregular side uses the 60 by 60 header",
		port_level_bitmap(0, 0, &format, &size) == 1 && size == port_linear_size_word(60, 60, 256));
	first[BITMAP_FLAGS] = 0;
	first[BITMAP_SMALLER_LEVELS] = 2;
	test_check("one non-power-of-two side rules out smaller levels",
		port_level_bitmap(0, 0, &format, &size) == 1 && ((format >> 16) & 15) == 1);
	test_check("the second bitmap changes precision", port_level_other(0, 0) == 1);
	second[BITMAP_FORMAT] = BITMAP_COLOR_8;
	test_check("the same precision needs no other shape", port_level_other(0, 0) == PORT_LEVEL_NONE);
	/* A 4 by 4 block is already the smallest compressed level. */
	first[BITMAP_WIDTH] = first[BITMAP_HEIGHT] = 4;
	for (bitmap = BITMAP_DXT1; bitmap <= BITMAP_DXT5; bitmap++)
	{
		first[BITMAP_FORMAT] = (BYTE)bitmap;
		test_check("a single compressed block has no smaller levels",
			port_level_bitmap(0, 0, &format, &size) == 1 && ((format >> 16) & 15) == 1);
	}
	first[BITMAP_FORMAT] = BITMAP_ALPHA_8_COLOR_8;
	test_check("an uncompressed bitmap of the same size has smaller levels",
		port_level_bitmap(0, 0, &format, &size) == 2 && ((format >> 16) & 15) > 1);
	first[BITMAP_FORMAT] = BITMAP_FORMAT_COUNT;
	test_check("format past the table", !port_level_bitmap(0, 0, &format, &size));
	first[BITMAP_FORMAT] = BITMAP_COLOR_8;
	second[BITMAP_FORMAT] = BITMAP_RGB_565;
	put_word(tag + BITMAP_COUNT, MAX_TABLE_ENTRIES + 1);
	test_check("oversized table", !port_level_bitmap(0, 0, &format, &size) && port_level_other(0, 0) == PORT_LEVEL_NONE);
	put_word(tag + BITMAP_COUNT, 2);
	put_word(tags + TAG_ADDRESS, 0);
	test_check("missing tag data", !port_level_bitmap(0, 0, &format, &size) && port_level_other(0, 0) == PORT_LEVEL_NONE);
	port_level_tags = 0;
	port_video_free(tags);
}

/* Check the headers of an interface picture in rows and swizzled, then the states of a trail.
   A trail must put its texture on stage zero and clear the three unused stages. */
static void picture_headers(void)
{
	DWORD format = 0, size = 0;
	struct D3DBaseTexture headers[PORT_TEXTURE_STAGES];
	struct port_level_trail trail = {0};
	test_check("interface picture in rows",
		port_level_own(PORT_LEVEL_INTERFACE_PICTURE, PORT_LEVEL_LIKELIEST, &format, &size) == 1 &&
		format == HEADER_PICTURE_LINEAR && size == port_linear_size_word(60, 60, 256));
	test_check("swizzled interface picture",
		port_level_own(PORT_LEVEL_INTERFACE_PICTURE, PORT_LEVEL_PICTURE_SWIZZLED, &format, &size) == 1 &&
		format == HEADER_PICTURE_SWIZZLED && size == 0);
	trail.format = format;
	trail.size = size;
	memset(headers, 0xff, sizeof(headers));
	port_graphics.textures[3] = &headers[3];
	port_level_trail_states(&trail, headers);
	test_check("trail uses stage zero alone", port_graphics.textures[0] == &headers[0] &&
		headers[0].Format == format && headers[0].Size == 0 && !port_graphics.textures[1] &&
		!port_graphics.textures[2] && !port_graphics.textures[3] && !headers[3].Data);
	port_graphics.textures[0] = NULL;
}

struct ramp_counts
{
	int ramps, wrong_stages, first_doubled, last_doubled;
	int added, shifted_twice;
};

/* Count depth ramps, errors in their stages and level settings, and doublings
   at the first and last steps. A depth ramp is a pixel program that turns
   the depth into a ramp between two distances. The steeper the ramp, the more
   often it doubles the depth. Each ramp reads depth on stage zero. Only
   patches read a second surface. Return 1 to visit the next pass. */
static int check_ramp(struct port_level_pass const *pass, void *context)
{
	/* Identify the four kinds of depth ramp by the words graphics_own.c puts in their combiners. */
	enum {
		STAGE_ZERO_ONLY = 1u << 0, STAGES_ZERO_AND_ONE = STAGE_ZERO_ONLY | (1u << 1),
		RAMP_COMBINERS = 0x11108, RAMP_DEPTH_INPUT = 0x08010802,
		PATCHES_INPUT = 0x39111912, SPRITE_ALPHA_INPUT = 0x19140000,
		AIR_MODES = 1, WEATHER_MODES = 0x8421,
		FIRST_DOUBLING = 0x1d201d20, LAST_DOUBLING = 0x10d00,
		ALPHA_ADDED_TO_ITSELF = 0x0d200d20, ALPHA_SHIFTED_TWICE = 0x20d00
	};
	D3DPIXELSHADERDEF const *p = &port_graphics.pixel_shader_program;
	struct ramp_counts *counts = context;
	if (p->PSCombinerCount == RAMP_COMBINERS && p->PSRGBInputs[0] == RAMP_DEPTH_INPUT)
	{
		int const patches = p->PSRGBInputs[5] == PATCHES_INPUT;
		int const air = p->PSTextureModes == AIR_MODES;
		int const weather = p->PSTextureModes == WEATHER_MODES;
		int const sprite = p->PSAlphaInputs[0] == SPRITE_ALPHA_INPUT;
		DWORD const first = air || weather ? p->PSAlphaInputs[4] : p->PSRGBInputs[4];
		DWORD const last = p->PSAlphaOutputs[sprite ? 7 : 6];
		counts->ramps++;
		counts->wrong_stages += pass->surfaces != (patches ? STAGES_ZERO_AND_ONE : STAGE_ZERO_ONLY) ||
			pass->one_level != (air || patches);
		counts->first_doubled += first == FIRST_DOUBLING;
		counts->last_doubled += last == LAST_DOUBLING;
		if (sprite || patches)
		{
			counts->added += p->PSAlphaInputs[5] == ALPHA_ADDED_TO_ITSELF;
			counts->shifted_twice += p->PSAlphaOutputs[5] == ALPHA_SHIFTED_TWICE;
		}
	}
	return 1;
}

/* Check the memory ranges and format tags that port_pipe_ranges_of gives a draw and the copies of a swizzled target.
   Both directions of a copy must have the same format tag as a draw to that target. */
static void queued_copy_ranges(void)
{
	struct port_raster_queued q = {0};
	struct port_pipe_draw draw = {0};
	BYTE pixels[4], rows[4];
	DWORD format;
	draw.q = &q;
	port_pipe_ranges_of(&draw);
	test_check("empty reads and writes have inverted bounds", draw.read_from == (BYTE const *)~(size_t)0 &&
		draw.write_from == draw.read_from && !draw.read_to && !draw.write_to);
	q.target.bits = pixels;
	q.target.format = D3DFMT_A8R8G8B8;
	q.target.swizzled = 1;
	q.target.pitch = 4;
	q.target.width = q.target.height = 1;
	q.rows = rows;
	port_pipe_ranges_of(&draw);
	format = draw.writes[0].format;
	q.kind = PORT_QUEUED_SWIZZLE;
	port_pipe_ranges_of(&draw);
	test_check("swizzled write matches its row copy", format != D3DFMT_A8R8G8B8 && draw.writes[0].format == format &&
		draw.reads[0].format == format);
	test_check("copy back reads rows and writes swizzled pixels", draw.read_count == 1 && draw.write_count == 1 &&
		draw.read_from == rows && draw.read_to == rows + sizeof(rows) && draw.reads[0].banded &&
		draw.write_from == pixels && draw.write_to == pixels + sizeof(pixels) && !draw.writes[0].banded);
	q.kind = PORT_QUEUED_UNSWIZZLE;
	port_pipe_ranges_of(&draw);
	test_check("swizzled read matches its row copy", draw.writes[0].format == format && draw.reads[0].format == format);
	test_check("copy into rows reverses the ranges", draw.read_count == 1 && draw.write_count == 1 &&
		draw.read_from == pixels && draw.read_to == pixels + sizeof(pixels) && draw.reads[0].banded &&
		draw.write_from == rows && draw.write_to == rows + sizeof(rows) && !draw.writes[0].banded);
	q.kind = PORT_QUEUED_DRAW;
	q.target.swizzled = 0;
	port_pipe_ranges_of(&draw);
	test_check("linear format unchanged", draw.writes[0].format == D3DFMT_A8R8G8B8);
}

/* Check the list of texture bands that each screen band reads (draw.sources). Two triangles in screen band zero read
   texture bands zero and two. If the divisor varies over a triangle, the queue declines to bound the rows
   and leaves the stage without a list. */
static void source_bands(void)
{
	struct port_raster_queued q = {0};
	struct port_pipe_draw draw = {0};
	struct port_band_vertex vertices[6] = {0};
	unsigned const corners[2][3] = {{0, 1, 2}, {3, 4, 5}};
	struct port_sampler *s = &q.pixel.samplers[0];
	unsigned const saved = port_pipe_band_count;
	BYTE pixels[4 * PORT_RASTER_BAND_ROWS];
	setenv("HALO2_PORT_RASTER_PASSES", "1", 1);
	port_pipe_band_count = 4;
	draw.q = &q;
	draw.y1 = PORT_RASTER_BAND_ROWS;
	q.triangles.band_list = (struct port_band_triangles){vertices, corners, 2};
	q.pixel_on = 1;
	q.pixel.texture_modes[0] = PORT_MODE_FLAT;
	s->bits = pixels;
	s->width = s->pitch = 1;
	s->size = s->height = sizeof(pixels);
	s->on = s->linear = s->mip_levels = 1;
	s->address_v = D3DTADDRESS_CLAMP;
	for (int t = 0; t < 2; t++)
	{
		vertices[corners[t][1]].x = vertices[corners[t][2]].y = 8;
		for (int i = 0; i < 3; i++)
		{
			vertices[corners[t][i]].texture[0][1] = (float)(2 * t * PORT_RASTER_BAND_ROWS + 4 + i);
			vertices[corners[t][i]].texture[0][3] = 1;
		}
	}
	port_pipe_ranges_of(&draw);
	test_check("screen band zero reads bands zero and two", draw.reads[0].sourced &&
		draw.sources[0][0] == ((1u << 0) | (1u << 2)) && !draw.sources[0][1]);
	vertices[corners[1][2]].texture[0][3] = 2;
	port_pipe_ranges_of(&draw);
	test_check("an unbounded second triangle invalidates the whole stage", !draw.reads[0].sourced);
	port_pipe_band_count = saved;
}

PORT_GFX_CALL(D3DDevice_SetVertexDataColor);
PORT_GFX_CALL(D3DDevice_SetVertexData4ub);

/* A packed color and its separate bytes must agree even when a draw rounds down. */
static void vertex_color(void)
{
	int const saved = fegetround();
	fesetround(FE_DOWNWARD);
	port_D3DDevice_SetVertexDataColor(9, 0x04010203);
	port_D3DDevice_SetVertexData4ub(10, 1, 2, 3, 4);
	fesetround(saved);
	test_check("packed vertex color follows the draw's rounding mode",
		!memcmp(port_graphics.vertex_registers[9], port_graphics.vertex_registers[10], 4 * sizeof(float)));
}

/* Check how alpha rounds halfway between byte values 0 and 1.
   Dot mapping 4 packs alpha above red in 16 bits and rounds alpha up to 1.
   The alpha test rounds to the even value, 0. */
static void channel_rounding(void)
{
	struct port_pixel_state state = {0};
	float color[4] = {1, 0, 0, 0.5f / 255.0f}, vector[3];
	port_dot_vector(color, 4, vector);
	test_check("alpha above red in the packed vector", vector[0] == 511.0f / 65535.0f);
	state.alpha_test = 1;
	state.alpha_function = D3DCMP_EQUAL;
	state.counts = &port_pixel_counts;
	test_check("alpha test at half a byte", port_pixel_finish(&state, color, 0));
	state.alpha_reference = 2;
	test_check("distance uses the same alpha byte", port_pixel_alpha_close(&state, color) == PORT_CLOSE_ALPHA_FOUR);
}

/* Check each color sign independently, including channels that share a byte in a pair.
   The same bytes repeated make an ARGB word with the same four channel values. */
static void check_channel_signs(void)
{
	static BYTE const bytes[4] = { 128, 255, 128, 255 };
	static unsigned const rgba_bits[4] = { 2, 4, 8, 1 };
	struct port_sampler sampler = {0};
	unsigned signs;
	int c, correct = 1;
	sampler.bits = bytes;
	for (signs = 0; signs < 16; signs++)
	{
		float pair[4], word[4];
		sampler.kind = PORT_TEXEL_PAIR + (int)signs;
		sampler.signs = 0;
		port_texel(&sampler, 0, 0, pair);
		sampler.kind = PORT_TEXEL_ARGB8888;
		sampler.signs = signs;
		port_texel(&sampler, 0, 0, word);
		for (c = 0; c < 4; c++)
		{
			int value = bytes[c];
			if (signs & rgba_bits[c])
				value = 2 * (value - 256);
			if (pair[c] != (float)value / 255.0f || word[c] != pair[c])
				correct = 0;
		}
	}
	test_check("all 16 color signs select the same RGBA channels in a pair and a word", correct);
}

/* Say of each five-bit mode whether it reads a texel, and whether the lookup determines the level. */
static void texture_modes(void)
{
	enum { NO_READ, LEVEL_OF_STAGE, LEVEL_PER_PIXEL };
	static BYTE const expected[32] = {
		[PORT_MODE_FLAT] = LEVEL_OF_STAGE, [PORT_MODE_VOLUME] = LEVEL_OF_STAGE, [PORT_MODE_CUBE] = LEVEL_PER_PIXEL,
		[PORT_MODE_BUMP] = LEVEL_OF_STAGE, [PORT_MODE_DOT_FLAT] = LEVEL_PER_PIXEL, [PORT_MODE_DOT_CUBE] = LEVEL_PER_PIXEL,
		[PORT_MODE_REFLECTION] = LEVEL_PER_PIXEL
	};
	DWORD mode;
	int reads = 1, levels = 1;
	for (mode = 0; mode < sizeof(expected) / sizeof(expected[0]); mode++)
	{
		reads &= port_pixel_mode_reads(mode) == (expected[mode] != NO_READ);
		levels &= port_pixel_mode_uses_lookup_lod(mode) == (expected[mode] == LEVEL_PER_PIXEL);
	}
	test_check("only texture sampling modes read texels", reads && !port_pixel_mode_reads(~0u));
	test_check("cube and dot product reads have a level at each pixel", levels && !port_pixel_mode_uses_lookup_lod(~0u));
}

/* Both stage 2 lookups need stage 1's dot product. Only the cube also needs stage 3. */
static void check_lookup_modes(void)
{
	enum { MODE_STAGE_1 = 5, MODE_STAGE_2 = 10, MODE_STAGE_3 = 15 };
	struct port_pixel_state state;
	DWORD *modes = &port_graphics.pixel_shader_program.PSTextureModes;
	DWORD const saved = *modes;
	int const program = port_graphics.has_pixel_shader_program;
	port_graphics.has_pixel_shader_program = 1;
	*modes = PORT_MODE_DOT_FLAT << MODE_STAGE_2;
	port_pixel_begin_ahead(&state);
	test_check("flat lookup without the first dot product is disabled", !state.texture_modes[2]);
	*modes |= PORT_MODE_DOT << MODE_STAGE_1;
	port_pixel_begin_ahead(&state);
	test_check("flat lookup needs only two products", state.texture_modes[2] == PORT_MODE_DOT_FLAT);
	*modes = PORT_MODE_DOT_CUBE << MODE_STAGE_2 | PORT_MODE_REFLECTION << MODE_STAGE_3;
	port_pixel_begin_ahead(&state);
	test_check("cube lookup without the first dot product is disabled", !state.texture_modes[2]);
	*modes |= PORT_MODE_DOT << MODE_STAGE_1;
	port_pixel_begin_ahead(&state);
	test_check("cube lookup with all three products", state.texture_modes[2] == PORT_MODE_DOT_CUBE);
	*modes = PORT_MODE_DOT << MODE_STAGE_1 | PORT_MODE_DOT_CUBE << MODE_STAGE_2;
	port_pixel_begin_ahead(&state);
	test_check("cube lookup without the third product is disabled", !state.texture_modes[2]);
	*modes = saved;
	port_graphics.has_pixel_shader_program = program;
}

/* Give AB a component product and CD a dot product with a different pair of inputs. */
static void check_combiner_products(void)
{
	enum { DOT_PRODUCT_CD = 0x1000 };
	struct port_pixel_state state = {0};
	float registers[16][4] = {
		[PORT_REG_V0] = {1, 0.5f, 0.25f, 1},
		[PORT_REG_V1] = {0.5f, 0.25f, 0.5f, 1}
	};
	float out[4];
	state.definition.PSCombinerCount = 1;
	state.definition.PSRGBInputs[0] = PORT_REG_V0 << 24 | PORT_REG_V1 << 16 | PORT_REG_V1 << 8 | PORT_REG_V1;
	state.definition.PSRGBOutputs[0] = DOT_PRODUCT_CD | PORT_REG_R0 << 4 | PORT_REG_R1;
	port_combine(&state, registers, out);
	test_check("AB multiplies each channel", registers[PORT_REG_R0][0] == 0.5f &&
		registers[PORT_REG_R0][1] == 0.125f && registers[PORT_REG_R0][2] == 0.125f);
	test_check("CD repeats the RGB dot product without alpha", registers[PORT_REG_R1][0] == 0.5625f &&
		registers[PORT_REG_R1][1] == 0.5625f && registers[PORT_REG_R1][2] == 0.5625f);
}

/* Where X and Y tie for the largest part of a direction, both the place on the cube and the change in texels take the X face.
   A direction of zero has a finite place and no change. */
static void cube_projection(void)
{
	float const direction[3][3] = {{2, 2, -1}, {1, 0, 0}, {0, 0, 0}};
	float const zero[3][3] = {{0}};
	float face, u, v;
	int valid;
	port_lodc_cube_place(direction[0], &face, &u, &v, &valid);
	test_check("equal X and Y select positive X", valid && face == 0 && u == 0.75f && v == 0);
	/* Changing the divisor moves the lookup one texel across and two down. The squared change is 1 + 4. */
	test_check("the cube level uses the same face", port_lodc_cube_rho(direction, 8, 8) == 5);
	port_lodc_cube_place(zero[0], &face, &u, &v, &valid);
	test_check("zero direction is invalid with finite coordinates and distance",
		!valid && u == 0.5f && v == 0.5f && port_lodc_cube_rho(zero, 8, 8) == 0);
}

#if PORT_CODE_HOST
/* The compiler reads its setting once. Keep the other tests on the usual path. */
static void checked_code(void)
{
	int status;
	pid_t child = fork();
	if (!child)
	{
		struct port_pixel_state state = {.program = 1};
		setenv("HALO2_PORT_PIXEL_PLAN", "1", 1);
		setenv("HALO2_PORT_PIXEL_SPAN", "1", 1);
		setenv("HALO2_PORT_PIXEL_WIDE", "1", 1);
		setenv("HALO2_PORT_PIXEL_KILL", "1", 1);
		setenv("HALO2_PORT_PIXEL_CODE", "check", 1);
		struct port_pixel_plan *plan = port_pixel_plan_begin(&state);
		test_check("the check counts a draw with code", plan && plan->code_check && port_code_draws_all == 1);
		port_pixel_plan_end(plan);
		state.kill = 1;
		state.texture_modes[0] = PORT_MODE_FLAT;
		state.samplers[0].on = 1;
		plan = port_pixel_plan_begin(&state);
		test_check("alpha kill passes over code without counting it", !plan && port_code_draws_all == 1);
		port_pixel_plan_end(plan);
		state.kill = 0;
		state.definition.PSCombinerCount = 1;
		state.definition.PSRGBOutputs[0] = 0x4000 | (PORT_REG_R0 << 8);
		fesetround(FE_DOWNWARD);
		plan = port_pixel_plan_begin(&state);
		test_check("a multiplexer with directed rounding counts one refusal",
			plan && !plan->code && port_code_refused_all == 1);
		port_pixel_plan_end(plan);
		exit(test_failures != 0);
	}
	test_check("code check totals", child > 0 && waitpid(child, &status, 0) == child && !status);
}
#endif

/* Stage zero supplies only the displacement or only the final alpha.
   Only the bottom right texel of stage one is white. */
static void gray_reads(void)
{
	static struct { int kind, filter, bump; } const cases[] = {
		{PORT_TEXEL_Y8, D3DTEXF_POINT, 1}, {PORT_TEXEL_Y8, D3DTEXF_LINEAR, 1},
		{PORT_TEXEL_AY8, D3DTEXF_LINEAR, 1}, {PORT_TEXEL_A8Y8, D3DTEXF_LINEAR, 1},
		{PORT_TEXEL_A8, D3DTEXF_LINEAR, 1}, {PORT_TEXEL_A8, D3DTEXF_LINEAR, 0},
		{PORT_TEXEL_A8Y8, D3DTEXF_LINEAR, 0}
	};
	static DWORD const white[4] = {0, 0, 0, 0xffffffffu};
	float const matrix[4] = {0.75f, 0, 0, 0.75f};
	DWORD words[PORT_TEXTURE_STAGES][4] = {0};
	float __attribute__((aligned(32))) in[25][8] = {0}, out[4][8] = {0};
	if (port_form() == PORT_FORM_FOUR || !port_pixel_wide_mode() || !port_pixel_span_mode() ||
		port_pixel_plan_mode() != 1 || port_pixel_code_mode() == PORT_PIXEL_CODE_CHECK)
		return;
	memcpy(words[1], matrix, sizeof(matrix));
	port_pixel_push_hold(words);
	for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		int const bump = cases[i].bump;
		static BYTE gray[16];
		struct port_pixel_counts counts = {0};
		struct port_pixel_state state = {.program = 1, .counts = &counts};
		struct port_sampler *s = state.samplers;
		struct port_pixel_plan *plan;
		state.texture_modes[0] = PORT_MODE_FLAT;
		state.texture_modes[1] = bump ? PORT_MODE_BUMP : 0;
		state.definition.PSFinalCombinerInputsABCD = bump ? PORT_REG_T0 + 1 : 0;
		state.definition.PSFinalCombinerInputsEFG = (PORT_INPUT_ALPHA | (PORT_REG_T0 + bump)) << PORT_FINAL_G_SHIFT;
		*s = (struct port_sampler){.on = 1, .swizzled = 1, .width = 2, .height = 2, .depth = 1,
			.address_u = D3DTADDRESS_CLAMP, .address_v = D3DTADDRESS_CLAMP, .mip_levels = 1,
			.kind = PORT_TEXEL_ARGB8888, .bits = (BYTE const *)white, .bytes = 4,
			.mag_filter = D3DTEXF_POINT, .min_filter = D3DTEXF_POINT};
		if (bump)
			s[1] = *s;
		s->kind = cases[i].kind;
		s->bits = gray;
		s->bytes = port_wide_bytes(s->kind);
		s->min_filter = s->mag_filter = cases[i].filter;
		memset(gray, 192, sizeof(gray));
		if (!bump)
		{
			s->mip_reads = 1;
			s->mip_levels = 2;
			s->mip_filter = D3DTEXF_LINEAR;
			s->mips[1] = (struct port_sampler_level){4 * s->bytes, 1, 1, s->bytes, s->bytes, 1, s->bytes};
			memset(gray + 4 * s->bytes, 64, s->bytes);
			state.lods[0] = 0.5f;
		}
		plan = port_pixel_plan_begin(&state);
		int right = plan && plan->wide && (plan->code_eight || plan->steps);
		if (right)
		{
			port_pixel_plan_band(plan, 0, &state);
			port_wide_triangle_begin(plan, 0, &state, NULL);
			PORT_FORM(span)(plan, 0, 8, &state, NULL, NULL, in, out);
			for (int lane = 0; lane < 8; lane++)
				right &= bump ? out[0][lane] == 1 : plan->textures[0].held == 8 &&
					fabsf(out[3][lane] - 128.0f / 255.0f) < 0.00001f && counts.mip_weighed == 8;
		}
		if (!right && plan)
			printf("kind %d filter %d bump %d wide %d held %d red %f alpha %f mip %lu\n", s->kind, cases[i].filter,
				bump, plan->wide, plan->textures[0].held, out[0][0], out[3][0], counts.mip_weighed);
		test_check(bump ? "a gray texel moves both coordinates" : "only alpha is kept for the mip blend", right);
		port_pixel_plan_end(plan);
	}
	port_pixel_push_hold(NULL);
}

/* The first coordinate is 4 + 2x - y. Both edges slope, so each derivative
   needs both edge differences. The level calculation also divides by w. */
static void texture_slopes(void)
{
	struct port_triangle triangle = { .x = {0, 3, 1}, .y = {0, 1, 3}, .w = {2, 2, 2} };
	struct port_pixel_state state = {0};
	struct port_lod_planes planes;
	float dx[4][4], dy[4][4];
	triangle.texture[0][0][0] = 4;
	triangle.texture[1][0][0] = 9;
	triangle.texture[2][0][0] = 3;
	port_triangle_texture_planes(&triangle, dx, dy);
	test_check("texture slopes on a triangle with two sloping edges", dx[0][0] == 2 && dy[0][0] == -1);
	state.samplers[0].on = 1;
	state.texture_modes[0] = PORT_MODE_CUBE;
	test_check("cube level slopes include the division by w",
		port_triangle_lod_planes(&triangle, &state, &planes) &&
		planes.p[0][0][1] == 1 && planes.p[0][0][2] == -0.5f);
}

/* Flat reads use the larger change in texels, both for triangles and at a pixel. */
static void texture_levels(void)
{
	struct port_pixel_state state = {0};
	struct port_sampler *s = &state.samplers[0];
	struct port_lod_planes planes = {0};
	float dx[4][4] = {{0.125f}}, dy[4][4] = {{0, 0.5f}}, lods[4];
	s->on = s->mip_reads = 1;
	s->mip_levels = 5;
	s->width = 16;
	s->height = 8;
	s->mip_filter = D3DTEXF_LINEAR;
	test_check("triangle changes by four texels vertically", port_pixel_lods(&state, dx, dy, lods) && lods[0] == 2);
	planes.stages = 1;
	planes.q[0] = 0.5f;
	planes.q[1] = 0.25f;
	planes.p[0][0][0] = 0.5f;
	planes.p[0][0][1] = 0.5f;
	planes.p[0][1][2] = 0.25f;
	port_pixel_lods_at(&state, &planes, 0, 0, lods);
	test_check("perspective changes by eight texels horizontally", lods[0] == 3);
}

/* Returns true if both accessors report zero for this state. A stage below zero means a render state.
   They must report zero for a missing row even after counting starts. */
static int empty_row(int stage, DWORD state)
{
	unsigned long counts[5] = {1, 1, 1, 1, 1};
	port_passed_counts_of(stage, state, counts);
	return !(counts[0] || counts[1] || counts[2] || counts[3] || counts[4] || port_passed_unset_of(stage, state));
}

/* A NaN in one lane makes the whole span retry. Both paths must read the saved inputs in lane order. */
static void saved_span(void)
{
	static struct port_pixel_plan plan;
	struct port_lod_planes planes = {0};
	struct port_pixel_counts counts = {0};
	struct port_pixel_state state = { .counts = &counts };
	struct port_plan_band const *band = &port_plan_bands[0];
	unsigned long const before = port_plan_waits[0].redone;
	long const columns[2] = { 1, 0 };
	plan.fog = 1;
	state.texture_modes[0] = PORT_MODE_COORDINATES;   /* read the texture coordinates as color */
	planes.needs = 1;
	planes.q[0] = 1.0f;
	for (int retry = 0; retry < 2; retry++)
	{
		float const value = retry ? 0.25f : 0.75f;
		float const diffuse[4] = { value }, specular[4] = { 0, value }, texture[4][4] = { { 0, 0, value } };
		planes.p[0][0][0] = retry ? NAN : 0.0f;
		port_pixel_plan_lods_triangle(&plan, 0, &planes);
		port_pixel_plan_span_wait(0, 0, diffuse, specular, texture, value);
		port_pixel_plan_span_wait(0, 1, specular, diffuse, texture, 1.0f - value);
		port_pixel_plan_span_lods(&plan, 0, 2, &state, &planes, columns, 0);
		test_check(retry ? "saved inputs on a span retry" : "saved inputs on an ordinary span",
			port_plan_waits[0].redone == before + retry && counts.shaded == 2u * (retry + 1) &&
			band->span_in[0][0][0] == value && band->span_in[1][1][0] == value &&
			band->span_in[2][1][3] == 1.0f - value && band->span_in[3][0][2] == value);
	}
}

/* Check the mask of stages that port_pixel_plan_near lets read level 0 all over a box of pixels, here columns -2 to 3
   and rows -1 to 4. Stage 0 is flat and stage 1 is a cube map.
   Only the flat stage crosses the minification threshold as its slope grows. */
static void stage_bounds(void)
{
	static struct port_pixel_plan plan;
	struct port_sampler const sampler = { .on = 1, .width = 8, .height = 8, .mip_levels = 1 };
	struct port_lod_planes planes = {0};
	DWORD const cube = 1u << (PORT_LOD_NEAR_CUBES + 1);
	planes.q[0] = 1.0f;
	planes.stages = 1;
	planes.needs = plan.cube_lods = 2;
	planes.p[0][0][1] = 1.0f / 32.0f;
	planes.p[1][0][0] = 1.0f;
	for (int i = 0; i < 2; i++)
	{
		port_stage_lod_numbers(&sampler, plan.textures[i].numbers);
		plan.textures[i].near_most = 1.0f;
	}
	test_check("flat and cube bounds have separate bits", port_pixel_plan_near(&plan, &planes, -2, 3, -1, 4) == (cube | 1));
	planes.p[0][0][1] = 0.25f;
	test_check("two texels per pixel exceed the flat bound", port_pixel_plan_near(&plan, &planes, -2, 3, -1, 4) == cube);
	planes.p[1][0][0] = 0.0f;
	test_check("zero direction has no cube bound", !port_pixel_plan_near(&plan, &planes, -2, 3, -1, 4));
	plan.textures[0].any_level = 1;
	test_check("a flat stage accepting any level skips the bound", port_pixel_plan_near(&plan, &planes, -2, 3, -1, 4) == 1);
	planes.q[0] = 0.0f;
	test_check("the box needs positive reciprocal w", !port_pixel_plan_near(&plan, &planes, -2, 3, -1, 4));
}

int main(void)
{
	struct ramp_counts counts = {0};
#if PORT_CODE_HOST
	checked_code();
#endif
	saved_span();
	stage_bounds();
	bitmap_headers();
	picture_headers();
	port_own_passes(PORT_OWN_LEVELS, 1, check_ramp, &counts);
	test_check("depth ramp surfaces and mip levels", counts.ramps == 118 && !counts.wrong_stages);
	/* Count the passes in port_own_ramps in graphics_own.c. Air uses 0 to 6 doublings
	   and weather uses 0 to 7. Patches use 0 to 7 in the ordinary form and 1 to 7
	   in the near form, each with and without saved coverage. Sprites use 5 to 9
	   in the ordinary form and 1 to 9 in the near form.
	   Each case runs with the depth test on and off. That gives 118 passes.
	   Of these, 68 need more than three doublings and only eight need none. */
	test_check("first and final ramp doublings", counts.first_doubled == 68 && counts.last_doubled == 110);
	/* Stage 5 shifts twice from six doublings on and adds a copy from seven on.
	   Before counting both depth settings, 8 patch and 8 sprite cases shift twice.
	   Of those, 4 patch and 6 sprite cases also add a copy. */
	test_check("sprite and patch alpha at stage 5", counts.shifted_twice == 32 && counts.added == 20);
	queued_copy_ranges();
	source_bands();
	vertex_color();
	channel_rounding();
	check_channel_signs();
	texture_modes();
	check_lookup_modes();
	check_combiner_products();
	cube_projection();
	gray_reads();
	texture_slopes();
	texture_levels();
	test_check("no report yet", empty_row(0, D3DTSS_ADDRESSU));
	setenv("HALO2_PORT_PASSED_OVER", "1", 1);
	test_check("counting enabled", port_passed_read());
	port_passed_stage_state(0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
	test_check("no row beyond a table", empty_row(PORT_TEXTURE_STAGES, 0) && empty_row(0, PORT_TEXTURE_STATE_COUNT) &&
		empty_row(-1, PORT_RENDER_STATE_COUNT) && !empty_row(0, D3DTSS_ADDRESSU));
	printf("stages checked with %d depth ramps\n", counts.ramps);
	return test_done();
}
