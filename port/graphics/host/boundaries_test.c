/* port/graphics/host/boundaries_test.c checks boundary cases in the graphics device.
   Start at main for the tests in order. They cover minimum push buffer capacity,
   queue counter wraparound, where a vertex ends, which texture levels fit and
   when a queued draw must copy its inputs. They also check triangle strip winding,
   nonfinite vertex coordinates, visibility counts, the bounds for texture
   level 0, depth blocks, final
   combiner inputs and the shader's constant tables. */
#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>

#include "../graphics_draw_internal.h"
#include "../graphics_plan.h"
#include "../graphics_queue.h"
#include "../graphics_visibility.h"
#include "../graphics_frames.h"
#include "../graphics_raster_internal.h"
#include "../graphics_shader_internal.h"

#define TEST_NAME "boundaries"
#include "host_test.h"

PORT_GFX_CALL(D3DDevice_EndVisibilityTest);
PORT_GFX_CALL(D3DDevice_GetVisibilityTestResult);
PORT_GFX_CALL(D3DDevice_CreateTexture2);
PORT_GFX_CALL(D3DTexture_GetSurfaceLevel2);
PORT_GFX_CALL(D3DResource_Release);
PORT_GFX_CALL(D3DResource_BlockUntilNotBusy);

/* A small request still leaves room for two segments and the slack past the limit. */
static void push_capacity(void)
{
	struct port_device_words device = {0};
	DWORD const segment_words = port_push_segment_size / sizeof(DWORD);
	port_graphics.device = (BYTE *)&device;
	port_graphics.push_buffer_size = sizeof(DWORD);
	test_check("smallest push buffer", port_push_create() &&
		port_graphics.push_words == 2 * segment_words + 4 * PORT_PUSH_SLACK_WORDS);
	port_push_destroy();
	port_graphics.push_buffer_size = 0;
	port_graphics.device = NULL;
	port_push_resync();
}

/* Only the last word of register zero ends a vertex in the register methods.
   An inline vertex instead ends with the last active attribute. */
static void push_vertices(void)
{
	enum { PUSH_VERTEX_4F = 0x1a00, PUSH_VERTEX_2F = 0x1880, PUSH_VERTEX_4UB = 0x1940 };
	enum { words = 4 * PORT_VERTEX_REGISTERS };
	struct port_attribute_entry table[PORT_VERTEX_REGISTERS] = {0};
	DWORD const registers[] = {
		D3DPUSH_ENCODE(PUSH_VERTEX_4F, 4), 0, 0, 0, 0,
		D3DPUSH_ENCODE(PUSH_VERTEX_2F, 2), 0, 0,
		D3DPUSH_ENCODE(PUSH_VERTEX_4UB, 2), 0, 0xff807f01u
	};
	DWORD array[words] = { D3DPUSH_ENCODE(D3DPUSH_INLINE_ARRAY, words - 1) | D3DPUSH_NOINCREMENT_FLAG };
	DWORD const last[] = { D3DPUSH_ENCODE(D3DPUSH_INLINE_ARRAY, 1), 0x3f800000 };
	DWORD const end[] = { D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1), 0 };
	unsigned long before = port_graphics.vertices;
	unsigned i;
	port_push_words(registers, sizeof(registers) / sizeof(registers[0]));
	test_check("three register methods end three vertices", port_graphics.vertices == before + 3);
	test_check("packed bytes fill the next register low byte first",
		port_graphics.vertex_registers[1][0] == 1.0f / 255.0f && port_graphics.vertex_registers[1][1] == 127.0f / 255.0f &&
		port_graphics.vertex_registers[1][2] == 128.0f / 255.0f && port_graphics.vertex_registers[1][3] == 1.0f);
	for (i = 0; i < PORT_VERTEX_REGISTERS; i++)
		table[i].format = (4 << 4) | PORT_ATTRIBUTE_FLOATS;
	port_inline_attributes(table);
	port_push_words(array, words);
	test_check("one word short of a full vertex", port_graphics.vertices == before + 3);
	port_push_words(last, 2);
	test_check("the last word completes the vertex", port_graphics.vertices == before + 4 &&
		port_graphics.vertex_registers[PORT_VERTEX_REGISTERS - 1][3] == 1.0f);
	port_push_words(array, words);
	port_push_words(end, 2);
	port_push_words(last, 2);
	test_check("ending the draw discards an incomplete vertex", port_graphics.vertices == before + 4);
	port_push_words(array, words);
	test_check("a new vertex starts with the first word after the end", port_graphics.vertices == before + 5);
	port_attributes = NULL;
}

/* Check the level counts and sizes of new textures, and that a swizzled width
   that is no power of two is refused. Height and width bound the level count
   even when a volume is deeper. In the format word (graphics_core.h) bits 16
   to 19 hold the level count and bits 20 to 31 the base 2 logarithms of
   width, height and depth. */
static void dimensions(void)
{
	struct D3DTexture *texture = port_D3DDevice_CreateTexture2(8, 2, 1, 0, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	struct D3DSurface *surface = texture ? port_D3DTexture_GetSurfaceLevel2(texture, 1) : NULL;
	test_check("all levels of an eight by two texture", texture && ((texture->Format >> 16) & 15) == 4);
	test_check("the second level is four by one", surface && ((surface->Format >> 20) & 255) == 2);
	port_D3DResource_Release((struct D3DResource *)surface);
	port_D3DResource_Release((struct D3DResource *)texture);
	texture = port_D3DDevice_CreateTexture2(2, 8, 16, 9, 0, D3DFMT_A8R8G8B8, D3DRTYPE_VOLUMETEXTURE);
	test_check("volume level count limited by height", texture && ((texture->Format >> 16) & 15) == 4);
	port_D3DResource_Release((struct D3DResource *)texture);
	texture = port_D3DDevice_CreateTexture2(4096, 1, 1, ~0u, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	test_check("the widest texture has at most thirteen levels", texture && ((texture->Format >> 16) & 15) == 13);
	port_D3DResource_Release((struct D3DResource *)texture);
	test_check("a swizzled width must be a power of two",
		!port_D3DDevice_CreateTexture2(3, 1, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE));
}

/* Move the same packed 4 by 4 texture toward the end of memory. A cached
   layout must still drop any level whose last byte no longer fits. */
static void packed_levels(void)
{
	struct D3DTexture texture = {0};
	struct D3DPalette palette = {0};
	struct port_sampler s;
	texture.Format = PORT_FORMAT_BASE | (2u << 4) | (D3DFMT_A8R8G8B8 << 8) | (3u << 16) | (2u << 20) | (2u << 24);
	port_graphics.textures[0] = (struct D3DBaseTexture *)&texture;
	texture.Data = PORT_VIDEO_PHYSICAL_END - (16 + 4 + 1) * sizeof(D3DCOLOR);
	port_sampler_setup(0, &s, 0);
	test_check("all three packed levels fit", s.on && s.mip_levels == 3 && s.mips[1].offset == 64 &&
		s.mips[2].offset == 80 && s.mips[2].size == 4);
	test_check("the sampler keeps the header format", s.format == D3DFMT_A8R8G8B8);
	port_sampler_setup(0, &s, PORT_IMAGE_CUBE);
	test_check("a cube read repeats the flat image on all six faces",
		s.on && s.cube && !s.face_bytes && s.mip_levels == 3);
	texture.Format |= PORT_FORMAT_CUBEMAP;
	port_sampler_setup(0, &s, PORT_IMAGE_CUBE);
	test_check("one image cannot hold six separate faces", !s.on);
	texture.Format &= ~PORT_FORMAT_CUBEMAP;
	texture.Data++;
	port_sampler_setup(0, &s, 0);
	test_check("the last level falls short by one byte", s.on && s.mip_levels == 2 && !s.mips[2].size);
	texture.Data = PORT_VIDEO_PHYSICAL_END - 63;
	port_sampler_setup(0, &s, 0);
	test_check("the first level falls short by one byte", !s.on);
	test_check("a short first level leaves the format unset", !s.format);

	/* A packed cube with a zero level count still has six full-size faces.
	   The 64-byte faces start 128 bytes apart. */
	texture.Format = PORT_FORMAT_BASE | PORT_FORMAT_CUBEMAP | (2u << 4) | (D3DFMT_A8R8G8B8 << 8) |
		(2u << 20) | (2u << 24);
	texture.Data = PORT_VIDEO_PHYSICAL_END - 5 * 128 - 64;
	port_sampler_setup(0, &s, PORT_IMAGE_CUBE);
	test_check("the sixth face fits exactly with a zero level count",
		s.on && s.cube && s.face_bytes == 128 && s.mip_levels == 1 && !s.levels);
	texture.Data++;
	port_sampler_setup(0, &s, PORT_IMAGE_CUBE);
	test_check("the sixth face falls short by one byte", !s.on);

	/* Even a flat read needs the whole swizzled volume because its two slices interleave. */
	texture.Format = PORT_FORMAT_BASE | (3u << 4) | (D3DFMT_A8R8G8B8 << 8) |
		(1u << 16) | (2u << 20) | (2u << 24) | (1u << 28);
	texture.Data = PORT_VIDEO_PHYSICAL_END - 128;
	port_sampler_setup(0, &s, PORT_IMAGE_VOLUME);
	test_check("both volume slices fit exactly", s.on && s.volume && s.depth == 2 && s.slice == 64 && s.size == 128);
	texture.Data++;
	port_sampler_setup(0, &s, PORT_IMAGE_FLAT);
	test_check("reading just the first slice still needs both slices", !s.on);
	texture.Data = 0xfffffff0u;
	port_sampler_setup(0, &s, PORT_IMAGE_VOLUME);
	test_check("a wrapped end address cannot make the volume fit", !s.on);

	/* A one-texel indexed texture can still address the last palette entry. */
	texture.Format = PORT_FORMAT_BASE | (2u << 4) | (0x0bu << 8) | (1u << 16);
	texture.Data = PORT_VIDEO_PHYSICAL_START;
	port_graphics.palettes[0] = &palette;
	palette.Data = PORT_VIDEO_PHYSICAL_END - PORT_PALETTE_ENTRIES * sizeof(D3DCOLOR);
	port_sampler_setup(0, &s, 0);
	test_check("the last palette entry fits exactly", s.on && s.palette);
	palette.Data++;
	port_sampler_setup(0, &s, 0);
	test_check("the last palette entry falls short by one byte", s.on && !s.palette);
	port_graphics.palettes[0] = NULL;
	port_graphics.textures[0] = NULL;
}

/* Return 1 if the queue saves the input as expected. It must copy the input
   exactly when copied is 1 and preserve both the bytes and the offset
   within a video memory page. A degenerate triangle lets us inspect the saved
   input without changing a pixel. */
static int saved_input(struct port_target const *target, struct port_pixel_state *pixel, DWORD mask, int copied)
{
	struct port_triangle triangle = {0};
	unsigned long number = port_raster_queued_count;
	struct port_sampler const *s = &pixel->samplers[0];
	BYTE const *saved;
	port_raster(target, &triangle, 1, 0, 0, target->width, target->height, mask, pixel);
	port_raster_finish();
	if (port_raster_queued_count != number + 1)
		return 0;
	saved = port_raster_queue[number % PORT_RASTER_QUEUE_DRAWS].pixel.samplers[0].bits;
	return saved && (saved != s->bits) == copied &&
		(uintptr_t)saved % PORT_VIDEO_PAGE == (uintptr_t)s->bits % PORT_VIDEO_PAGE &&
		memcmp(saved, s->bits, s->size) == 0;
}

/* Check waits for some memory alone, with the last write to the first range just before the queue number wraps.
   Check port_raster_unused before and after the first draws too. It returns 1 only until then, so main calls this
   before any other test that draws. */
static void queued_ranges(void)
{
	DWORD first = 0, second = 0;
	struct port_target target = { .bits = (BYTE *)&first, .pitch = sizeof(first), .width = 1, .height = 1 };
	/* Give every worker slot a previous draw before a ticket can be zero. */
	port_raster_number_from(~0ul - 1 - PORT_RASTER_QUEUE_DRAWS);
	port_raster_finish();
	test_check("the device has nothing to wait for before the first draw in the memory", port_raster_unused());
	for (unsigned i = 0; i < PORT_RASTER_QUEUE_DRAWS; i++)
		if (!port_raster_clear(&target, 0, 0, 1, 1, ~0u, 0))
			break;
	port_raster_finish();
	test_check("and has from then on", !port_raster_unused());
	test_check("queue two writes to the same range", port_raster_clear(&target, 0, 0, 1, 1, ~0u, 1) &&
		port_raster_clear(&target, 0, 0, 1, 1, ~0u, 2));
	target.bits = (BYTE *)&second;
	test_check("queue a write past the wrap", port_raster_clear(&target, 0, 0, 1, 1, ~0u, 3) && port_raster_queued_count == 1);
	port_raster_wait_memory(&first, sizeof(first));
	test_check("wait through the last matching write", first == 2);
	port_raster_wait_memory(&second, sizeof(second));
	test_check("the following write also completes", second == 3);
	port_raster_finish();
}

/* Check that BlockOnResource and BlockUntilNotBusy wait for all draws and
   advance the memory epoch. A null or empty memory range also waits for all
   draws. Then check that the queue copies a texture from the color or depth
   buffer only when the draw can write to that buffer. */
static void queued_inputs(void)
{
	DWORD color[4] = {0}, depth[4] = {1, 2, 3, 4};
	struct port_target target = { .bits = (BYTE *)color, .pitch = sizeof(color), .width = 4, .height = 1 };
	struct port_pixel_state pixel = {0};
	struct port_step_counts before, after;
	unsigned long epoch = port_memory_epoch;
	port_raster_wait_counts(&before);
	port_BlockOnResource(NULL);
	port_D3DResource_BlockUntilNotBusy(NULL);
	port_raster_wait_counts(&after);
	test_check("both blocking calls wait and advance the epoch",
		after.waits[PORT_STEP_BLOCK] == before.waits[PORT_STEP_BLOCK] + 2 && port_memory_epoch == epoch + 2);
	test_check("queue a clear", port_raster_clear(&target, 0, 0, 4, 1, ~0u, 7));
	port_raster_wait_memory(NULL, 1);
	test_check("a null range waits for the clear", color[3] == 7);
	test_check("queue another clear", port_raster_clear(&target, 0, 0, 4, 1, ~0u, 9));
	port_raster_wait_memory(color, 0);
	test_check("an empty range waits for the clear", color[0] == 9);
	pixel.counts = &port_pixel_counts;
	pixel.depth = 1;
	pixel.depth_bits = (BYTE *)depth;
	pixel.depth_width = 4;
	pixel.depth_height = 1;
	pixel.depth_pitch = sizeof(depth);
	pixel.samplers[0].on = 1;
	pixel.samplers[0].size = sizeof(color);
	pixel.samplers[0].bits = (BYTE *)color;
	test_check("masked color stays in place", saved_input(&target, &pixel, 0, 0));
	test_check("color to be written is copied", saved_input(&target, &pixel, ~0u, 1));
	pixel.samplers[0].bits = (BYTE *)depth;
	test_check("read-only depth stays in place", saved_input(&target, &pixel, ~0u, 0));
	pixel.writes_depth = 1;
	test_check("writable depth is copied", saved_input(&target, &pixel, 0, 1));
	pixel.depth = 0;
	pixel.stencil = 1;
	test_check("stencil alone needs the depth copy", saved_input(&target, &pixel, 0, 1));
}

/* Check a group of four strip triangles and its tail, then force a fallback at each coordinate. */
static void strip_corners(void)
{
	struct port_vertex_out vertices[8] = {0};
	struct port_pixel_state pixel = {0};
	struct port_named_triangles named;
	DWORD const rectangle[4] = { 0, 0, 32, 32 };
	unsigned const expected[][3] = { {0,1,2}, {2,1,3}, {2,3,4}, {4,3,5}, {4,5,6}, {6,5,7} };
	unsigned i, k;
	int fallback = 1;
	pixel.depth = D3DZB_USEW;
	for (i = 0; i < 8; i++)
	{
		vertices[i].x = (float)(i / 2);
		vertices[i].y = (float)(i % 2);
		vertices[i].w = 2.0f;
	}
	test_check("the strip keeps its winding through the last two triangles",
		port_assemble_named(D3DPT_TRIANGLESTRIP, vertices, 8, 8, NULL, 8, &pixel, 0, rectangle, &named) &&
		named.count == 6 && !memcmp(named.corners, expected, sizeof(expected)));
	for (i = 0; i < 3; i++)
	{
		float *parts[] = { &vertices[i].x, &vertices[i].y, &vertices[i].z, &vertices[i].w };
		for (k = 0; k < 4; k++)
		{
			float const saved = *parts[k];
			*parts[k] = NAN;
			fallback &= !port_assemble_named(D3DPT_TRIANGLELIST, vertices, 3, 8, NULL, 3, &pixel, 0, rectangle, &named);
			*parts[k] = saved;
		}
	}
	test_check("a nonfinite coordinate at any corner gives depth on w back to ordinary assembly", fallback);
}

/* End a counted draw and a skipped one. Read the count and frame independently. */
static void visibility_results(void)
{
	UINT pixels = 0;
	ULONGLONG frame = 0;
	port_visibility_enable(1);
	test_check("no serial before the first clear", !port_visibility_serial());
	port_visibility_clear(1);
	port_visibility_enable(1);
	port_visibility_software(7, 1);
	port_graphics.swaps = 4;
	test_check("a drawn test stops counting", port_visibility_serial() &&
		port_D3DDevice_EndVisibilityTest(0) == S_OK && !port_visibility_serial());
	port_graphics.swaps++;
	test_check("the fast reader returns either part of the stored result",
		port_visibility_counted(0, &pixels, NULL) && pixels == 7 && port_visibility_counted(0, NULL, &frame) && frame == 4);
	pixels = 0;
	frame = 0;
	test_check("the regular reader returns either part of the stored result",
		port_D3DDevice_GetVisibilityTestResult(0, &pixels, NULL) == S_OK && pixels == 7 &&
		port_D3DDevice_GetVisibilityTestResult(0, NULL, &frame) == S_OK && frame == 4);
	port_frame_left_out = 1;
	port_visibility_clear(1);
	port_visibility_enable(1);
	test_check("a skipped test stops counting and uses the same slot's last count with the current frame",
		port_D3DDevice_EndVisibilityTest(1) == S_OK && !port_visibility_serial() &&
		!port_visibility_counted(1, &pixels, &frame) &&
		port_D3DDevice_GetVisibilityTestResult(1, &pixels, &frame) == S_OK && pixels == 7 && frame == 5);
	port_frame_left_out = 0;
}

/* A bad index must leave both the current test and the caller's output intact. */
static void visibility_indices(void)
{
	DWORD const last = PORT_VISIBILITY_TESTS - 1;
	UINT pixels = 17;
	ULONGLONG frame = 23;
	unsigned long serial;
	port_visibility_clear(1);
	port_visibility_enable(1);
	serial = port_visibility_serial();
	port_visibility_software(3, 1);
	port_visibility_query_made(serial);
	test_check("ending past the last index leaves the count open",
		port_D3DDevice_EndVisibilityTest(last + 1) == E_FAIL && port_visibility_serial() == serial);
	test_check("reading past the last index leaves both outputs untouched",
		port_D3DDevice_GetVisibilityTestResult(last + 1, &pixels, &frame) == E_FAIL && pixels == 17 && frame == 23);
	test_check("the last index takes the count with a query still out",
		port_D3DDevice_EndVisibilityTest(last) == S_OK && !port_visibility_counted(last, &pixels, &frame));
	port_visibility_clear(1);
	port_visibility_enable(1);
	port_visibility_query_read(serial, 5);
	test_check("the late count goes to the old test after a clear",
		port_D3DDevice_GetVisibilityTestResult(last, &pixels, &frame) == S_OK && pixels == 8 && frame == port_graphics.swaps);
	test_check("the new test starts with no pixels or pending queries",
		port_D3DDevice_EndVisibilityTest(last) == S_OK && port_visibility_counted(last, &pixels, NULL) && !pixels);
}

/* A negative slope can rule out level zero just as a positive one can. */
static void level_magnitudes(void)
{
	static struct port_pixel_plan plan;
	struct port_lod_planes planes = {0};
	enum { FLAT_STAGE_BIT = 1 << 0, CUBE_STAGE_BIT = 1 << 1 };
	int axis, sign, good = 1;
	planes.q[0] = 1.0f;
	planes.stages = FLAT_STAGE_BIT;
	planes.needs = plan.cube_lods = CUBE_STAGE_BIT;
	planes.p[1][2][0] = 1.0f;
	plan.textures[0].near_most = plan.textures[1].near_most = 1.0f;
	plan.textures[0].numbers[PORT_LOD_U_SCALE] = 1.0f;
	plan.textures[1].numbers[PORT_LOD_U_SCALE] = 2.0f;
	for (axis = 1; axis <= 2; axis++)
		for (sign = -1; sign <= 1; sign += 2)
		{
			planes.p[0][0][axis] = planes.p[1][0][axis] = sign * 0.25f;
			good &= port_pixel_plan_near(&plan, &planes, 0, 1, 0, 1) == (FLAT_STAGE_BIT | CUBE_STAGE_BIT << PORT_LOD_NEAR_CUBES);
			planes.p[0][0][axis] = planes.p[1][0][axis] = sign * 2.0f;
			good &= !port_pixel_plan_near(&plan, &planes, 0, 1, 0, 1);
			planes.p[0][0][axis] = planes.p[1][0][axis] = 0.0f;
		}
	test_check("flat and cube level bounds use the magnitude on both axes", good);
}

/* One depth word of 0x80000000 among nearer ones must keep its block visible,
   wherever it lies in an eight-pixel row. The plane lies at that depth. As a
   signed number the word is negative, so a signed comparison would take it for
   the nearest. Without such a word the block is hidden. */
static void depth_blocks(void)
{
	DWORD depth[2][8];
	struct port_pixel_state pixel = {0};
	float const plane[5] = { 1.0f / 0x800000 };
	int i, good = 1;
	pixel.depth_bits = (BYTE *)depth;
	pixel.depth_pitch = sizeof(depth[0]);
	pixel.depth_width = 8;
	pixel.depth_height = 2;
	for (i = -1; i < 16; i++)
	{
		long box[4] = { 0, 7, 0, 1 };
		memset(depth, 0x7f, sizeof(depth));
		if (i >= 0)
			depth[i / 8][i % 8] = 0x80000000u;
		port_raster_coarse_begin(0);
		good &= port_raster_coarse_box(&pixel, 0, 1, plane, box, 1) == (i >= 0);
	}
	test_check("the farthest depth in any lane keeps a block visible", good);
}

/* The final color for every choice of the sum's three flags: V1 inverted, R0 inverted, the sum held to 1.
   The final stage makes A*B + (1-A)*C + D. A is one less the alpha of E times F, which is zero, so A is one. B is the sum of V1
   and R0 as the flags have them, C is zero, and so is D, the sum's own alpha. That leaves the sum, which the stage holds to
   the range from 0 to 1 at its end whatever the flags say. */
static void final_sum(void)
{
	static struct port_pixel_plan plan;
	enum
	{
		INVERTED = 1 << 5,
		A = INVERTED | PORT_INPUT_ALPHA | PORT_REG_EF, B = PORT_REG_V1R0, C = PORT_REG_ZERO,
		D = PORT_INPUT_ALPHA | PORT_REG_V1R0,
		EVERY_FLAG = PORT_FINAL_INVERT_R0 | PORT_FINAL_INVERT_V1 | PORT_FINAL_CLAMP_SUM
	};
	struct port_pixel_state state = {0};
	port_vec pixel[PORT_PLAN_SLOTS] = {0}, span[PORT_PLAN_SLOTS][4] = {0}, out[4];
	float combined[4];
	unsigned flags;
	int good = 1;
	state.definition.PSFinalCombinerInputsABCD = (DWORD)A << 24 | B << 16 | C << 8 | D;
	pixel[PORT_REG_V1] = span[PORT_REG_V1][0] = port_vsplat(0.75f);
	pixel[PORT_REG_R0] = span[PORT_REG_R0][0] = port_vsplat(0.375f);
	for (flags = 0; flags <= EVERY_FLAG; flags += PORT_FINAL_INVERT_R0)
	{
		float expected = (flags & PORT_FINAL_INVERT_V1 ? 0.25f : 0.75f) + (flags & PORT_FINAL_INVERT_R0 ? 0.625f : 0.375f);
		state.definition.PSFinalCombinerInputsEFG = flags;
		port_plan_program_of(&plan, &state);
		port_plan_combine(&plan, pixel, combined);
		port_span_combine(&plan, span, out);
		good &= plan.final_known[PORT_FINAL_A] && plan.final_known[PORT_FINAL_D] && plan.needs_sum &&
			combined[0] == (expected > 1 ? 1 : expected) && out[0][0] == combined[0];
	}
	test_check("both layouts invert each source before adding and precompute the two zero alphas", good);
}

/* At capacity a repeated constant must still succeed. Only a new value fails the module. */
static void shader_constants(void)
{
	struct port_spirv s;
	uint32_t positive, negative, integer, index, *words;
	size_t count = 0;
	int i;
	port_spirv_start(&s);
	positive = port_const_f(&s, 0.0f);
	negative = port_const_f(&s, -0.0f);
	integer = port_const_bits(&s, 0);
	test_check("the two floating zeros and integer zero have separate IDs",
		positive && negative && integer && positive != negative && positive != integer && negative != integer);
	for (i = 2; i < PORT_SHADER_FLOATS; i++)
		port_const_f(&s, (float)i);
	test_check("the last free float slot was used and negative zero still matches",
		!s.failed && s.constants == PORT_SHADER_FLOATS && port_const_f(&s, -0.0f) == negative);
	test_check("one more float fails", !port_const_f(&s, 1.0f) && s.failed);
	words = port_spirv_finish(&s, &count);
	test_check("no partial module after float overflow", !words && !count);
	free(words);

	port_spirv_start(&s);
	index = port_const_int(&s, -1);
	for (i = 1; i < PORT_SHADER_INTS; i++)
		port_const_bits(&s, i);
	test_check("a negative index reuses its ID in the full integer table",
		!s.failed && s.ints == PORT_SHADER_INTS && index && port_const_bits(&s, ~0u) == index);
	test_check("direct indices still fit when the integer table is full", port_const_int(&s, 0) && !s.failed);
	test_check("one more ordinary integer fails", !port_const_bits(&s, 0) && s.failed);
	words = port_spirv_finish(&s, &count);
	test_check("no partial module after integer overflow", !words && !count);
	free(words);
}

int main(void)
{
	setenv("HALO2_PORT_RASTER_THREADS", "2", 1);
	setenv("HALO2_PORT_RASTER_QUEUE", "check", 1);
	setenv("HALO2_PORT_PIXEL_LEVELS", "check", 1);
	push_capacity();
	queued_ranges();
	push_vertices();
	dimensions();
	packed_levels();
	queued_inputs();
	strip_corners();
	visibility_results();
	visibility_indices();
	level_magnitudes();
	depth_blocks();
	final_sum();
	shader_constants();
	printf("boundaries checked %d\n", test_checks);
	return test_done();
}
