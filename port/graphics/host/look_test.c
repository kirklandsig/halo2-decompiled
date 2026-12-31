/* Test the look key through the device with python3 -B port/graphics/test.py --look.
   card_tests.py builds the scene as C++ and compares the two runs.

   Test graphics_look.c and HALO2_PORT_LOOK_KEY in window_player.c without
   a window or driver. Start at main. test_key leaves two requests for
   test_layers and test_target. check_log checks all ten reports in the
   combined stderr log.

   Run with python3 -B port/small_tests.py look_test or, with the layer headers ready,

   out=build/port/graphics
   clang -std=gnu99 -O2 -Wno-ignored-attributes -I$out/layer/platform -ffunction-sections -fdata-sections \
       port/graphics/host/look_test.c port/graphics/graphics_look.c port/graphics/graphics_files.c \
       port/graphics/graphics_planes.c port/graphics/graphics_triangles_cut.c port/graphics/graphics_pixel.c \
       port/graphics/graphics_samplers.c port/graphics/graphics_texel_reads.c port/window/window_map.c \
       port/window/window.c -Wl,--gc-sections -lpthread -lm -o build/look_test && build/look_test
*/

enum { F9_KEY = 66 };

#ifdef __cplusplus
/* The 64-bit device tests use the game's C++ calls. The C build below
   tests individual reports with stand-ins and needs no device. */
#include "../test_drawing.h"
#include "../graphics_look.h"

extern "C" void port_window_player_ask(void);
extern "C" void port_window_on_key(unsigned key, int down);

struct target_record
{
	unsigned char prefix[LOOK_TEXTURE_HEADER];
	D3DTexture texture;
	unsigned char rest[LOOK_TARGET_SIZE - LOOK_TEXTURE_HEADER - sizeof(D3DTexture)];
};
static_assert(sizeof(target_record) == LOOK_TARGET_SIZE, "render target size");
target_record targets[LOOK_TARGET_COUNT] __asm__("?g_render_targets@@3PAUs_render_target@@A");

int main(void)
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(640, 480);
	D3DDevice *device = NULL;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, &device);
	if (!device)
		return 1;
	if (!port_vulkan_on())
	{
		D3DDevice_Release();
		return 77;
	}

	/* A press during the first frame asks for the whole of the second. */
	port_window_player_ask();
	port_window_on_key(F9_KEY, 1);
	port_window_on_key(F9_KEY, 0);
	D3DDevice_Swap(0);
	port_calls_finish();

	/* Both paths must recognize the screen copy by its original header,
	   even when the drawing thread has a copy of that header. */
	D3DTexture *texture = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	if (!texture)
		return 1;
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	memset(locked.pBits, 0xff, 4 * 4 * sizeof(DWORD));
	D3DTexture_UnlockRect(texture, 0);
	D3DTexture *copy = &targets[LOOK_SCREEN_COPY].texture;
	*copy = *texture;
	set_viewport(0, 0, 640, 480);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0, 1, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	load_own_program(texture_program, 1);
	set_window_constants(640, 480, DEPTH_STEPS);
	stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
	D3DPIXELSHADERDEF program;
	show_register(&program, MODE_FLAT, FIRST_TEXTURE_REGISTER);
	D3DDevice_SetTexture(0, copy);
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	D3DDevice_SetVertexData4f(texture_program[0].from, .5f, .5f, 0, 1);
	set_window_vertex(160, 120, .5f, 1);
	set_window_vertex(480, 120, .5f, 1);
	set_window_vertex(320, 360, .5f, 1);
	D3DDevice_End();
	printf("queued %d\n", !!port_calls_away);
	D3DDevice_Swap(0);
	port_calls_finish();
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(texture);
	D3DDevice_Release();

	return test_end();
}

#else

#include <assert.h>
#include <unistd.h>

#include "../graphics_look.h"
#include "../graphics_plan.h"
#include "../graphics_program_internal.h"
#include "../../window/window_player.c"

enum { VIEWPORT_SCALE = 10 };
enum { PAIR_FORMAT = 0x28, ALL_SIGNED = 0xf };
enum { FLOAT_HALF = 0x3f000000, FLOAT_ONE = 0x3f800000 };

struct port_graphics_state port_graphics;
DWORD port_program_memory[PORT_PROGRAM_SLOTS][4], port_program_loaded, port_program_start;
DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];
DWORD D3D__TextureState[PORT_TEXTURE_STAGES][32];
int port_frame_left_out;
unsigned char targets[LOOK_TARGET_COUNT][LOOK_TARGET_SIZE] __asm__("?g_render_targets@@3PAUs_render_target@@A");
static struct D3DBaseTexture queued;

/* The second thread has a copy of the second screen texture's header. */
void const *port_calls_header_of(void const *header)
{
	return header == &queued ? &targets[LOOK_SECOND_SCREEN_COPY][LOOK_TEXTURE_HEADER] : header;
}

int port_gamepad_state_read(int port) { return 0; }

static struct port_target const screen = {.physical = 1, .width = 8, .height = 8, .pitch = 32};
static struct port_target const other = {.physical = 2, .width = 4, .height = 4, .pitch = 16, .swizzled = 1};
static struct port_pixel_state pixel;
static char checksums[80];
static struct port_triangle const flat = {
	.x = {0, 10, 5}, .y = {0, 0, 10}, .z = {7, 7, 7}, .w = {1, 1, 1}
};

static void draw(struct port_target const *target, struct port_triangle const *triangles, unsigned count)
{
	struct port_triangle_list list = {.triangles = triangles, .count = count};
	DWORD rectangle[4] = {0, 0, target->width, target->height};
	if (port_look_active)
		port_look_draw(target, &list, rectangle, 0x00ffffff, &pixel);
}

static void present(void)
{
	port_look_present(port_window_look_presses(), !port_frame_left_out);
	port_graphics.swaps++;
}

static void press(void)
{
	port_window_key(F9_KEY, 1, 0);
	port_window_key(F9_KEY, 0, 0);
}

static void test_key(void)
{
	unsetenv("HALO2_PORT_LOOK_KEY");
	port_window_player_ask();
	press();
	present();
	assert(!port_look_active && port_window_player.presses[F9_KEY].waiting);
	port_window_let_go();
	setenv("HALO2_PORT_LOOK_KEY", "f9", 1);
	setenv("HALO2_PORT_WINDOW_FULLSCREEN_KEY", "f9", 1);
	port_window_player_ask();
	press();
	port_window_key(F9_KEY, 1, 0);
	port_window_key(F9_KEY, 1, 0);
	assert(port_window_look_presses() == 2 && !port_window_player.presses[F9_KEY].held &&
		!port_window_player.presses[F9_KEY].waiting && !port_window_player_switches());
	draw(&screen, &flat, 1); /* The frame in progress does not count. */
	present();
	assert(port_look_active);
	port_window_key(F9_KEY, 1, 0);
	port_window_key(F9_KEY, 0, 0);
	assert(port_window_look_presses() == 2);
	port_frame_left_out = 1;
	draw(&other, &flat, 1);
	present();
	port_frame_left_out = 0;
	present(); /* No draws at all. */
	assert(port_look_active);
}

/* The two halves meet at the center. Only the one with the left
   edge there draws it. Give that triangle by its vertex numbers. */
static void test_layers(void)
{
	struct port_triangle miss = {.x = {0, 1, 0}, .y = {0, 0, 1}};
	struct port_triangle lower = {.x = {0, 8, 0}, .y = {0, 8, 8}};
	struct port_vertex_out corners[] = {{.x = 0, .y = 0}, {.x = 8, .y = 0}, {.x = 8, .y = 8}};
	unsigned const order[][3] = {{2, 1, 0}};
	struct port_triangle_list list = {NULL, corners, order, 1, 3};
	DWORD rectangle[4] = {0, 0, 8, 8};
	draw(&screen, &miss, 1);
	draw(&screen, &flat, 1);
	draw(&screen, &lower, 1);
	/* A read-only layer without color writes. The pixel stage has relaxed
	   EQUAL and replaced stage 1's alpha kill with a test against zero. */
	D3D__RenderState[D3DRS_ZFUNC] = D3DCMP_EQUAL;
	D3D__RenderState[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
	D3D__RenderState[D3DRS_ALPHAREF] = 17;
	D3D__TextureState[1][D3DTSS_ALPHAKILL] = 4;
	D3D__TextureState[2][D3DTSS_ALPHAKILL] = 4; /* No sampler on this stage. */
	port_graphics.textures[0] = (void *)&targets[LOOK_SCREEN_COPY][LOOK_TEXTURE_HEADER];
	port_graphics.textures[1] = &queued;
	port_graphics.pixel_shader_program.PSTextureModes = PORT_MODE_FLAT | (PORT_MODE_FLAT << 5);
	pixel.program = 1;
	pixel.depth = D3DZB_USEW;
	pixel.depth_function = D3DCMP_LESSEQUAL;
	pixel.alpha_test = 1;
	pixel.alpha_function = D3DCMP_GREATER;
	pixel.samplers[0].on = pixel.samplers[1].on = 1;
	pixel.texture_modes[0] = pixel.texture_modes[1] = PORT_MODE_FLAT;
	port_look_draw(&screen, &list, rectangle, 0, &pixel);
	rectangle[2] = 4;
	port_look_draw(&screen, &list, rectangle, 0, &pixel);
	memset(D3D__RenderState, 0, sizeof(D3D__RenderState));
	memset(D3D__TextureState, 0, sizeof(D3D__TextureState));
	memset(&pixel, 0, sizeof(pixel));
	present();
	assert(port_look_active);
}

/* Read texel (1,0) from a 4 by 4 mirror. The center of that target
   would find a different draw. Two stages read the same writer. */
static void test_target(void)
{
	struct port_triangle writer = {.x = {0, 3, 0}, .y = {0, 0, 2}};
	struct port_triangle miss = {.x = {2, 4, 2}, .y = {2, 2, 4}};
	struct port_triangle reader = flat;
	unsigned i;
	draw(&other, &miss, 1);
	D3D__RenderState[D3DRS_ZENABLE] = D3DZB_USEW;
	D3D__RenderState[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
	D3D__RenderState[D3DRS_ZWRITEENABLE] = 1;
	draw(&other, &writer, 1);
	D3D__RenderState[D3DRS_ZENABLE] = 0;
	D3D__RenderState[D3DRS_ZWRITEENABLE] = 0;
	draw(&screen, &flat, 1);
	pixel.program = 1;
	pixel.depth = D3DZB_USEW;
	pixel.writes_depth = 1;
	pixel.blend = 1;
	pixel.operation = D3DBLENDOP_ADD;
	pixel.source_factor = D3DBLEND_SRCALPHA;
	pixel.destination_factor = D3DBLEND_INVSRCALPHA;
	D3D__RenderState[D3DRS_ALPHATESTENABLE] = 1;
	D3D__RenderState[D3DRS_ALPHAFUNC] = D3DCMP_GREATER;
	D3D__RenderState[D3DRS_ALPHAREF] = 10;
	pixel.definition.PSTextureModes = PORT_MODE_FLAT | (PORT_MODE_FLAT << 5) | (PORT_MODE_FLAT << 10);
	pixel.definition.PSCombinerCount = 2;
	pixel.definition.PSRGBInputs[1] = PS_COMBINERINPUTS(PORT_REG_C0, 0, 0, 0);
	pixel.definition.PSConstant0[0] = 0x12345678;
	pixel.definition.PSConstant0[1] = 0xdeadbeef;
	pixel.definition.PSFinalCombinerInputsEFG = (PORT_INPUT_ALPHA | PORT_REG_C1) << PORT_FINAL_G_SHIFT;
	pixel.final_constants[1] = 0x99887766;
	port_program_loaded = 4;
	port_program_start = 1;
	port_program_memory[2][LOOK_VERTEX_CONTROL_WORD] = LOOK_LAST_INSTRUCTION;
	port_graphics.pixel_shader_program = pixel.definition;
	snprintf(checksums, sizeof(checksums), "vp=%08x instructions=2 ps=%08x",
		port_hash32(PORT_HASH32, &port_program_memory[1], 2 * sizeof(port_program_memory[0])),
		port_hash32(PORT_HASH32, &pixel.definition, sizeof(pixel.definition)));
	/* A change in the pixel stage must leave the game's words in the report. */
	pixel.definition.PSCombinerCount = 1;
	pixel.texture_modes[0] = pixel.texture_modes[1] = pixel.texture_modes[2] = PORT_MODE_FLAT;
	for (i = 0; i < 3; i++)
	{
		reader.texture[i][0][0] = reader.texture[i][1][0] = 2.75f;
		reader.texture[i][0][1] = reader.texture[i][1][1] = 0.25f;
		reader.texture[i][0][3] = reader.texture[i][1][3] = 2;
	}
	for (i = 0; i < 2; i++)
	{
		pixel.samplers[i] = (struct port_sampler){.on = 1, .format = D3DFMT_A8R8G8B8, .physical = 2, .swizzled = 1,
			.width = 4, .height = 4, .depth = 1, .levels = 1, .mip_levels = 1,
			.address_u = D3DTADDRESS_WRAP, .address_v = D3DTADDRESS_CLAMP};
		port_graphics.textures[i] = (void *)&targets[LOOK_SKY_REFLECTION][LOOK_TEXTURE_HEADER];
		D3D__TextureState[i][D3DTSS_ADDRESSU] = D3DTADDRESS_WRAP;
		D3D__TextureState[i][D3DTSS_ADDRESSV] = D3DTADDRESS_CLAMP;
		D3D__TextureState[i][D3DTSS_COLORSIGN] = (DWORD)ALL_SIGNED << 28;
		D3D__TextureState[i][D3DTSS_BUMPENVMAT10] = FLOAT_HALF;
	}
	draw(&screen, &reader, 1);
	draw(&other, &writer, 1); /* too late */
	memset(D3D__RenderState, 0, sizeof(D3D__RenderState));
	memset(D3D__TextureState, 0, sizeof(D3D__TextureState));
	memset(&pixel, 0, sizeof(pixel));
	present();
	assert(!port_look_active);
}

static void test_cut(void)
{
	struct port_triangle before = {.x = {0, 10, 5}, .y = {2, 2, -2}, .w = {1, 1, -1}}, after[2];
	float *scale = port_graphics.vertex_constants[VIEWPORT_SCALE];
	unsigned count;
	press();
	present();
	scale[0] = scale[1] = scale[2] = 1;
	count = port_clip_eye(&before, 1, after);
	assert(count == 2);
	draw(&screen, after, count);
	present();
}

/* The ripple moves a read of the refraction target two texels right. */
static void test_water(void)
{
	BYTE ripple[2] = {64, 0};
	struct port_triangle left = {.x = {0, 2, 0}, .y = {0, 0, 2}};
	struct port_triangle right = {.x = {2, 4, 2}, .y = {0, 0, 2}};
	struct port_triangle water = flat;
	unsigned i;
	press();
	present();
	draw(&other, &left, 1);
	draw(&other, &right, 1);
	pixel.program = 1;
	pixel.texture_modes[0] = PORT_MODE_FLAT;
	pixel.texture_modes[1] = PORT_MODE_BUMP;
	pixel.definition.PSTextureModes = PORT_MODE_FLAT | (PORT_MODE_BUMP << 5);
	port_graphics.pixel_shader_program = pixel.definition;
	pixel.samplers[0] = (struct port_sampler){.on = 1, .format = PAIR_FORMAT, .kind = PORT_TEXEL_PAIR + ALL_SIGNED,
		.bits = ripple, .physical = 3, .width = 1, .height = 1, .depth = 1, .pitch = 2, .bytes = 2,
		.levels = 1, .mip_levels = 1, .swizzled = 1};
	pixel.samplers[1] = (struct port_sampler){.on = 1, .format = D3DFMT_A8R8G8B8, .physical = 2, .swizzled = 1,
		.width = 4, .height = 4, .depth = 1, .levels = 1, .mip_levels = 1};
	port_graphics.textures[0] = (void *)&targets[0][LOOK_TEXTURE_HEADER];
	port_graphics.textures[1] = (void *)&targets[LOOK_WATER_REFRACTION][LOOK_TEXTURE_HEADER];
	D3D__TextureState[1][D3DTSS_BUMPENVMAT00] = FLOAT_ONE;
	for (i = 0; i < 3; i++)
	{
		water.texture[i][1][0] = water.texture[i][1][1] = 0.125f;
		water.texture[i][1][3] = 1;
	}
	draw(&screen, &water, 1);
	present();
	memset(&pixel, 0, sizeof(pixel));
	memset(D3D__TextureState, 0, sizeof(D3D__TextureState));
}

/* All eight combiner stages, all 24 entries and more than ten requests. */
static void test_limits(void)
{
	DWORD const both_constants = PS_COMBINERINPUTS(PORT_REG_C0, PORT_REG_C1, PORT_REG_C0, PORT_REG_C1);
	unsigned i, j;
	pixel.program = 1;
	pixel.definition.PSCombinerCount = 8 | LOOK_UNIQUE_C0 | LOOK_UNIQUE_C1;
	for (i = 0; i < 8; i++)
		pixel.definition.PSRGBInputs[i] = both_constants;
	port_graphics.pixel_shader_program = pixel.definition;
	for (i = 0; i < 12; i++)
		press();
	present();
	for (i = 0; i < 12; i++)
	{
		for (j = 0; j < 30; j++)
			draw(&screen, &flat, 1);
		present();
	}
	assert(!port_look_active);
}

/* Read exactly one report so a matching line in another frame cannot pass
   a check. A full report has a count and eight lines for each of 24 draws. */
enum { MAX_LINES = 1 + 24 * 8 };

static char const *read_report(FILE *log, unsigned expected, unsigned expected_lines)
{
	enum { LINE_BYTES = 1024 };
	static char text[MAX_LINES * LINE_BYTES];
	char *line = text;
	unsigned i, frame;
	assert(expected_lines && expected_lines <= MAX_LINES);
	for (i = 0; i < expected_lines; i++)
	{
		assert(fgets(line, LINE_BYTES, log));
		assert(!i || strncmp(line, "look: frame", 11));
		assert(!strncmp(line, "look: ", 6) && strchr(line, '\n') && !strpbrk(line, "/\\@"));
		line += strlen(line);
	}
	assert(sscanf(text, "look: frame %u", &frame) == 1 && frame == expected);
	return text;
}

static void check_log(FILE *log)
{
	enum { LAYERS = 5, TARGET = 6, CUT = 8, WATER = 10, FIRST_LIMIT = 12, LAST_LIMIT = 17 };
	char const *text;
	unsigned frame;
	rewind(log);

	/* One count line, six lines per draw and two more with a pixel program. */
	text = read_report(log, LAYERS, 1 + 6 + 8);
	assert(strstr(text, " 8x8 point=4,4 draws=5 covering=2 shown=2"));
	assert(strstr(text, "draw 2 screen 8x8") && strstr(text, "draw 4 screen 8x8") && strstr(text, "ps=none"));
	assert(strstr(text, "xyzw (0,0,7,1) (10,0,7,1) (5,10,7,1)"));
	assert(strstr(text, "draw 4 screen 8x8 depth=w compare=202 write-depth=0 color-mask=00000000"));
	assert(strstr(text, "alpha-test=0 func=207 ref=17 kill=2"));
	assert(strstr(text, "stage 0 mode=1 screen-copy") && strstr(text, "stage 1 mode=1 screen-copy"));

	text = read_report(log, TARGET, 1 + 6 + 6 + 8);
	assert(strstr(text, " 8x8 point=4,4 draws=5 covering=3 shown=3"));
	assert(strstr(text, "draw 2 target=1 point=1,0 read-by=4 stage=0 4x4 depth=off compare=0 write-depth=0"));
	assert(strstr(text, "depth=w compare=203 write-depth=1 color-mask=00ffffff blend=1 op=8006 src=302 dst=303"));
	assert(strstr(text, "alpha-test=1 func=204 ref=10") && strstr(text, checksums));
	assert(strstr(text, "stage 0 mode=1 sky-mirror target=1 format=0x06 4x4x1 levels=1 uvw=wrap,clamp"));
	assert(strstr(text, "sign=f0000000 bump=0,0,0.5,0 coords=(2.75,0.25,0,2)"));
	assert(strstr(text, "stage 2 mode=1 none") && strstr(text, "stage 3 mode=0 none"));
	assert(strstr(text, "1=01000000,00000000") && strstr(text, "1.c0=12345678 F.c1=99887766"));
	assert(!strstr(text, "deadbeef"));

	text = read_report(log, CUT, 1 + 6);
	assert(strstr(text, " 8x8 point=4,4 draws=1 covering=1"));

	text = read_report(log, WATER, 1 + 6 + 8);
	assert(strstr(text, " 8x8 point=4,4 draws=3 covering=2"));
	assert(strstr(text, "draw 2 target=1 point=2,0 read-by=3 stage=1 4x4"));
	assert(strstr(text, "stage 0 mode=1 texture target=0"));
	assert(strstr(text, "stage 1 mode=6 screen-refraction target=1"));

	/* test_limits fills the six remaining reports. */
	for (frame = FIRST_LIMIT; frame <= LAST_LIMIT; frame++)
	{
		text = read_report(log, frame, MAX_LINES);
		assert(strstr(text, "covering=30 shown=24 target-draws-dropped=0\nlook: draw 7 screen"));
		assert(strstr(text, "combiners count=00011008"));
		assert(strstr(text, "draw 30 screen") && strstr(text, "7.c1=00000000"));
	}
	assert(fgetc(log) == EOF && !ferror(log));
}

int main(void)
{
	struct port_resource back = {0};
	FILE *log = tmpfile();
	int saved = dup(STDERR_FILENO);
	assert(log && saved >= 0 && dup2(fileno(log), STDERR_FILENO) == STDERR_FILENO);
	back.header.surface.Data = screen.physical;
	port_graphics.back_buffer = &back;
	test_key();
	test_layers();
	test_target();
	test_cut();
	test_water();
	test_limits();
	fflush(stderr);
	assert(dup2(saved, STDERR_FILENO) == STDERR_FILENO);
	close(saved);
	check_log(log);
	fclose(log);
	puts("look: key, layers, target, clipping and log limits passed");
	return 0;
}

#endif
