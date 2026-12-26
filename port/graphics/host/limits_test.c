/* port/graphics/host/limits_test.c: the device at its limits. What it does

   - when a draw from the vertex streams names a vertex past the end of
     the console's memory (each such draw in a process of its own, as a
     read there ends it), and when it names the last one before the end;
   - when a primitive has more vertices than there is room for, and when
     the host gives no memory for its vertices or for its triangles;
   - when the game writes push words of its own between two vertex data
     calls, or before it sets the depth clip planes or clears the pixel
     shader;
   - when vertex constants go past the last address;
   - when the game releases a texture or a palette a stage still has;
   - after thousands of textures, resets and devices: the video memory in
     use and the headers alive as before them;
   - when the disk refuses a part of the push recorder's table, or all of it;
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

PORT_GFX_EXPORT(Direct3D_CreateDevice, "_Direct3D_CreateDevice@24");
PORT_GFX_EXPORT(D3DDevice_Release, "_D3DDevice_Release@0");
PORT_GFX_EXPORT(D3DDevice_Reset, "_D3DDevice_Reset@4");
PORT_GFX_EXPORT(D3DDevice_Swap, "_D3DDevice_Swap@4");
PORT_GFX_EXPORT(D3DDevice_CreateTexture2, "_D3DDevice_CreateTexture2@28");
PORT_GFX_EXPORT(D3DDevice_CreatePalette2, "_D3DDevice_CreatePalette2@4");
PORT_GFX_EXPORT(D3DResource_Release, "_D3DResource_Release@4");
PORT_GFX_EXPORT(D3DTexture_GetSurfaceLevel2, "_D3DTexture_GetSurfaceLevel2@8");
PORT_GFX_EXPORT(D3DDevice_SetPixelShader, "_D3DDevice_SetPixelShader@4");
PORT_GFX_EXPORT(D3DDevice_SetPixelShaderProgram, "_D3DDevice_SetPixelShaderProgram@4");
PORT_GFX_EXPORT(D3DDevice_SetVertexShaderConstantFast, "_D3DDevice_SetVertexShaderConstantFast@12");
PORT_GFX_EXPORT(D3DDevice_LoadVertexShaderProgram, "_D3DDevice_LoadVertexShaderProgram@8");
PORT_GFX_EXPORT(D3DDevice_SelectVertexShaderDirect, "_D3DDevice_SelectVertexShaderDirect@8");
PORT_GFX_EXPORT(D3DDevice_SetVertexShaderInputDirect, "_D3DDevice_SetVertexShaderInputDirect@12");
PORT_GFX_EXPORT(D3DDevice_SetDepthClipPlanes, "_D3DDevice_SetDepthClipPlanes@12");
PORT_GFX_EXPORT(D3DDevice_SetTexture, "_D3DDevice_SetTexture@8");
PORT_GFX_EXPORT(D3DDevice_SetPalette, "_D3DDevice_SetPalette@8");
PORT_GFX_EXPORT(D3DDevice_SetIndices, "_D3DDevice_SetIndices@8");
PORT_GFX_EXPORT(D3DDevice_Begin, "_D3DDevice_Begin@4");
PORT_GFX_EXPORT(D3DDevice_End, "_D3DDevice_End@0");
PORT_GFX_EXPORT(D3DDevice_SetVertexData2s, "_D3DDevice_SetVertexData2s@12");
PORT_GFX_EXPORT(D3DDevice_SetVertexData4f, "_D3DDevice_SetVertexData4f@20");
PORT_GFX_EXPORT(D3DDevice_DrawVertices, "_D3DDevice_DrawVertices@12");
PORT_GFX_EXPORT(D3DDevice_DrawIndexedVertices, "_D3DDevice_DrawIndexedVertices@12");
PORT_GFX_EXPORT(D3DDevice_BeginPush, "_D3DDevice_BeginPush@4");
PORT_GFX_EXPORT(D3DDevice_EndPush, "_D3DDevice_EndPush@4");

/* the host's thread call: it gives as many more threads as this says; below 0, as many as are asked for */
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
static ssize_t test_full_write(void *file, char const *bytes, size_t count)
{
	if (!test_full_writes++)
	{
		errno = ENOSPC;
		return 0;
	}
	return (ssize_t)fwrite(bytes, 1, count, file);
}
static int test_full_close(void *file)
{
	return fclose(file);
}
FILE *fopen(char const *name, char const *mode)
{
	static FILE *(*real)(char const *, char const *);
	cookie_io_functions_t const full = { NULL, test_full_write, NULL, test_full_close };
	FILE *file;
	if (!real)
	{
		void *found = dlsym(RTLD_NEXT, "fopen64");
		memcpy(&real, &found, sizeof(real));
	}
	file = real(name, mode);
	return file && test_full_name && !strcmp(name, test_full_name) ? fopencookie(file, mode, full) : file;
}

/* what the device writes to the error output between the two calls, in a
   file with no name */
static int test_errors_before = -1;
static FILE *test_errors;
static void test_errors_begin(void)
{
	fflush(stderr);
	test_errors = tmpfile();
	test_errors_before = dup(2);
	dup2(fileno(test_errors), 2);
}
/* the text, up to the next call */
static char const *test_errors_end(void)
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

static D3DPRESENT_PARAMETERS test_parameters(void)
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

static struct D3DDevice *test_device(void)
{
	D3DPRESENT_PARAMETERS parameters = test_parameters();
	struct D3DDevice *device = NULL;
	port_Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, 0x40, &parameters, &device);
	return device;
}

/* one instruction: the position (output 0) is input 0 as it is */
static void test_program(void)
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
static struct { int32_t stream, offset, format; unsigned char flags[2]; short unused; } test_table[16];
static struct D3DResource test_header;
static void test_stream(DWORD physical, DWORD stride, DWORD offset, long format)
{
	static DWORD streams[1][3];
	int i;
	memset(test_table, 0, sizeof(test_table));
	for (i = 0; i < 16; i++)
		test_table[i].format = 2;
	test_table[0].format = (int32_t)format;
	test_header.Common = 1;
	test_header.Data = physical;
	streams[0][0] = (DWORD)(uintptr_t)&test_header;
	streams[0][1] = stride;
	streams[0][2] = offset;
	port_D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)(void *)test_table, 1,
		(D3DSTREAM_INPUT *)(void *)streams);
}

/* a draw from the streams in a process of its own: 1 it was drawn, 0 it
   was counted as not drawn, -1 it ended the process */
static unsigned test_children;
static int test_draw_alone(UINT start, UINT count, WORD const *indices)
{
	int status = 0;
	pid_t child;
	test_children++;
	fflush(NULL);
	child = fork();
	if (child == 0)
	{
		unsigned long drawn0, vertices, undrawn0, drawn1, undrawn1;
		alarm(20);
		signal(SIGSEGV, SIG_DFL);
		port_stream_counts(&drawn0, &vertices, &undrawn0);
		/* points out of sight: the vertices are read, no pixel is made */
		if (indices)
			port_D3DDevice_DrawIndexedVertices(D3DPT_POINTLIST, count, indices);
		else
			port_D3DDevice_DrawVertices(D3DPT_POINTLIST, start, count);
		port_stream_counts(&drawn1, &vertices, &undrawn1);
		_exit(drawn1 == drawn0 + 1 && undrawn1 == undrawn0 ? 1 : drawn1 == drawn0 && undrawn1 == undrawn0 + 1 ? 0 : 2);
	}
	if (child < 0 || waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status) > 1)
		return -1;
	return WEXITSTATUS(status);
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
	test_stream(end - 64, 16, 0, 0x42);
	test_check("the last vertices of the console's memory are drawn, from a first one and through indices",
		test_draw_alone(0, 4, NULL) == 1 && test_draw_alone(3, 1, NULL) == 1 && test_draw_alone(0, 4, four) == 1);
	test_check("a stream draw that goes one vertex past the end of the memory is counted and not made",
		test_draw_alone(1, 4, NULL) == 0 && test_draw_alone(4, 1, NULL) == 0);
	test_check("nor one whose first vertex and count pass the largest number", test_draw_alone(0xfffffffeu, 4, NULL) == 0);
	test_check("nor one through indices with one past the end among them",
		test_draw_alone(0, 4, past) == 0 && test_draw_alone(0, 4, last) == 0);
	port_D3DDevice_SetIndices(NULL, 1);
	test_check("nor one whose base takes its last index past it", test_draw_alone(0, 4, four) == 0 &&
		test_draw_alone(0, 3, four) == 1);
	port_D3DDevice_SetIndices(NULL, 0);
	test_stream(end - 64, 16, 0xffffffc0u, 0x42);
	test_check("nor one whose stream's offset passes the largest number", test_draw_alone(0, 4, NULL) == 0);
	test_stream(end - 64, 0, 0, 0x42);
	test_check("a stream of one vertex for all is read there whatever the index", test_draw_alone(0, 4, last) == 1);
	/* three bytes that end with the memory, a word of colour, two shorts */
	test_stream(end - 3, 3, 0, 0x34);
	i = test_draw_alone(0, 1, NULL) == 1 && test_draw_alone(1, 1, NULL) == 0;
	test_stream(end - 4, 4, 0, 0x40);
	i = i && test_draw_alone(0, 1, NULL) == 1 && test_draw_alone(1, 1, NULL) == 0;
	test_stream(end - 4, 4, 0, 0x25);
	i = i && test_draw_alone(0, 1, NULL) == 1 && test_draw_alone(1, 1, NULL) == 0;
	test_stream(end - 4, 4, 0, 0x16);
	i = i && test_draw_alone(0, 1, NULL) == 1 && test_draw_alone(1, 1, NULL) == 0;
	test_check("the last bytes, colour word, shorts and packed parts of the memory are read and none after them", i);
}

static void test_room(void)
{
	unsigned long drawn, vertices, undrawn0, undrawn1, runs0, runs1, faults;
	struct rlimit before, none;
	UINT const many = 600000u;
	char const *said;
	UINT i;
	int counted;
	float *place = (float *)port_video_pointer(PORT_VIDEO_PHYSICAL_END - 64);
	for (i = 0; i < 4; i++)
		place[i] = -5000.0f;
	/* one vertex for every index, out of sight */
	test_stream(PORT_VIDEO_PHYSICAL_END - 64, 0, 0, 0x42);
	port_stream_counts(&drawn, &vertices, &undrawn0);
	getrlimit(RLIMIT_AS, &before);
	none = before;
	none.rlim_cur = 1u << 20;
	test_errors_begin();
	setrlimit(RLIMIT_AS, &none);
	port_D3DDevice_DrawVertices(D3DPT_POINTLIST, 0, many);
	setrlimit(RLIMIT_AS, &before);
	port_stream_counts(&drawn, &vertices, &undrawn1);
	counted = undrawn1 == undrawn0 + 1;
	port_D3DDevice_DrawVertices(D3DPT_POINTLIST, 0, (1u << 20) + 1);
	said = test_errors_end();
	port_stream_counts(&drawn, &vertices, &undrawn1);
	test_check("a stream draw the host has no memory for is counted as not drawn, and so is one of more vertices than "
		"the device takes; a line says so once", counted && undrawn1 == undrawn0 + 2 &&
		strstr(said, "more vertices in one primitive") != NULL &&
		strstr(strstr(said, "more vertices in one primitive") + 1, "more vertices in one primitive") == NULL);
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
	struct rlimit before, none;
	char const *said;
	/* one vertex for every index */
	test_stream(PORT_VIDEO_PHYSICAL_END - 64, 0, 0, 0x42);
	getrlimit(RLIMIT_AS, &before);
	none = before;
	none.rlim_cur = 1u << 20;
	test_errors_begin();
	setrlimit(RLIMIT_AS, &none);
	port_D3DDevice_DrawVertices(D3DPT_POINTLIST, 0, many);
	setrlimit(RLIMIT_AS, &before);
	said = test_errors_end();
	test_check("a draw the host has no memory for the triangles of is counted as not drawn, and a line says that something "
		"is missing", room && port_target_counts.undrawn == undrawn + 1 && strstr(said, "no memory for a draw") != NULL);
}

/* the words written into the push buffer as the game writes its own */
static void test_push(DWORD const *words, int count)
{
	struct port_device_words *device = port_device_words();
	memcpy(device->push, words, (size_t)count * sizeof(DWORD));
	device->push += count;
}

static void test_push_order(void)
{
	/* register 9 as four bytes (immediate_draw_line_strip's word), and as floats */
	static DWORD const color[2] = { 0x41964, 0xff804020 }, other[2] = { 0x41964, 0xff0000ff };
	unsigned long read0, read1, passed;
	float const *nine = port_graphics.vertex_registers[9];
	int good;
	port_D3DDevice_SetVertexData4f(9, 0.0f, 0.0f, 0.0f, 0.0f);
	port_D3DDevice_Begin(D3DPT_LINESTRIP);
	test_push(color, 2);
	port_D3DDevice_SetVertexData2s(0, -30000, -30000);
	good = nine[0] == 32.0f / 255.0f && nine[1] == 64.0f / 255.0f && nine[2] == 128.0f / 255.0f && nine[3] == 1.0f;
	test_push(other, 2);
	port_D3DDevice_End();
	test_check("a vertex given by a call takes the colour the game wrote into the push buffer before it, and the end "
		"reads what was written before it", good && nine[0] == 1.0f && nine[1] == 0.0f);
	port_push_counts(&read0, &passed);
	test_push(color, 2);
	port_D3DDevice_SetDepthClipPlanes(0.25f, 512.0f, 0);
	port_push_counts(&read1, &passed);
	good = read1 == read0 + 2;
	test_push(other, 2);
	port_D3DDevice_SetPixelShader(0);
	port_push_counts(&read0, &passed);
	test_check("the words written before the depth clip planes are set, or the pixel shader cleared, are read first",
		good && read0 == read1 + 2);
}

static void test_constants_end(void)
{
	static float const four[4][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 }, { 9, 10, 11, 12 }, { 13, 14, 15, 16 } };
	/* what lies behind the constants */
	DWORD const *const program = port_graphics.vertex_program;
	DWORD const address = port_graphics.vertex_program_address;
	port_D3DDevice_SetVertexShaderConstantFast(94, four, 4);
	test_check("of four vertex constants from address 94 on the two past the last one, 95, are left out",
		!memcmp(port_graphics.vertex_constants[PORT_VERTEX_CONSTANTS - 2], four, 2 * sizeof(four[0])) &&
		port_graphics.vertex_program == program && port_graphics.vertex_program_address == address);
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

static unsigned test_video_used(void)
{
	size_t used, left;
	port_video_usage(&used, &left);
	return (unsigned)used;
}

static void test_set_and_released(void)
{
	unsigned const before = test_video_used();
	struct D3DTexture *texture = port_D3DDevice_CreateTexture2(64, 64, 1, 1, 0, 6, D3DRTYPE_TEXTURE), *next;
	struct D3DPalette *palette = port_D3DDevice_CreatePalette2(0);
	struct D3DSurface *surface;
	int kept, gone;
	port_D3DDevice_SetTexture(0, (struct D3DBaseTexture *)texture);
	port_D3DDevice_SetTexture(2, (struct D3DBaseTexture *)texture);
	port_D3DDevice_SetPalette(1, palette);
	port_D3DResource_Release((struct D3DResource *)texture);
	port_D3DResource_Release((struct D3DResource *)palette);
	kept = port_resource_lookup(texture) && port_resource_lookup(palette) && test_video_used() > before;
	next = port_D3DDevice_CreateTexture2(64, 64, 1, 1, 0, 6, D3DRTYPE_TEXTURE);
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
		kept && gone && !port_resource_lookup(next) && test_video_used() == before);
}

static void test_hours(void)
{
	unsigned const before = test_video_used();
	D3DPRESENT_PARAMETERS parameters = test_parameters();
	int i, good = 1;
	for (i = 0; i < 20000 && good; i++)
	{
		struct D3DTexture *texture = port_D3DDevice_CreateTexture2(32u << (i % 3), 32, 1, 0, 0, 6, D3DRTYPE_TEXTURE);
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
		good && test_video_used() == before);
	for (i = 0; i < 200; i++)
		port_D3DDevice_Reset(&parameters);
	test_check("200 resets to the same frame leave it so too", test_video_used() == before);
	for (i = 0; i < 40 && good; i++)
	{
		/* a texture set, and released by the game, when the device goes */
		struct D3DTexture *texture = port_D3DDevice_CreateTexture2(64, 64, 1, 1, 0, 6, D3DRTYPE_TEXTURE);
		port_D3DDevice_SetTexture(3, (struct D3DBaseTexture *)texture);
		port_D3DResource_Release((struct D3DResource *)texture);
		port_D3DDevice_Release();
		good = port_graphics.exists == 0 && test_video_used() == 0 && test_device() != NULL;
	}
	test_check("40 devices, each released with a texture still set and made again, leave none of the last one's memory",
		good && test_video_used() == before);
}

static void test_no_blank(void)
{
	char const *said;
	struct D3DDevice *device;
	port_D3DDevice_Release();
	test_threads_left = 0;
	test_errors_begin();
	device = test_device();
	said = test_errors_end();
	test_threads_left = -1;
	test_check("a host that gives no thread for the vertical blank: the device is made, and a line says what is missing",
		device && strstr(said, "no thread for the vertical blank") != NULL);
	port_D3DDevice_Swap(0);   /* returns, with no blank to wait for */
	port_D3DDevice_Release();
}

/* the most megabytes of addresses the calling thread is told are left */
static unsigned test_most_addresses(void)
{
	unsigned most = 4096;
	while (most && !port_addresses_left(most))
		most--;
	return most;
}

/* a thread with its stack near the program's start, as one has it once the addresses above are taken, is told of as
   many as the first thread */
static unsigned test_low_most;
static void *test_low_thread(void *unused)
{
	(void)unused;
	test_low_most = test_most_addresses();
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
	started = pthread_attr_setstack(&low, stack, sizeof(stack)) == 0 && pthread_create(&thread, &low, test_low_thread, NULL) == 0;
	if (started)
		pthread_join(thread, NULL);
	pthread_attr_destroy(&low);
	most = test_most_addresses();
	printf("megabytes of addresses left %u, for a thread whose stack lies low %u\n", most, test_low_most);
	/* (a few come and go with the C library's own memory for the thread) */
	test_check("the addresses left are as many for a thread whose stack lies low as for the first one",
		started && most > 0 && most < 4096 && test_low_most + 64 > most && test_low_most < most + 64);
}

/* a triangle through the software path's queue where the host gives so many threads to draw with, in a process of its
   own, as they are started once; what the device said, and whether the triangle was drawn */
static char const *test_triangle_with_threads(int threads, int *drawn)
{
	static float const places[3][2] = { { 0.0f, 0.0f }, { 200.0f, 0.0f }, { 0.0f, 200.0f } };
	DWORD const before = 0x12345678;
	int status = -1;
	pid_t child;
	test_errors_begin();
	fflush(NULL);
	child = fork();
	if (child == 0)
	{
		struct port_target back;
		DWORD *pixel;
		int i;
		alarm(20);
		if (!test_device() || !port_target_describe((struct D3DPixelContainer const *)port_graphics.render_target, &back))
			_exit(1);
		test_program();
		D3D__RenderState[D3DRS_COLORWRITEENABLE] = 0x1010101;
		D3D__RenderState[D3DRS_ZENABLE] = 0;
		/* a pixel inside the triangle */
		pixel = (DWORD *)(void *)(back.bits + 20 * back.pitch) + 20;
		*pixel = before;
		/* (draws are queued from the first wait on) */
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
	return test_errors_end();
}

static void test_no_drawing_threads(void)
{
	int none_drawn, two_drawn, all_drawn, none_told, two_told;
	setenv("HALO2_PORT_RASTER_THREADS", "4", 1);
	none_told = strstr(test_triangle_with_threads(0, &none_drawn), "no thread to draw with") != NULL;
	two_told = strstr(test_triangle_with_threads(2, &two_drawn), "fewer threads to draw with") != NULL;
	test_check("a host that gives no thread to draw with, or fewer than were asked for: the picture is drawn, and a line "
		"says why it is slow", none_drawn && none_told && two_drawn && two_told);
	test_check("and no such line where it gives them all", strstr(test_triangle_with_threads(-1, &all_drawn),
		"to draw with") == NULL && all_drawn);
	unsetenv("HALO2_PORT_RASTER_THREADS");
}

/* the notes: each thread gives a hundred messages at the same moment as the
   other three, then every message three times, from its own place in the
   list on; so in a few copies of the test one after another, each with the
   notes this one has given so far, as two threads must meet in a moment to
   show a table without its lock */
#define TEST_NOTES 300
#define TEST_NOTE_ROUNDS 8
static char test_notes[TEST_NOTES][32];
static int test_note_at[4];
static void *test_note_thread(void *number)
{
	int const first = (int)(intptr_t)number * 70;
	int i, k;
	/* the first hundred by all four at the same moment */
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
		test_errors_begin();
		fflush(NULL);
		child = fork();
		if (child == 0)
		{
			alarm(20);
			for (i = 0; i < 4; i++)
				if (pthread_create(&threads[i], NULL, test_note_thread, (void *)(intptr_t)i))
					_exit(1);
			for (i = 0; i < 4; i++)
				pthread_join(threads[i], NULL);
			fflush(stderr);
			_exit(0);
		}
		status = -1;
		if (child > 0)
			waitpid(child, &status, 0);
		said = test_errors_end();
		printed = 0;
		for (line = said; *line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : "")
		{
			if (sscanf(line, "note %d of the test", &i) == 1 && i >= 0 && i < TEST_NOTES)
			{
				printed++;
				if (++times[i] > most)
					most = times[i];
			}
			else
				others++;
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
static void test_record_words(int count)
{
	DWORD *push = port_D3DDevice_BeginPush(2 * (DWORD)count);
	int i;
	for (i = 0; i < count; i++)
	{
		*push++ = (1u << 18) | (0x100u + 4 * (DWORD)i);
		*push++ = 1;
	}
	port_D3DDevice_EndPush(push);
}

/* the bytes of a file; 0 where there is none */
static size_t test_file(char const *name, char *bytes, size_t room)
{
	FILE *file = fopen(name, "rb");
	size_t const count = file ? fread(bytes, 1, room, file) : 0;
	if (file)
		fclose(file);
	return count;
}

/* in a process of its own, before any other device: the table of 300 rows as the device goes; then a longer one, whose
   first part the disk refuses. A bit for each thing that is as it should be */
static int test_record_run(char const *name, char const *beside)
{
	static char before[65536], after[65536];
	size_t length;
	int good = 0;
	setenv("HALO2_PORT_PUSH_RECORD", name, 1);
	test_device();
	test_record_words(300);
	port_D3DDevice_Release();
	length = test_file(name, before, sizeof(before));
	good |= length > 12000 ? 1 : 0;
	test_device();
	test_record_words(400);
	test_full_name = beside;
	test_errors_begin();
	port_D3DDevice_Release();
	good |= strstr(test_errors_end(), "could not be written") ? 8 : 0;
	test_full_name = NULL;
	good |= test_full_writes > 1 && test_file(name, after, sizeof(after)) == length && !memcmp(before, after, length) ? 2 : 0;
	good |= access(beside, F_OK) != 0 ? 4 : 0;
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
	test_children++;
	waitpid(child, &status, 0);
	remove(name);
	remove(beside);
	status = WIFEXITED(status) ? WEXITSTATUS(status) : 0;
	test_check("the push recorder's table is written as the device goes", status & 1);
	test_check("a table that the disk refuses a part of leaves the one before as it is", (status & 2) != 0);
	test_check("and nothing beside it", (status & 4) != 0);
	test_check("and the log says so", (status & 8) != 0);
}

int main(void)
{
	/* the drawing is the host's processor's, with no window */
	unsetenv("HALO2_PORT_GRAPHICS");
	unsetenv("HALO2_PORT_WINDOW");
	test_record();
	if (!test_device())
	{
		printf("FAIL limits the test's device\n");
		return 1;
	}
	test_program();
	test_memory_end();
	/* (before test_room, whose draws are so large that the host may have no memory for one: each line is said once) */
	test_triangles_room();
	test_room();
	test_push_order();
	test_constants_end();
	test_pixel_shader();
	test_set_and_released();
	test_hours();
	test_no_blank();
	test_addresses();
	test_no_drawing_threads();
	test_many_notes();
	printf("limits checked %d, draws in a process of their own %u\n", test_checks, test_children);
	return test_done();
}
