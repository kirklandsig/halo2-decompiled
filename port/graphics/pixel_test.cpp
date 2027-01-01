/* port/graphics/pixel_test.cpp: tests of the pixel stage (graphics_pixel.c): textures, the game's pixel programs, the
   alpha test, the blend and the cull mode. Many draws are made as the game draws its loading text: with its built-in
   vertex program and its constants, each quad a fan of four corners (glyph in pixel_test.h).

   test.py runs it as it runs draw_test.cpp: on the headless device, on the Vulkan backend, there with the backend's
   check, and with the settings selected for this test that must change nothing. The frames, each in the header named:

       1 to 3    cleared, with an optional stippled quad before the first clear
       4, 5      text, textures of a few texels, blend modes and tests, every pixel known; text off the pixel
                 grid (pixel_test_text.h)
       6         draws over memory other draws have used (pixel_test_memory.h), then the depth test (pixel_test_depth.h)
       7         the texture stages (pixel_test_stages.h), shadow maps (pixel_test_shadow.h)
       8 to 11   random draws, the same from both paths except for host blend rounding (pixel_test_random.h) */

#include "test_drawing.h"

/* Some draws inspect only a few pixels. Check the size even when those pixels still match.
   Call through test_looks.h here so the read still waits for queued draws. */
static unsigned short_reads;
static unsigned read_pixel_frame(unsigned char *pixels, unsigned room)
{
	unsigned const got = port_backend_read_back_buffer(pixels, room);
	if (got != room)
		short_reads++;
	return got;
}

#undef port_backend_read_back_buffer
#define port_backend_read_back_buffer read_pixel_frame
#include "pixel_test_text.h"
#include "pixel_test_memory.h"
#include "pixel_test_depth.h"
#include "pixel_test_stages.h"
#include "pixel_test_random.h"
#undef port_backend_read_back_buffer

static bool open_device(void)
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(g_width, g_height);
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&g_device);
	if (!g_device)
		return false;
	char const *backend = port_backend_name();
	g_drawing = strncmp(backend, "vulkan", 6) == 0;
	g_checking = g_drawing && strstr(backend, "checked") != NULL;
	g_counting = g_drawing && port_vulkan_queries_precise() != 0;
	g_computing = g_drawing && port_vulkan_computes() != 0;
	printf("card counts %d computes %d\n", g_counting, g_computing);      /* card_tests.py reads this line */
	printf("backend %s\n", backend);
	g_expected = (DWORD *)malloc(g_width * g_height * 4);
	g_read = (unsigned char *)malloc(g_width * g_height * 4);
	for (DWORD i = 0; i < g_width * g_height; i++)
		g_expected[i] = 0;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
	D3DDevice_GetDepthStencilSurface(&g_depth);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	load_and_select_program(game_program);
	return true;
}

/* Create the font texture and fill it with two glyphs.
   Return false if the device cannot create the texture. Otherwise return true. */
static bool make_font(void)
{
	g_font = D3DDevice_CreateTexture2(256, 256, 1, 1, 0, (D3DFORMAT)LINEAR_A4R4G4B4, D3DRTYPE_TEXTURE);
	/* This check covers creation alone. The glyph writes below use the lock. */
	TEST_CHECK("pixel", "the font texture (256 x 256, format 0x1d) is made and locks", g_font != NULL);
	if (!g_font)
		return false;
	D3DTexture_LockRect(g_font, 0, &g_font_lock, NULL, 0);
	for (long y = 0; y < 12; y++)
		for (long x = 0; x < 10; x++)
			g_glyph[y * 10 + x] = glyph_opaque(x, y) ? 0xffff : 0x0fff;
	font_put(1, 1, 10, 12, g_glyph);
	/* a second glyph: four columns, their alphas 15, 10, 5 and 0 of 15 */
	WORD shades[12 * 4];
	for (long y = 0; y < 12; y++)
		for (long x = 0; x < 4; x++)
			shades[y * 4 + x] = (WORD)(((15 - 5 * x) << 12) | 0x0fff);
	font_put(13, 1, 4, 12, shades);
	D3DTexture_UnlockRect(g_font, 0);
	return true;
}

/* Draw a stippled quad with a shape no other draw in this test uses.
   This gives every later shape a different number from the one it gets without this draw.
   shape_tests.py asks for it with PIXEL_TEST_SHAPE_FIRST to test shapes saved between runs. The next clear removes
   the quad's pixels. */
static void draw_a_shape_of_its_own(void)
{
	static DWORD pattern[32];
	pattern[0] = 1;
	set_text_registers(1.0f, 1.0f);
	text_states();
	D3DDevice_SetStipple(pattern);
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 1);
	solid(0, 0, 64, 64, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);
}

/* Present three cleared frames. Each present exchanges the buffers' memory,
   so both have been cleared before the text draws. */
static void present_first_frames(void)
{
	for (int i = 0; i < 3; i++)
	{
		clear(0xff000000);
		present();
	}
}

static void check_counts(unsigned long blend_differences)
{
	unsigned long counts[PORT_BACKEND_COUNTS];
	port_backend_counts(counts);
	/* The host's blend unit can round a byte more than one step away in frame 10. */
	TEST_CHECK("pixel", "with the check, every presented frame's image was compared with the memory: none differed "
		"by more than one step in a byte (but frame 10 where the host device blends)",
		counts[PORT_BACKEND_FRAMES_CHECKED] == (g_checking ? (unsigned long)g_frames : 0) &&
		counts[PORT_BACKEND_FRAMES_DIFFERENT] <= (g_checking && !port_vulkan_blending_shapes() ? blend_differences : 0u));
}

/* Checks which draws the backend's pixel stage handles and how closely its frames match the software path's.
   A card that cannot count exactly leaves the visibility tests' counted draws to the software path.
   Only where the host device blends may the glyphs off the pixel grid differ by one step. */
static void check_pixel_stage(void)
{
	/* A lower bound alone. test_blend_modes draws five pairs of quads and draw_text_off_the_grid
	   draws twenty pairs of glyphs and one on the grid. Extra draws need no change here. */
	enum { MIN_BACKEND_DRAWS = 5 * 2 + 20 * 2 + 1 };
	unsigned long counts[PORT_VULKAN_PIXEL_COUNTS];
	unsigned long blending_shapes = port_vulkan_blending_shapes();
	port_vulkan_pixel_counts(counts);
	unsigned long left = counts[PORT_VKP_SHADER] + counts[PORT_VKP_TEXTURE] + counts[PORT_VKP_DEPTH] +
		counts[PORT_VKP_OTHER];
	/* Two shadow quads, seven casters with the color target over their depth buffer and one uncounted quad.
	   The two depth queries and the four quads in test_clipped_alpha_count need exact counts. */
	unsigned long const counted = 2 + 4;
	unsigned long const on_processor = g_counting ? 0 : counted;
	TEST_CHECK("pixel", g_drawing ? "the backend drew the shadow map, casters and visibility tests in the depth "
		"buffer's pass alone, leaving only counted draws to software on cards without exact queries" :
		"without the backend no draw goes through its pixel stage",
		g_drawing ? counts[PORT_VKP_DRAWN] >= MIN_BACKEND_DRAWS && left == on_processor &&
			counts[PORT_VKP_DEPTH_ONLY] == 2 + 7 + 1 + counted - on_processor :
			counts[PORT_VKP_DRAWN] == 0 && counts[PORT_VKP_DEPTH_ONLY] == 0);
	TEST_CHECK("pixel", "with the check, the frames one step apart in more than a few pixels: frame 5's alone "
		"where the host device blends, none where the shaders blend themselves; "
		"no depth buffer a depth step apart (the test's depths come out exact)",
		counts[PORT_VKP_FRAMES_ONE_STEP] == (g_checking && !blending_shapes ? 1u : 0u) &&
			g_last_frame_a_step_apart == (g_checking && !blending_shapes ? 5 : 0) &&
			counts[PORT_VKP_DEPTH_ONE_STEP] == 0);
	printf("backend pixel stage: %lu draws (%lu in the depth buffer's pass alone), %lu left to the software "
		"path, %lu texture images, %lu uploads, %lu pipelines; checked pixels one step apart %lu, "
		"two to four %lu, more %lu\n", counts[PORT_VKP_DRAWN], counts[PORT_VKP_DEPTH_ONLY], left,
		counts[PORT_VKP_TEXTURES_MADE], counts[PORT_VKP_UPLOADS], counts[PORT_VKP_PIPELINES],
		counts[PORT_VKP_NEAR], counts[PORT_VKP_SMALL], counts[PORT_VKP_FAR]);
}

/* Check that every shape of the pixel stage drawn has room in the backend's table and that no draw fails to
   generate or create its own shader module. A shape is what a draw's shaders depend on: the program's words,
   the texture modes, the alpha test, the depth mode. Each has a place in the table,
   and a shader where a draw made its pipeline itself. */
static void check_host_shaders(void)
{
	enum { SHAPES_DRAWN, SHADERS_REFUSED, SHAPES_OVER_CAPACITY, SHADER_COUNTS };
	unsigned long shaders[SHADER_COUNTS];
	port_vulkan_shader_counts(shaders);
	TEST_CHECK("pixel", g_drawing ? "every pixel stage shape drawn had room, and the host device refused no shader" :
		"without the backend no pixel stage shape is drawn on a host device",
		g_drawing ? shaders[SHAPES_DRAWN] > 0 && shaders[SHADERS_REFUSED] == 0 && shaders[SHAPES_OVER_CAPACITY] == 0 :
			shaders[SHAPES_DRAWN] == 0);
	printf("pixel stage shapes on the host device: %lu (shaders refused %lu)\n",
		shaders[SHAPES_DRAWN], shaders[SHADERS_REFUSED]);
}

/* The numbers test.py compares between runs (frame_tests.py's COUNTED and shape_tests.py), a line for each subject */
static void print_counts(void)
{
	unsigned long counts[5] = {0, 0, 0, 0, 0};
	unsigned long long textures[4] = {0, 0, 0, 0};
	printf("early depth shapes %lu\n", port_vulkan_depth_reading_shapes());
	/* the copies made in the software path's queue: of swizzled targets into rows, of frames for the frame file;
	   and with HALO2_PORT_SWIZZLED_QUEUE=check, those compared and those that differ */
	port_queued_copy_counts(counts);
	printf("queued copies %lu %lu %lu %lu\n", counts[0], counts[1], counts[2], counts[3]);
	/* the memory range waits for locks and the first-page waits for type 0 busy tests
	   With HALO2_PORT_RESOURCE_WAITS=check, the next counts give those compared and those that differ. */
	port_resource_wait_counts(counts);
	printf("resource waits %lu %lu %lu\n", counts[0], counts[1], counts[2]);
	unsigned long places[PORT_PLACES_COUNTS];
	port_target_places_counts(places);
	printf("places %lu %lu %lu %lu %lu\n", places[PORT_PLACES_DRAWS], places[PORT_PLACES_TRIANGLES],
		places[PORT_PLACES_SOFTWARE], places[PORT_PLACES_COMPARED], places[PORT_PLACES_DIFFERENT]);
	/* the shapes kept from run to run (port_vulkan_shapes_counts) */
	port_vulkan_shapes_counts(counts);
	printf("shapes %lu %lu %lu %lu %lu\n", counts[0], counts[1], counts[2], counts[3], counts[4]);
	printf("shaders written %lu\n", port_vulkan_shaders_written());
	/* the textures' images: made of bytes, made of four floats, the fillings of bytes, failed attempts to stage bytes;
	   then the images of fours and their fillings */
	port_vulkan_texture_byte_counts(textures);
	printf("texture bytes %llu %llu %llu %llu\n", textures[0], textures[1], textures[2], textures[3]);
	port_vulkan_texture_four_counts(textures);
	printf("texture fours %llu %llu\n", textures[0], textures[1]);
	/* whether first-lane reads are enabled for exact shaders, and the subgroup size if so */
	printf("first lane %d %lu\n", port_vulkan_first_lane(), port_vulkan_subgroup_lanes());
}

int main()
{
	if (!open_device())
	{
		printf("FAIL pixel no device\n");
		return 1;
	}
	if (!make_font())
		return test_end();
	if (getenv("PIXEL_TEST_SHAPE_FIRST"))
		draw_a_shape_of_its_own();
	present_first_frames();
	draw_flat_frame();
	draw_text_off_the_grid();
	test_target_read_as_texture();
	test_target_read_into_itself();
	test_depth_buffer_read_as_colors();
	test_color_target_over_depth_target();
	test_texture_written_between_draws();
	test_busy_test_marks_its_own_memory();
	test_lock_waits_for_the_draws();
	draw_depth_frame();
	draw_stage_frame();
	draw_large_triangles();
	draw_filtered_texels();
	unsigned long before[PORT_BACKEND_COUNTS], after[PORT_BACKEND_COUNTS];
	port_backend_counts(before);
	draw_blends();
	port_backend_counts(after);
	draw_texture_formats();
	TEST_CHECK("pixel", "every back buffer read returned a complete frame", short_reads == 0);
	check_counts(after[PORT_BACKEND_FRAMES_DIFFERENT] - before[PORT_BACKEND_FRAMES_DIFFERENT]);
	check_pixel_stage();
	check_host_shaders();
	D3DResource_Release(g_font);
	D3DResource_Release(g_back);
	D3DResource_Release(g_depth);
	D3DDevice_Release();
	test_window_line();
	print_counts();
	printf("done %d failures\n", test_failures);
	return test_end();
}
