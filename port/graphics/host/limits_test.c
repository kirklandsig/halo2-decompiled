/* port/graphics/host/limits_test.c checks the device at its limits and when the host refuses resources.
   test.py runs this test. Start at main for the order of the checks. The recorder test runs before
   the parent creates a device. The triangle allocation test runs before other draws can use up its
   one warning.

   The checks cover these cases

   - when a color or depth target ends with the console's memory, and when
     it goes one byte past the end;
   - when a reset asks for a frame that is too large;
   - when the game clears the pixel shader and then sets one again;
   - when a stream attribute has an unsupported type;
   - when a draw from the vertex streams names a vertex past the end of
     the console's memory (each such draw in a process of its own, as a
     bad read can end it), and when it names the last one before the end;
   - when a primitive has more vertices than there is room for, and when
     the host gives no memory for its vertices or for its triangles;
   - when the game writes push words of its own between two vertex data
     calls, or before it sets the depth clip planes or clears the pixel
     shader;
   - when vertex constants go past the last address;
   - when the game releases a texture or a palette a stage still has;
   - after 20,000 textures and palettes, 200 resets and 40 devices: the
     video memory in use as before them;
   - when the disk refuses the first part of the push recorder's table;
   - when the host gives no thread for the vertical blank, and none or too
     few to draw with;
   - when a thread whose stack lies low asks how many addresses are left;
   - when four threads have more kinds of notes to give than are kept.

   Each check prints "PASS limits <what>" or "FAIL limits <what>"; the
   counts follow on a line of their own. */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../graphics.h"
#include "../graphics_draw_internal.h"

#define TEST_NAME "limits"
#include "host_test.h"
#include "../../window/window_test_search.h"

PORT_GFX_CALL(Direct3D_CreateDevice);
PORT_GFX_CALL(D3DDevice_Release);
PORT_GFX_CALL(D3DDevice_Reset);
PORT_GFX_CALL(D3DDevice_Swap);
PORT_GFX_CALL(D3DDevice_CreateTexture2);
PORT_GFX_CALL(D3DDevice_CreatePalette2);
PORT_GFX_CALL(D3DResource_Release);
PORT_GFX_CALL(D3DTexture_GetSurfaceLevel2);
PORT_GFX_CALL(D3DDevice_SetPixelShader);
PORT_GFX_CALL(D3DDevice_SetPixelShaderProgram);
PORT_GFX_CALL(D3DDevice_SetVertexShaderConstantFast);
PORT_GFX_CALL(D3DDevice_LoadVertexShaderProgram);
PORT_GFX_CALL(D3DDevice_SelectVertexShaderDirect);
PORT_GFX_CALL(D3DDevice_SetVertexShaderInputDirect);
PORT_GFX_CALL(D3DDevice_SetDepthClipPlanes);
PORT_GFX_CALL(D3DDevice_SetTexture);
PORT_GFX_CALL(D3DDevice_SetPalette);
PORT_GFX_CALL(D3DDevice_SetIndices);
PORT_GFX_CALL(D3DDevice_Begin);
PORT_GFX_CALL(D3DDevice_End);
PORT_GFX_CALL(D3DDevice_SetVertexData2s);
PORT_GFX_CALL(D3DDevice_SetVertexData4f);
PORT_GFX_CALL(D3DDevice_DrawVertices);
PORT_GFX_CALL(D3DDevice_DrawIndexedVertices);
PORT_GFX_EXPORT(D3DDevice_BeginPush, "_D3DDevice_BeginPush@4");
PORT_GFX_EXPORT(D3DDevice_EndPush, "_D3DDevice_EndPush@4");

/* how many more thread requests to pass to the host, unlimited if negative */
static int test_threads_left = -1;
int pthread_create(pthread_t *thread, pthread_attr_t const *attributes, void *(*start)(void *), void *what)
{
	static int (*real)(pthread_t *, pthread_attr_t const *, void *(*)(void *), void *);
	if (!test_threads_left)
		return EAGAIN;
	if (test_threads_left > 0)
		test_threads_left--;
	if (!real)
	{
		void *found = dlsym(RTLD_NEXT, "pthread_create");
		memcpy(&real, &found, sizeof(real));
	}
	return real(thread, attributes, start, what);
}

/* the host's call that opens a file. The one named here is on a disk that is
   full for a moment: its first write is refused, and those after it go
   through */
static char const *test_full_name;
static int test_full_writes;
static ssize_t write_to_full_disk(void *file, char const *bytes, size_t count)
{
	if (!test_full_writes++)
	{
		errno = ENOSPC;
		return 0;
	}
	return (ssize_t)fwrite(bytes, 1, count, file);
}
static int close_full_disk(void *file)
{
	return fclose(file);
}
FILE *fopen(char const *name, char const *mode)
{
	static FILE *(*real)(char const *, char const *);
	cookie_io_functions_t const full = { NULL, write_to_full_disk, NULL, close_full_disk };
	FILE *file;
	if (!real)
	{
		void *found = dlsym(RTLD_NEXT, "fopen64");
		memcpy(&real, &found, sizeof(real));
	}
	file = real(name, mode);
	return file && test_full_name && !strcmp(name, test_full_name) ? fopencookie(file, mode, full) : file;
}

/* Send standard error to a temporary file until finish_capture. */
static int test_errors_before = -1;
static FILE *test_errors;
static void capture_errors(void)
{
	fflush(stderr);
	test_errors = tmpfile();
	test_errors_before = dup(2);
	dup2(fileno(test_errors), 2);
}
/* Restore standard error and return up to 65535 bytes from capture_errors.
   The text stays valid until the next call to finish_capture. */
static char const *finish_capture(void)
{
	static char text[65536];
	size_t n;
	fflush(stderr);
	dup2(test_errors_before, 2);
	close(test_errors_before);
	rewind(test_errors);
	n = fread(text, 1, sizeof(text) - 1, test_errors);
	text[n] = 0;
	fclose(test_errors);
	return text;
}

static D3DPRESENT_PARAMETERS device_parameters(void)
{
	D3DPRESENT_PARAMETERS parameters;
	memset(&parameters, 0, sizeof(parameters));
	parameters.FullScreen_RefreshRateInHz = 60;
	parameters.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
	parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
	parameters.EnableAutoDepthStencil = 1;
	parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
	parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	parameters.BackBufferWidth = 640;
	parameters.BackBufferHeight = 480;
	parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
	return parameters;
}

static struct D3DDevice *open_test_device(void)
{
	D3DPRESENT_PARAMETERS parameters = device_parameters();
	struct D3DDevice *device = NULL;
	port_Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, &device);
	return device;
}

/* Load and select a vertex program of one instruction: the position (output 0) is input 0 as it is.
   words[0] holds the number of instructions from bit 16. The other four words are the instruction.
   The head of graphics_program.c describes its fields. */
static void load_position_program(void)
{
	static DWORD words[5];
	words[0] = 1u << 16;
	words[1] = 0;
	words[2] = (1u << 21) | 0x1bu;
	words[3] = 2u << 26;
	words[4] = (0xfu << 12) | (1u << 11) | 1u;
	port_D3DDevice_LoadVertexShaderProgram(words, 0);
	port_D3DDevice_SelectVertexShaderDirect(NULL, 0);
}

/* the game's attribute table with register 0 alone, of the format given,
   from stream 0; the stream's vertices at a physical address */
static struct port_attribute_entry test_table[PORT_VERTEX_REGISTERS];
static struct D3DResource test_header;
static void describe_corner_stream(DWORD physical, DWORD stride, DWORD offset, long format)
{
	static DWORD streams[1][3];
	int i;
	memset(test_table, 0, sizeof(test_table));
	for (i = 0; i < PORT_VERTEX_REGISTERS; i++)
		test_table[i].format = PORT_ATTRIBUTE_FLOATS;
	test_table[0].format = (int32_t)format;
	test_header.Common = 1;
	test_header.Data = physical;
	streams[0][0] = (DWORD)(uintptr_t)&test_header;
	streams[0][1] = stride;
	streams[0][2] = offset;
	port_D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)(void *)test_table, 1,
		(D3DSTREAM_INPUT *)(void *)streams);
}

/* a draw from the streams in a process of its own: 1 it was counted as drawn, 0 as
   not drawn, -1 the process failed or the counts were unexpected */
static unsigned test_draw_children;
static int draw_in_child(UINT start, UINT count, WORD const *indices)
{
	int status = 0;
	pid_t child;
	fflush(NULL);
	child = fork();
	if (child == 0)
	{
		unsigned long drawn0, vertices, undrawn0, drawn1, undrawn1;
		alarm(20);
		signal(SIGSEGV, SIG_DFL);
		port_stream_counts(&drawn0, &vertices, &undrawn0);
		/* points out of sight for the four-float vertices */
		if (indices)
			port_D3DDevice_DrawIndexedVertices(D3DPT_POINTLIST, count, indices);
		else
			port_D3DDevice_DrawVertices(D3DPT_POINTLIST, start, count);
		port_stream_counts(&drawn1, &vertices, &undrawn1);
		if (drawn1 == drawn0 + 1 && undrawn1 == undrawn0)
			_exit(1);
		if (drawn1 == drawn0 && undrawn1 == undrawn0 + 1)
			_exit(0);
		_exit(2);
	}
	if (child > 0)
		test_draw_children++;
	if (child < 0 || waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status) > 1)
		return -1;
	return WEXITSTATUS(status);
}

/* The high nibble gives the component count and the low nibble the attribute type. */
enum { FOUR_FLOATS = (4 << 4) | PORT_ATTRIBUTE_FLOATS };

/* Return true if the last complete vertex is counted as drawn and the one just past memory is rejected. */
static int test_vertex_boundary(long format, DWORD bytes)
{
	describe_corner_stream(PORT_VIDEO_PHYSICAL_END - bytes, bytes, 0, format);
	return draw_in_child(0, 1, NULL) == 1 && draw_in_child(1, 1, NULL) == 0;
}

/* Try the hole in the type table and the first and last types beyond the supported range. */
static void test_unsupported_stream_types(void)
{
	static int const types[] = { 3, 7, 15 };
	unsigned i;
	int rejected = 1;
	for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
	{
		describe_corner_stream(PORT_VIDEO_PHYSICAL_END - 16, 16, 0, (1 << 4) | types[i]);
		capture_errors();
		rejected &= draw_in_child(0, 1, NULL) == 0;
		rejected &= strstr(finish_capture(), "a stream attribute type the device does not read: the draw is not drawn") != NULL;
	}
	test_check("unsupported stream attributes are reported and the draw is skipped", rejected);
}

static void test_memory_end(void)
{
	static WORD const four[4] = { 0, 1, 2, 3 }, past[4] = { 3, 1, 4, 2 }, last[4] = { 0, 1, 2, 0xffff };
	DWORD const end = PORT_VIDEO_PHYSICAL_END;
	float *places = (float *)port_video_pointer(end - 64);
	int i;
	for (i = 0; i < 16; i++)
		places[i] = -5000.0f;
	port_D3DDevice_SetIndices(NULL, 0);
	/* four vertices of four floats that end with the memory */
	describe_corner_stream(end - 64, 16, 0, FOUR_FLOATS);
	test_check("the last vertices of the console's memory are drawn, from a first one and through indices",
		draw_in_child(0, 4, NULL) == 1 && draw_in_child(3, 1, NULL) == 1 && draw_in_child(0, 4, four) == 1);
	test_check("a stream draw that goes one vertex past the end of the memory is counted and not made",
		draw_in_child(1, 4, NULL) == 0 && draw_in_child(4, 1, NULL) == 0);
	test_check("nor one whose first vertex and count pass the largest number", draw_in_child(0xfffffffeu, 4, NULL) == 0);
	test_check("nor one through indices with one past the end among them",
		draw_in_child(0, 4, past) == 0 && draw_in_child(0, 4, last) == 0);
	port_D3DDevice_SetIndices(NULL, 1);
	test_check("nor one whose base takes its last index past it", draw_in_child(0, 4, four) == 0 &&
		draw_in_child(0, 3, four) == 1);
	port_D3DDevice_SetIndices(NULL, 0);
	describe_corner_stream(end - 64, 16, 0xffffffc0u, FOUR_FLOATS);
	test_check("nor one whose stream's offset passes the largest number", draw_in_child(0, 4, NULL) == 0);
	describe_corner_stream(end - 64, 0, 0, FOUR_FLOATS);
	test_check("a stream of one vertex for all is read there whatever the index", draw_in_child(0, 4, last) == 1);
	test_check("the last bytes, color word, shorts and packed parts of the memory are read and none after them",
		test_vertex_boundary((3 << 4) | PORT_ATTRIBUTE_BYTES, 3) &&
		test_vertex_boundary((4 << 4) | PORT_ATTRIBUTE_COLOR, 4) &&
		test_vertex_boundary((2 << 4) | PORT_ATTRIBUTE_SHORTS, 4) &&
		test_vertex_boundary((1 << 4) | PORT_ATTRIBUTE_PACKED, 4));
}

/* Cap the address space at 1 MiB to keep it from growing during one point draw. */
static void draw_points_without_memory(UINT count)
{
	struct rlimit before, none;
	getrlimit(RLIMIT_AS, &before);
	none = before;
	none.rlim_cur = 1u << 20;
	setrlimit(RLIMIT_AS, &none);
	port_D3DDevice_DrawVertices(D3DPT_POINTLIST, 0, count);
	setrlimit(RLIMIT_AS, &before);
}

static void test_room(void)
{
	unsigned long drawn, vertices, undrawn0, undrawn1, runs0, runs1, faults;
	enum { TEST_VERTEX_LIMIT = 1u << 20 };   /* PORT_DRAW_MOST in graphics_draw.c */
	UINT const many = 600000u;
	char const warning[] = "more vertices in one primitive";
	char const *first_warning;
	UINT i;
	int counted;
	float *place = (float *)port_video_pointer(PORT_VIDEO_PHYSICAL_END - 64);
	for (i = 0; i < 4; i++)
		place[i] = -5000.0f;
	/* one vertex for every index, out of sight */
	describe_corner_stream(PORT_VIDEO_PHYSICAL_END - 64, 0, 0, FOUR_FLOATS);
	port_stream_counts(&drawn, &vertices, &undrawn0);
	capture_errors();
	draw_points_without_memory(many);
	port_stream_counts(&drawn, &vertices, &undrawn1);
	counted = undrawn1 == undrawn0 + 1;
	port_D3DDevice_DrawVertices(D3DPT_POINTLIST, 0, TEST_VERTEX_LIMIT + 1);
	first_warning = strstr(finish_capture(), warning);
	port_stream_counts(&drawn, &vertices, &undrawn1);
	test_check("a stream draw the host has no memory for is counted as not drawn, and so is one of more vertices than "
		"the device takes; a line says so once", counted && undrawn1 == undrawn0 + 2 &&
		first_warning && !strstr(first_warning + 1, warning));
	/* a stream draw of more than half of what the device takes, then a
	   primitive of one more vertex given a vertex at a time */
	port_D3DDevice_DrawVertices(D3DPT_POINTLIST, 0, many);
	port_program_counts(&runs0, &faults);
	port_D3DDevice_Begin(D3DPT_POINTLIST);
	for (i = 0; i <= many; i++)
		port_D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, -5000.0f, -5000.0f, 0.5f, 1.0f);
	port_D3DDevice_End();
	port_program_counts(&runs1, &faults);
	test_check("a primitive given a vertex at a time after a large stream draw keeps every vertex",
		runs1 - runs0 == many + 1ul);
}

/* a draw whose vertices have room and whose triangles, two for each point, have none */
static void test_triangles_room(void)
{
	UINT const many = 200000u;
	unsigned long const undrawn = port_target_counts.undrawn;
	int const room = port_draw_room_for(many);
	char const *said;
	/* one vertex for every index */
	describe_corner_stream(PORT_VIDEO_PHYSICAL_END - 64, 0, 0, FOUR_FLOATS);
	capture_errors();
	draw_points_without_memory(many);
	said = finish_capture();
	test_check("a draw the host has no memory for the triangles of is counted as not drawn, and a line says that something "
		"is missing", room && port_target_counts.undrawn == undrawn + 1 && strstr(said, "no memory for a draw") != NULL);
}

/* the words written into the push buffer as the game writes its own */
static void write_push_words(DWORD const *words, int count)
{
	struct port_device_words *device = port_device_words();
	memcpy(device->push, words, (size_t)count * sizeof(DWORD));
	device->push += count;
}

static void test_push_order(void)
{
	/* register 9 as four bytes (immediate_draw_line_strip's word), and as floats */
	enum { PUSH_VERTEX_4UB = 0x1940, PUSH_COLOR_9 = D3DPUSH_ENCODE(PUSH_VERTEX_4UB + 9 * 4, 1) };
	static DWORD const color[2] = { PUSH_COLOR_9, 0xff804020 }, other[2] = { PUSH_COLOR_9, 0xff0000ff };
	unsigned long read0, read1, passed;
	float const *nine = port_graphics.vertex_registers[9];
	int good;
	port_D3DDevice_SetVertexData4f(9, 0.0f, 0.0f, 0.0f, 0.0f);
	port_D3DDevice_Begin(D3DPT_LINESTRIP);
	write_push_words(color, 2);
	port_D3DDevice_SetVertexData2s(0, -30000, -30000);
	good = nine[0] == 32.0f / 255.0f && nine[1] == 64.0f / 255.0f && nine[2] == 128.0f / 255.0f && nine[3] == 1.0f;
	write_push_words(other, 2);
	port_D3DDevice_End();
	test_check("a vertex given by a call takes the color the game wrote into the push buffer before it, and the end "
		"reads what was written before it", good && nine[0] == 1.0f && nine[1] == 0.0f);
	port_push_counts(&read0, &passed);
	write_push_words(color, 2);
	port_D3DDevice_SetDepthClipPlanes(0.25f, 512.0f, 0);
	port_push_counts(&read1, &passed);
	good = read1 == read0 + 2;
	write_push_words(other, 2);
	port_D3DDevice_SetPixelShader(0);
	port_push_counts(&read0, &passed);
	test_check("the words written before the depth clip planes are set, or the pixel shader cleared, are read first",
		good && read0 == read1 + 2);
}

static void test_constants_end(void)
{
	static float const four[4][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 }, { 9, 10, 11, 12 }, { 13, 14, 15, 16 } };
	/* Save the program address to check that writes past the last constant
	   leave it intact. It follows the constants in port_graphics. */
	DWORD const address = port_graphics.vertex_program_address;
	port_D3DDevice_SetVertexShaderConstantFast(94, four, 4);
	test_check("of four vertex constants from address 94 on the two past the last one, 95, are left out",
		!memcmp(port_graphics.vertex_constants[PORT_VERTEX_CONSTANTS - 2], four, 2 * sizeof(four[0])) &&
		port_graphics.vertex_program_address == address);
}

static void test_pixel_shader(void)
{
	static D3DPIXELSHADERDEF program;
	int before;
	port_D3DDevice_SetPixelShaderProgram(&program);
	before = port_graphics.has_pixel_shader_program;
	port_D3DDevice_SetPixelShader(0);
	test_check("a pixel shader cleared with 0 is no pixel program any more, until the next one is set",
		before && !port_graphics.has_pixel_shader_program &&
		(port_D3DDevice_SetPixelShaderProgram(&program), port_graphics.has_pixel_shader_program));
}

static unsigned video_bytes_used(void)
{
	size_t used, left;
	port_video_usage(&used, &left);
	return (unsigned)used;
}

/* Create a single-level texture for the tests that release it while a stage still uses it. */
static struct D3DTexture *create_test_texture(void)
{
	return port_D3DDevice_CreateTexture2(64, 64, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
}

static void test_set_and_released(void)
{
	unsigned const before = video_bytes_used();
	struct D3DTexture *texture = create_test_texture(), *next;
	struct D3DPalette *palette = port_D3DDevice_CreatePalette2(0);
	struct D3DSurface *surface;
	int kept, gone;
	port_D3DDevice_SetTexture(0, (struct D3DBaseTexture *)texture);
	port_D3DDevice_SetTexture(2, (struct D3DBaseTexture *)texture);
	port_D3DDevice_SetPalette(1, palette);
	port_D3DResource_Release((struct D3DResource *)texture);
	port_D3DResource_Release((struct D3DResource *)palette);
	kept = port_resource_lookup(texture) && port_resource_lookup(palette) && video_bytes_used() > before;
	next = create_test_texture();
	kept = kept && next && next != texture && ((struct D3DResource *)next)->Data != ((struct D3DResource *)texture)->Data;
	test_check("a texture and a palette the game releases while a stage has them stay, and a new texture gets neither "
		"their header nor their memory", kept);
	port_D3DDevice_SetTexture(0, (struct D3DBaseTexture *)next);
	kept = port_resource_lookup(texture) != NULL;   /* stage 2 still has it */
	port_D3DDevice_SetTexture(2, NULL);
	port_D3DDevice_SetPalette(1, NULL);
	gone = !port_resource_lookup(texture) && !port_resource_lookup(palette);
	/* a texture whose level's surface is held goes with the surface */
	surface = port_D3DTexture_GetSurfaceLevel2(next, 0);
	port_D3DResource_Release((struct D3DResource *)next);
	port_D3DDevice_SetTexture(0, NULL);
	gone = gone && port_resource_lookup(next) != NULL;
	port_D3DResource_Release((struct D3DResource *)surface);
	test_check("they go once no stage has them, and the memory is as before",
		kept && gone && !port_resource_lookup(next) && video_bytes_used() == before);
}

/* Check that a refused reset restores all three buffers and selects the back
   and depth surfaces as drawing targets even when no targets are selected. */
static void test_refused_reset(void)
{
	D3DPRESENT_PARAMETERS parameters = device_parameters();
	struct port_resource *back = port_graphics.back_buffer, *front = port_graphics.front_buffer;
	struct port_resource *depth = port_graphics.depth_buffer;
	port_graphics.render_target = port_graphics.depth_target = NULL;
	parameters.BackBufferWidth = PORT_FRAME_SIDE_MOST + 1;
	port_D3DDevice_Reset(&parameters);
	test_check("a refused reset restores the buffers and selects the back and depth surfaces",
		back && front && depth && port_graphics.back_buffer == back && port_graphics.front_buffer == front &&
		port_graphics.depth_buffer == depth && port_graphics.render_target == &back->header.surface &&
		port_graphics.depth_target == &depth->header.surface);
}

/* Each width seen has three buffers, current or kept. Reset from
   the usual 640 and check that release can still free every block. */
static const char *reset_order(struct path path, unsigned *key)
{
	static const DWORD widths[] = {640, 64, 128, 192};
	D3DPRESENT_PARAMETERS parameters = device_parameters();
	struct port_resource *back = port_graphics.back_buffer;
	unsigned current = 0, seen = 1;
	int i;
	for (i = 0; i < path.length; ++i)
	{
		current = path.steps[i];
		seen |= 1u << current;
		parameters.BackBufferWidth = widths[current];
		port_D3DDevice_Reset(&parameters);
		if (port_graphics.back_buffer != back || port_graphics.viewport.Width != widths[current])
			return "surface replaced or reset refused";
	}
	*key = 4 * seen + current;
	port_D3DDevice_Release();
	unsigned left = video_bytes_used();
	if (!open_test_device())
		return "no device after release";
	return left ? "video memory left after release" : NULL;
}

/* Try each next width until all combinations of current and kept sizes have occurred. */
static void test_reset_orders(void)
{
	static const char *const widths[] = {"640", "64", "128", "192"};
	test_check("all reset orders keep the surface and release every block", !search(widths, 4, 4, reset_order));
}

static void test_video_memory_reuse(void)
{
	unsigned const before = video_bytes_used();
	D3DPRESENT_PARAMETERS parameters = device_parameters();
	int i, good = 1;
	for (i = 0; i < 20000 && good; i++)
	{
		struct D3DTexture *texture = port_D3DDevice_CreateTexture2(32u << (i % 3), 32, 1, 0, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
		struct D3DPalette *palette = port_D3DDevice_CreatePalette2((D3DPALETTESIZE)(i & 3));
		good = texture && palette;
		port_D3DDevice_SetTexture((DWORD)i & 3, (struct D3DBaseTexture *)texture);
		port_D3DDevice_SetPalette((DWORD)(i >> 1) & 3, palette);
		port_D3DResource_Release((struct D3DResource *)texture);
		port_D3DResource_Release((struct D3DResource *)palette);
	}
	for (i = 0; i < 4; i++)
	{
		port_D3DDevice_SetTexture((DWORD)i, NULL);
		port_D3DDevice_SetPalette((DWORD)i, NULL);
	}
	test_check("20,000 textures and palettes made, set and released leave the video memory as it was",
		good && video_bytes_used() == before);
	for (i = 0; i < 200; i++)
		port_D3DDevice_Reset(&parameters);
	test_check("200 resets to the same frame leave it so too", video_bytes_used() == before);
	for (i = 0; i < 40 && good; i++)
	{
		/* a texture set, and released by the game, when the device goes */
		struct D3DTexture *texture = create_test_texture();
		port_D3DDevice_SetTexture(3, (struct D3DBaseTexture *)texture);
		port_D3DResource_Release((struct D3DResource *)texture);
		port_D3DDevice_Release();
		good = port_graphics.exists == 0 && video_bytes_used() == 0 && open_test_device() != NULL;
	}
	test_check("40 devices, each released with a texture still set and made again, leave none of the last one's memory",
		good && video_bytes_used() == before);
}

static void test_no_blank(void)
{
	char const *said;
	struct D3DDevice *device;
	port_D3DDevice_Release();
	test_threads_left = 0;
	capture_errors();
	device = open_test_device();
	said = finish_capture();
	test_threads_left = -1;
	test_check("a host that gives no thread for the vertical blank: the device is made, and a line says what is missing",
		device && strstr(said, "no thread for the vertical blank") != NULL);
	port_D3DDevice_Swap(0);   /* returns, with no blank to wait for */
	port_D3DDevice_Release();
}

/* the most megabytes of addresses the calling thread is told are left */
static unsigned available_megabytes(void)
{
	unsigned most = 4096;
	while (most && !port_addresses_left(most))
		most--;
	return most;
}

/* Compare the address space reported to a thread using a stack in static storage
   with that reported to the first thread. */
static unsigned test_low_most;
static void *measure_on_low_stack(void *unused)
{
	(void)unused;
	test_low_most = available_megabytes();
	return NULL;
}

static void test_addresses(void)
{
	static char __attribute__((aligned(4096))) stack[1 << 18];
	pthread_attr_t low;
	pthread_t thread;
	unsigned most;
	int started;
	pthread_attr_init(&low);
	started = pthread_attr_setstack(&low, stack, sizeof(stack)) == 0 &&
		pthread_create(&thread, &low, measure_on_low_stack, NULL) == 0;
	if (started)
		pthread_join(thread, NULL);
	pthread_attr_destroy(&low);
	most = available_megabytes();
	printf("megabytes of addresses left %u, for a thread whose stack lies low %u\n", most, test_low_most);
	/* Allow a difference of less than 64 MiB between the readings. */
	test_check("the addresses left are as many for a thread whose stack lies low as for the first one",
		started && most > 0 && most < 4096 && test_low_most + 64 > most && test_low_most < most + 64);
}

/* Draw a triangle with the software renderer and return the device's messages.
   If no worker starts, the calling thread draws it directly.
   Set *drawn to true if the child succeeds and a pixel inside the
   triangle changes. The messages stay valid until the next finish_capture.
   Each trial runs in a separate process because the renderer starts its workers
   only once. The host allows up to threads new workers, or any number if
   threads is negative. */
static char const *draw_triangle_with_threads(int threads, int *drawn)
{
	enum { WRITE_ALL_CHANNELS = 0x01010101 };
	static float const places[3][2] = { { 0.0f, 0.0f }, { 200.0f, 0.0f }, { 0.0f, 200.0f } };
	DWORD const before = 0x12345678;
	int status = -1;
	pid_t child;
	capture_errors();
	fflush(NULL);
	child = fork();
	if (child == 0)
	{
		struct port_target back;
		DWORD *pixel;
		int i;
		alarm(20);
		if (!open_test_device() || !port_target_describe((struct D3DPixelContainer const *)port_graphics.render_target, &back))
			_exit(1);
		load_position_program();
		D3D__RenderState[D3DRS_COLORWRITEENABLE] = WRITE_ALL_CHANNELS;
		D3D__RenderState[D3DRS_ZENABLE] = 0;
		/* a pixel inside the triangle */
		pixel = (DWORD *)(void *)(back.bits + 20 * back.pitch) + 20;
		*pixel = before;
		/* (draws may be queued from the first wait on) */
		port_raster_wait(PORT_STEP_CHECK);
		test_threads_left = threads;
		port_D3DDevice_Begin(D3DPT_TRIANGLELIST);
		for (i = 0; i < 3; i++)
			port_D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, places[i][0], places[i][1], 0.5f, 1.0f);
		port_D3DDevice_End();
		port_raster_wait(PORT_STEP_CHECK);
		fflush(stderr);
		_exit(*pixel == before);
	}
	if (child > 0)
		waitpid(child, &status, 0);
	*drawn = status == 0;
	return finish_capture();
}

static void test_no_drawing_threads(void)
{
	int drawn_without_workers, drawn_with_two_workers, drawn_with_all_workers;
	int warned_no_workers, warned_fewer_workers;
	setenv("HALO2_PORT_RASTER_THREADS", "4", 1);
	warned_no_workers = strstr(draw_triangle_with_threads(0, &drawn_without_workers), "no thread to draw with") != NULL;
	warned_fewer_workers = strstr(draw_triangle_with_threads(2, &drawn_with_two_workers),
		"fewer threads to draw with") != NULL;
	test_check("a host that gives no thread to draw with, or fewer than were asked for: the picture is drawn, and a line "
		"says why it is slow", drawn_without_workers && warned_no_workers && drawn_with_two_workers && warned_fewer_workers);
	test_check("and no such line where it gives them all", strstr(draw_triangle_with_threads(-1, &drawn_with_all_workers),
		"to draw with") == NULL && drawn_with_all_workers);
	unsetenv("HALO2_PORT_RASTER_THREADS");
}

/* Check that the device prints each message at most once and gives one
   warning when its table fills. The table holds 128 messages
   (PORT_NOTES_MOST in graphics_log.c), so TEST_NOTES must be more.
   The device recognizes a repeated message
   by its address. Four threads wait for each other before each of the first
   hundred messages. Each then sends the whole list three times from its
   own starting point.
   Repeat in child processes that inherit the parent's table of earlier notes.
   Each run gives the threads another chance to overlap and expose a missing lock. */
#define TEST_NOTES 300
#define TEST_NOTE_ROUNDS 8
static char test_notes[TEST_NOTES][32];
static int test_note_at[4];
static void *send_notes(void *number)
{
	int const first = (int)(intptr_t)number * 70;
	int i, k;
	/* All four wait for each other before each of the first hundred. */
	for (i = 0; i < 100; i++)
	{
		__atomic_store_n(&test_note_at[(intptr_t)number], i + 1, __ATOMIC_SEQ_CST);
		for (k = 0; k < 4; k++)
			while (__atomic_load_n(&test_note_at[k], __ATOMIC_SEQ_CST) <= i)
				sched_yield();
		port_graphics_note(test_notes[i]);
	}
	for (i = 0; i < 3 * TEST_NOTES; i++)
		port_graphics_note(test_notes[(first + i) % TEST_NOTES]);
	return NULL;
}

static void test_many_notes(void)
{
	pthread_t threads[4];
	unsigned char times[TEST_NOTES];
	char const *said, *line;
	int i, round, status, good = 0, most = 0, printed = 0;
	for (i = 0; i < TEST_NOTES; i++)
		sprintf(test_notes[i], "note %d of the test", i);
	for (round = 0; round < TEST_NOTE_ROUNDS; round++)
	{
		int others = 0;
		pid_t child;
		memset(times, 0, sizeof(times));
		capture_errors();
		fflush(NULL);
		child = fork();
		if (child == 0)
		{
			alarm(20);
			for (i = 0; i < 4; i++)
				if (pthread_create(&threads[i], NULL, send_notes, (void *)(intptr_t)i))
					_exit(1);
			for (i = 0; i < 4; i++)
				pthread_join(threads[i], NULL);
			fflush(stderr);
			_exit(0);
		}
		status = -1;
		if (child > 0)
			waitpid(child, &status, 0);
		said = finish_capture();
		printed = 0;
		for (line = said; line && *line; )
		{
			if (sscanf(line, "note %d of the test", &i) == 1 && i >= 0 && i < TEST_NOTES)
			{
				printed++;
				if (++times[i] > most)
					most = times[i];
			}
			else
				others++;
			line = strchr(line, '\n');
			if (line)
				line++;
		}
		good += status == 0 && printed > 0 && printed < TEST_NOTES && others == 1 &&
			strstr(said, "more kinds of notes") != NULL;
	}
	test_check("four threads with more kinds of notes than are kept: each printed at most once, then one line that the "
		"others are not", good == TEST_NOTE_ROUNDS && most == 1);
	printf("notes printed %d, one of them at most %d times\n", printed, most);
}

/* ---- the push recorder's table (graphics_record.c) ---- */

/* COUNT methods of one word each, as the game writes them, from the address 0x100 on (none that the device runs) */
static void record_methods(int count)
{
	DWORD *push = port_D3DDevice_BeginPush(2 * (DWORD)count);
	int i;
	for (i = 0; i < count; i++)
	{
		*push++ = D3DPUSH_ENCODE(0x100u + 4 * (DWORD)i, 1);
		*push++ = 1;
	}
	port_D3DDevice_EndPush(push);
}

/* Read up to room bytes from the file into bytes. Return the number
   of bytes read, or 0 if the file cannot be opened. */
static size_t read_file(char const *name, char *bytes, size_t room)
{
	FILE *file = fopen(name, "rb");
	size_t const count = file ? fread(bytes, 1, room, file) : 0;
	if (file)
		fclose(file);
	return count;
}

/* Each bit of the recorder child's exit status stands for one successful check. */
enum { TABLE_WRITTEN = 1, OLD_TABLE_KEPT = 2, TEMP_FILE_GONE = 4, WRITE_ERROR_REPORTED = 8 };

/* Test whether the recorder preserves the previous table when a write fails.
   Return the bits above for the checks that pass.
   Write 300 rows at device release. Then try a longer table and refuse the
   first write to the temporary file named by beside.
   The child runs before the parent opens its first device. */
static int test_record_run(char const *name, char const *beside)
{
	/* Each row takes at least 40 bytes even with single-digit counts. The header adds more. */
	enum { FIRST_ROWS = 300, MIN_TABLE_BYTES = FIRST_ROWS * 40 };
	static char before[65536], after[65536];
	size_t length;
	int good = 0;
	setenv("HALO2_PORT_PUSH_RECORD", name, 1);
	open_test_device();
	record_methods(FIRST_ROWS);
	port_D3DDevice_Release();
	length = read_file(name, before, sizeof(before));
	good |= length > MIN_TABLE_BYTES ? TABLE_WRITTEN : 0;
	open_test_device();
	record_methods(400);
	test_full_name = beside;
	capture_errors();
	port_D3DDevice_Release();
	good |= strstr(finish_capture(), "could not be written") ? WRITE_ERROR_REPORTED : 0;
	test_full_name = NULL;
	if (test_full_writes > 1 && read_file(name, after, sizeof(after)) == length && !memcmp(before, after, length))
		good |= OLD_TABLE_KEPT;
	good |= access(beside, F_OK) != 0 ? TEMP_FILE_GONE : 0;
	return good;
}

static void test_record(void)
{
	char name[96], beside[104];
	int status = 0;
	pid_t child;
	snprintf(name, sizeof(name), "build/port/graphics/limits-record-%d.tsv", (int)getpid());
	snprintf(beside, sizeof(beside), "%s.new", name);
	fflush(stdout);
	child = fork();
	if (!child)
		_exit(test_record_run(name, beside));
	waitpid(child, &status, 0);
	remove(name);
	remove(beside);
	status = WIFEXITED(status) ? WEXITSTATUS(status) : 0;
	test_check("the push recorder's table is written as the device goes", (status & TABLE_WRITTEN) != 0);
	test_check("a table that the disk refuses a part of leaves the one before as it is", (status & OLD_TABLE_KEPT) != 0);
	test_check("and nothing beside it", (status & TEMP_FILE_GONE) != 0);
	test_check("and the log says so", (status & WRITE_ERROR_REPORTED) != 0);
}

/* Check which color and depth targets the device accepts at the end of video memory.
   Both kinds get exactly two 64-byte rows there, 16 pixels wide. Size holds the width less one, the height
   less one from bit 12, and from bit 24 the pitch in units of 64 bytes, less one. */
static void test_target_rows(void)
{
	enum { TEST_LINEAR_ARGB = 0x12 };
	struct D3DPixelContainer surface = { 0 };
	struct port_target target;
	surface.Size = (1u << 12) | 15;
	surface.Data = PORT_VIDEO_PHYSICAL_END - 128;
	surface.Format = TEST_LINEAR_ARGB << 8;
	test_check("a color target fits exactly", port_target_describe(&surface, &target) &&
		!target.depth && !target.swizzled && target.format == TEST_LINEAR_ARGB && target.pitch == 64 &&
		target.width == 16 && target.height == 2 && !port_depth_describe(&surface, &target));
	surface.Format = PORT_SHADOW_FORMAT << 8;
	test_check("a shadow target uses depth words", port_depth_describe(&surface, &target) &&
		target.depth && !target.swizzled && target.format == PORT_DEPTH_FORMAT && !port_target_describe(&surface, &target));
	surface.Data++;
	test_check("the last byte of a depth target must fit", !port_depth_describe(&surface, &target));
	surface.Format = TEST_LINEAR_ARGB << 8;
	test_check("the last byte of a color target must fit", !port_target_describe(&surface, &target));
	surface.Data--;
	surface.Size++;
	test_check("a row wider than its pitch is refused", !port_target_describe(&surface, &target));
	test_check("a missing target has no format", !port_target_describe(NULL, &target) && !port_depth_describe(NULL, &target));
}

int main(void)
{
	/* the drawing is the host's processor's, with no window */
	unsetenv("HALO2_PORT_GRAPHICS");
	unsetenv("HALO2_PORT_WINDOW");
	test_record();
	if (!open_test_device())
	{
		printf("FAIL limits the test's device\n");
		return 1;
	}
	load_position_program();
	test_target_rows();
	test_unsupported_stream_types();
	test_memory_end();
	/* (before test_room, whose draws are so large that the host may have no memory for one: each line is said once) */
	test_triangles_room();
	test_room();
	test_push_order();
	test_constants_end();
	test_pixel_shader();
	test_set_and_released();
	test_video_memory_reuse();
	test_refused_reset();
	test_reset_orders();
	test_no_blank();
	test_addresses();
	test_no_drawing_threads();
	test_many_notes();
	printf("limits checked %d, draws in a process of their own %u\n", test_checks, test_draw_children);
	return test_done();
}
