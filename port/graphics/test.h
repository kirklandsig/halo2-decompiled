/* port/graphics/test.h: what the graphics device's test programs share: the
   checks, a clock, the C library's calls, the D3D names the game declares itself
   and the window's state (test_window_line). The usual 32-bit tests are compiled
   the way the game's objects are (Microsoft ABI, the platform layer's <xtl.h>),
   so the game's calls use its own declarations and symbols. TEST_CHECK
   prints "PASS <call> <what>" or "FAIL <call> <what> (line <number>)".
   graphics_tools.py groups these lines by call. */
#ifndef PORT_GRAPHICS_TEST_H
#define PORT_GRAPHICS_TEST_H

#include <xtl.h>

/* the host's C library by its own names: port/compat's <stdio.h> opens
   files at the console's paths */
extern "C" int __cdecl printf(const char *format, ...);
extern "C" int __cdecl sprintf(char *text, const char *format, ...);
extern "C" int __cdecl fflush(void *file);
extern "C" void *__cdecl fopen(const char *path, const char *mode);
extern "C" int __cdecl fclose(void *file);
extern "C" char *__cdecl fgets(char *line, int size, void *file);
extern "C" int __cdecl fscanf(void *file, const char *format, ...);
extern "C" int __cdecl sscanf(const char *line, const char *format, ...);
extern "C" int __cdecl remove(const char *path);
extern "C" int __cdecl atoi(const char *text);
extern "C" void *__cdecl malloc(unsigned int size);
extern "C" void *__cdecl memset(void *block, int value, unsigned int size);
extern "C" int __cdecl memcmp(const void *a, const void *b, unsigned int size);
extern "C" int __cdecl strcmp(const char *a, const char *b);
extern "C" int __cdecl strncmp(const char *a, const char *b, unsigned int size);
extern "C" char *__cdecl strstr(const char *text, const char *part);
extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl setenv(const char *name, const char *value, int overwrite);
extern "C" int __cdecl unsetenv(const char *name);
extern "C" void __cdecl exit(int status);
extern "C" void __cdecl _exit(int status);
extern "C" int __cdecl usleep(unsigned int microseconds);

/* the steady clock, in milliseconds. Each system has a number of its own for
   it (<time.h>'s CLOCK_MONOTONIC). A wrong one may select another clock. The C
   library's long has eight bytes on 64-bit ARM, the game's four */
#ifdef PORT_ARM64_32
struct host_time { long long seconds, nanoseconds; };
#else
struct host_time { long seconds, nanoseconds; };
#endif
extern "C" int __cdecl clock_gettime(int clock, host_time *out);
#ifdef __APPLE__
#define HOST_STEADY_CLOCK 6
#else
#define HOST_STEADY_CLOCK 1
#endif

static inline double now_ms(void)
{
	host_time t;
	clock_gettime(HOST_STEADY_CLOCK, &t);
	return t.seconds * 1000.0 + t.nanoseconds / 1000000.0;
}

#include "test_looks.h"              /* what a test calls of the device beside the game's calls */
extern "C" int port_frame_left_out;  /* graphics_frames.h */

static int test_failures;

/* Releases the Vulkan device and returns 1 if the test has any failures, 0 otherwise.
   Call this at the end of main so the backend releases its device before any exit
   handler runs, as it does when the game exits. */
static inline int test_end(void)
{
	port_vulkan_end();
	return test_failures != 0;
}

#define TEST_CHECK(call, what, condition) \
	do { \
		if (condition) \
			printf("PASS %s %s\n", call, what); \
		else \
		{ \
			printf("FAIL %s %s (line %d)\n", call, what, __LINE__); \
			test_failures++; \
		} \
	} while (0)

/* Returns true if the block is nonnull and every byte reads back as written.
   The test overwrites the block with a pattern and leaves it there.
   Memory the game writes must have real storage. */
static inline bool test_writable(void *block, unsigned long size, unsigned char seed)
{
	unsigned char *bytes = (unsigned char *)block;
	unsigned long i;
	if (!block)
		return false;
	for (i = 0; i < size; i++)
		bytes[i] = (unsigned char)(seed + i * 7);
	for (i = 0; i < size; i++)
		if (bytes[i] != (unsigned char)(seed + i * 7))
			return false;
	return true;
}

/* the namespace the game declares itself (push_buffer_reserve.cpp,
   render_filters_and_visibility.cpp, render_device.cpp, fullscreen_passes.cpp) */
namespace D3D
{
	struct CDevice
	{
		void LazySetStateVB(DWORD value);
		static DWORD m_PushSegmentSize;
	};

	DWORD WINAPI SetFence(DWORD flags);
	DWORD volatile *WINAPI MakeRequestedSpace(DWORD fallback_size, DWORD requested_size);
	void __stdcall BlockOnResource(D3DResource *resource);
	namespace PixelJar
	{
		void __stdcall FindSurfaceWithinTexture(D3DPixelContainer *container, D3DCUBEMAP_FACES face, unsigned int level,
			BYTE **bits, DWORD *pitch, DWORD *width, DWORD *height, DWORD *slice);
	}
}

/* texture_creation.cpp */
extern "C" VOID WINAPI XGSetPaletteHeader(D3DPALETTESIZE, IDirect3DPalette8 *, UINT);

/* ---- the window (port/window), which the device hands drawn frames when wanted ---- */

#include "../window/window.h"

/* Return 1 if /proc/self/maps mentions libSDL2, 0 if absent and -1 if the map cannot be opened. */
static inline int test_window_library_loaded(void)
{
	char line[512];
	int loaded = 0;
	void *maps = fopen("/proc/self/maps", "r");
	if (!maps)
		return -1;
	while (fgets(line, sizeof(line), maps))
		loaded |= strstr(line, "libSDL2") != NULL;
	fclose(maps);
	return loaded;
}

/* Prints the window's state at the end of a frame test, before its "done" line, in two lines:
   "window <state> <frames shown> <width> <height> <scale> <library loaded>"
   (state 0 off, 1 open, 2 failed, 3 closed), then "window answers <made>
   <left out>" (port_target_window_answer_counts). With the window off,
   frame_tests.py expects no frames shown and no SDL2 loaded. With the
   window open, the display may lag by one frame on the software path
   or two on Vulkan. */
static inline void test_window_line(void)
{
	struct port_window_status status;
	unsigned long long answers[2] = {0, 0};
	port_window_read_status(&status);
	printf("window %d %lu %u %u %u %d\n", status.state, status.frames, status.width, status.height, status.scale,
		test_window_library_loaded());
	port_target_window_answer_counts(answers);
	printf("window answers %llu %llu\n", answers[0], answers[1]);
}

#endif
