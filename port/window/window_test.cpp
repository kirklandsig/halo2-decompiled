/* port/window/window_test.cpp: tests of the port's window (window.c and
   its backends) through the game's own input calls. Built the way a game
   object is (port/window/test.py: the port's clang command, <xtl.h> from
   port/platform), linked with the window's and the runtime's host code.
   The window library, SDL 2, runs with its off-screen or dummy video driver,
   or X11 without a display (test.py sets it). The test
   presents frames as the graphics device would and reads them back from
   the window's surface or the renderer, puts keyboard, mouse and window
   events in the library's own event queue, and reads the gamepad the
   runtime then gives the game (XGetDeviceChanges, XInputOpen,
   XInputGetState). The player's resizing is made through the library's
   own size call, as the window system's would be, and the full-screen
   switch through its keys in the event queue; the picture and its bars
   are checked against the rule docs/picture.md gives for them, worked out here
   again. One mode a run, the first argument: g_modes, run_mode and main
   have them all, and README.md, "Tests", says what most of them check.
   Each check prints "PASS <part> <what>" or "FAIL <part> <what>".

   Start at main. It handles the library checks and the tests that need
   no working window. It passes the other modes to run_mode, which finds
   each test by name. The six headers under "the modes" contain the tests.
   This file provides the helpers they share. */

#include "test.h"
#include "host_input.h"
#include "window.h"

/* the host's own calls, by their plain names */
extern "C" void *__cdecl host_dlopen(const char *name, int flags) __asm__("dlopen");
extern "C" void *__cdecl host_dlsym(void *library, const char *name) __asm__("dlsym");
extern "C" int __cdecl host_usleep(unsigned int microseconds) __asm__("usleep");
extern "C" void *__cdecl host_fopen(const char *path, const char *mode) __asm__("fopen");
extern "C" unsigned int __cdecl host_fread(void *data, unsigned int size, unsigned int count, void *file)
	__asm__("fread");
extern "C" int __cdecl host_fclose(void *file) __asm__("fclose");
/* window_backend.h has a helper that calls it, and the game's own stdlib.h does not declare it */
extern "C" void *__cdecl realloc(void *block, size_t size);
extern "C" int __cdecl host_pipe(int fds[2]) __asm__("pipe");
extern "C" int __cdecl host_write(int fd, const void *data, unsigned int size) __asm__("write");
extern "C" int __cdecl host_close(int fd) __asm__("close");
extern "C" int __cdecl host_fflush(void *file) __asm__("fflush");
extern "C" char *__cdecl host_getenv(const char *name) __asm__("getenv");
extern "C" int __cdecl host_kill(int pid, int signal) __asm__("kill");
extern "C" int __cdecl host_getpid(void) __asm__("getpid");
extern "C" int __cdecl host_snprintf(char *text, unsigned int size, const char *format, ...) __asm__("snprintf");
extern "C" int __cdecl host_clock_gettime(int clock, long *seconds_and_nanoseconds) __asm__("clock_gettime");
/* a signal's handler (the close-handler modes: the program's own
   handler of the interrupt signal); the call gives the one before */
typedef void (__cdecl *host_handler)(int number);
extern "C" host_handler __cdecl host_signal(int number, host_handler handler) __asm__("signal");

/* the calling thread's counts so far of the host's clock reads
   and lock takings, from every object of the program (window_test_calls.c,
   the calls wrapped by the linker: test.py) */
extern "C" void __cdecl window_test_calls(unsigned long *clock_reads, unsigned long *lock_takings);

/* Calls of window_backend.h that the tests use: a notch of the wheel as a backend hands it on, the name of the
   library backend's 2-D renderer, and the read-back of the frames it drew. They are written out here with __cdecl
   because that header names no calling convention, and this file's default is fast call (test.py). */
extern "C" void __cdecl port_window_on_wheel(int steps);
extern "C" const char *__cdecl port_window_library_renderer(void);
extern "C" void __cdecl port_window_library_keep_drawn(int on);
extern "C" const unsigned char *__cdecl port_window_library_drawn(unsigned int *width, unsigned int *height);

enum { HOST_RTLD_NOW = 2 };
enum { HOST_SIGINT = 2, HOST_SIGTERM = 15 };
/* the host's clocks: the steady one, and the calling thread's own CPU time */
enum { HOST_CLOCK_STEADY = 1, HOST_CLOCK_THREAD_CPU = 3 };

static double host_seconds(int clock)
{
	long now[2] = { 0, 0 };
	host_clock_gettime(clock, now);
	return (double)now[0] + (double)now[1] * 1e-9;
}

/* ---- the window library, as the test reaches it (README.md) ---- */

enum
{
	LIBRARY_EVENT_BYTES = 56, /* sizeof(SDL_Event) in SDL 2 */
	LIBRARY_VIDEO = 0x20, LIBRARY_RENDER_ACCELERATED = 0x2,
	LIBRARY_FULLSCREEN = 0x1, LIBRARY_SHOWN = 0x4, LIBRARY_HIDDEN = 0x8
};

union library_event
{
	unsigned int kind;
	struct { unsigned int kind, time, window; unsigned char what, unused1, unused2, unused3; int data1, data2; } window;
	struct
	{
		unsigned int kind, time, window;
		unsigned char pressed, repeat, unused1, unused2;
		int position, symbol;
		unsigned short modifiers;
		unsigned int unused3;
	} key;
	struct { unsigned int kind, time, window, which, buttons; int x, y, dx, dy; } motion;
	struct { unsigned int kind, time, window, which; unsigned char button, pressed, clicks, unused; int x, y; } button;
	struct { unsigned int kind, time, window, which; int x, y; unsigned int direction; } wheel;
	unsigned char bytes[LIBRARY_EVENT_BYTES];
};

struct library_format { unsigned int format; void *palette; unsigned char bits, bytes; };
struct library_surface { unsigned int flags; library_format *format; int width, height, pitch; void *pixels; };

enum
{
	LIBRARY_QUIT = 0x100, LIBRARY_WINDOW_EVENT = 0x200, LIBRARY_KEY_DOWN = 0x300, LIBRARY_KEY_UP = 0x301,
	LIBRARY_MOTION = 0x400, LIBRARY_BUTTON_DOWN = 0x401, LIBRARY_BUTTON_UP = 0x402, LIBRARY_WHEEL = 0x403,
	LIBRARY_FOCUS_GAINED = 12, LIBRARY_FOCUS_LOST = 13, LIBRARY_CLOSE = 14, LIBRARY_EXPOSED = 3,
	LIBRARY_SIZE_CHANGED = 6, LIBRARY_RENDER_TARGETS_RESET = 0x2000, LIBRARY_RENDER_DEVICE_RESET = 0x2001
};
#define LIBRARY_XRGB32 0x16161804u
#define LIBRARY_ARGB32 0x16362004u

struct library_mode { unsigned int format; int width, height, rate; void *data; };
struct library_rect { int x, y, width, height; };

static void *g_library;
static int (__cdecl *g_push)(library_event *event);
static void *(__cdecl *g_window_from_id)(unsigned int id);
static library_surface *(__cdecl *g_window_surface)(void *window);
static void (__cdecl *g_set_size)(void *window, int width, int height);
static int (__cdecl *g_desktop_mode)(int display, library_mode *mode);
static unsigned int (__cdecl *g_window_flags)(void *window);
static int (__cdecl *g_usable)(int display, library_rect *rect);
static int (__cdecl *g_screen_saver_on)(void);
/* the window hidden and shown again, as the window system would (the
   test's drivers cannot minimise a window; hidden is the same to the
   window) */
static void (__cdecl *g_hide)(void *window);
static void (__cdecl *g_show)(void *window);
/* a window's title as the library keeps it (the frame rate in the title) */
static const char *(__cdecl *g_get_title)(void *window);

static const char *library_file()
{
	const char *name = host_getenv("HALO2_PORT_WINDOW_LIBRARY");
	return name && *name ? name : "libSDL2-2.0.so.0";
}

static bool load_library()
{
	g_library = host_dlopen(library_file(), HOST_RTLD_NOW);
	if (!g_library)
		return false;
	*(void **)&g_push = host_dlsym(g_library, "SDL_PushEvent");
	*(void **)&g_window_from_id = host_dlsym(g_library, "SDL_GetWindowFromID");
	*(void **)&g_window_surface = host_dlsym(g_library, "SDL_GetWindowSurface");
	*(void **)&g_set_size = host_dlsym(g_library, "SDL_SetWindowSize");
	*(void **)&g_desktop_mode = host_dlsym(g_library, "SDL_GetDesktopDisplayMode");
	*(void **)&g_window_flags = host_dlsym(g_library, "SDL_GetWindowFlags");
	*(void **)&g_usable = host_dlsym(g_library, "SDL_GetDisplayUsableBounds");
	*(void **)&g_screen_saver_on = host_dlsym(g_library, "SDL_IsScreenSaverEnabled");
	*(void **)&g_hide = host_dlsym(g_library, "SDL_HideWindow");
	*(void **)&g_show = host_dlsym(g_library, "SDL_ShowWindow");
	*(void **)&g_get_title = host_dlsym(g_library, "SDL_GetWindowTitle");
	return g_push && g_window_from_id && g_window_surface && g_set_size && g_desktop_mode && g_window_flags;
}

/* Read the size and refresh rate of the test driver's only display. */
static library_mode desktop_mode()
{
	library_mode mode = {};
	g_desktop_mode(0, &mode);
	return mode;
}

/* whether SDL 2 is only a layer over SDL 3 here, as on newer Linux systems: its version's third number is 50 or more
   then. Its software renderer misses the first change of the window's size */
static bool library_is_layer_over_sdl3()
{
	void (__cdecl *ask)(unsigned char *version) = 0;
	unsigned char version[3] = { 0, 0, 0 };
	if (g_library)
		*(void **)&ask = host_dlsym(g_library, "SDL_GetVersion");
	if (ask)
		ask(version);
	return version[2] >= 50;
}

static void push(library_event *event)
{
	g_push(event);
}

static void push_key(int position, bool down)
{
	library_event event;
	test_fill(&event, 0, sizeof(event));
	event.kind = down ? LIBRARY_KEY_DOWN : LIBRARY_KEY_UP;
	event.key.pressed = down ? 1 : 0;
	event.key.position = position;
	push(&event);
}

/* Queue a complete key press between reads. */
static void push_key_tap(int position)
{
	push_key(position, true);
	push_key(position, false);
}

static void push_button(int button, bool down)
{
	library_event event;
	test_fill(&event, 0, sizeof(event));
	event.kind = down ? LIBRARY_BUTTON_DOWN : LIBRARY_BUTTON_UP;
	event.button.button = (unsigned char)button;
	event.button.pressed = down ? 1 : 0;
	event.button.clicks = 1;
	push(&event);
}

static void push_motion(int dx, int dy)
{
	library_event event;
	test_fill(&event, 0, sizeof(event));
	event.kind = LIBRARY_MOTION;
	event.motion.dx = dx;
	event.motion.dy = dy;
	push(&event);
}

/* turns the wheel by Y notches. A layer over SDL 3 gives a wheel's event that a program puts in its queue back with
   no notch in it, whatever its fields say. So there the notches go straight to the window, and only
   window_test_library.c tries their way through the events */
static void push_wheel(int y)
{
	library_event event;
	if (library_is_layer_over_sdl3())
	{
		port_window_on_wheel(y);
		return;
	}
	test_fill(&event, 0, sizeof(event));
	event.kind = LIBRARY_WHEEL;
	event.wheel.y = y;
	push(&event);
}

static void push_window(int what)
{
	library_event event;
	test_fill(&event, 0, sizeof(event));
	event.kind = LIBRARY_WINDOW_EVENT;
	event.window.what = (unsigned char)what;
	push(&event);
}

/* key positions (USB HID usage) */
enum
{
	KEY_A = 4, KEY_C = 6, KEY_D = 7, KEY_E = 8, KEY_F = 9, KEY_G = 10, KEY_I = 12, KEY_K = 14, KEY_L = 15, KEY_V = 25,
	KEY_Q = 20, KEY_S = 22, KEY_W = 26, KEY_1 = 30, KEY_ENTER = 40, KEY_ESCAPE = 41, KEY_TAB = 43, KEY_SPACE = 44,
	KEY_RIGHT = 79, KEY_LEFT = 80, KEY_DOWN = 81, KEY_UP = 82, KEY_LCTRL = 224, KEY_F10 = 67, KEY_F11 = 68,
	KEY_KEYPAD_ENTER = 88, KEY_LALT = 226, KEY_RSHIFT = 229, KEY_RALT = 230
};

/* ---- frames ---- */

#define FRAME_PITCH_MAX (2048 * 4 + 64)
static unsigned char g_frame[FRAME_PITCH_MAX * 1536];

/* a test frame: every pixel's blue, green and red from its place, its
   fourth byte a constant the window must not show */
static void make_frame(unsigned int width, unsigned int height, unsigned int pitch, unsigned int seed)
{
	for (unsigned int y = 0; y < height; y++)
		for (unsigned int x = 0; x < width; x++)
		{
			unsigned char *p = g_frame + y * pitch + x * 4;
			p[0] = (unsigned char)(x + seed);
			p[1] = (unsigned char)(y * 3 + seed);
			p[2] = (unsigned char)(x * 5 + y * 7);
			p[3] = 0x5a;
		}
}

/* Look up the library's window by the ID in the port's status. */
static void *test_window()
{
	struct port_window_status status;
	port_window_read_status(&status);
	return g_window_from_id(status.window_id);
}

/* the window's surface against the frame, each frame pixel scale x scale;
   the pixels that differ, or -1 when the surface cannot be read or is the wrong size */
static long compare_window(unsigned int width, unsigned int height, unsigned int pitch, unsigned int scale)
{
	void *window = test_window();
	library_surface *surface = window ? g_window_surface(window) : 0;
	if (!surface || !surface->pixels || !surface->format ||
		(surface->format->format != LIBRARY_XRGB32 && surface->format->format != LIBRARY_ARGB32))
		return -1;
	if ((unsigned int)surface->width != width * scale || (unsigned int)surface->height != height * scale)
		return -1;
	long wrong = 0;
	for (unsigned int y = 0; y < height * scale; y++)
		for (unsigned int x = 0; x < width * scale; x++)
		{
			const unsigned char *s = (const unsigned char *)surface->pixels + y * surface->pitch + x * 4;
			const unsigned char *f = g_frame + (y / scale) * pitch + (x / scale) * 4;
			if (s[0] != f[0] || s[1] != f[1] || s[2] != f[2])
				wrong++;
		}
	return wrong;
}

static bool library_mapped()
{
	/* the program's own map of its memory: the library's file among it? */
	static char text[1 << 20];
	void *file = host_fopen("/proc/self/maps", "r");
	if (!file)
		return false;
	unsigned int length = host_fread(text, 1, sizeof(text) - 1, file);
	host_fclose(file);
	text[length] = 0;
	const char *name = "libSDL2";
	for (unsigned int i = 0; i < length; i++)
	{
		unsigned int k = 0;
		while (name[k] && text[i + k] == name[k])
			k++;
		if (!name[k])
			return true;
	}
	return false;
}

/* ---- the gamepad as the game reads it ---- */

static XINPUT_STATE g_state;
static HANDLE g_pad;

static bool read_pad(HANDLE pad)
{
	test_fill(&g_state, 0, sizeof(g_state));
	return SUCCEEDED(XInputGetState(pad, &g_state));
}

static bool analog_is(int a, int b, int x, int y, int black, int white, int left_trigger, int right_trigger)
{
	const BYTE *buttons = g_state.Gamepad.bAnalogButtons;
	return buttons[0] == a && buttons[1] == b && buttons[2] == x && buttons[3] == y &&
		buttons[4] == black && buttons[5] == white && buttons[6] == left_trigger && buttons[7] == right_trigger;
}

static bool sticks_are(int lx, int ly, int rx, int ry)
{
	return g_state.Gamepad.sThumbLX == lx && g_state.Gamepad.sThumbLY == ly && g_state.Gamepad.sThumbRX == rx &&
		g_state.Gamepad.sThumbRY == ry;
}

static bool nothing_held()
{
	return g_state.Gamepad.wButtons == 0 && analog_is(0, 0, 0, 0, 0, 0, 0, 0) && sticks_are(0, 0, 0, 0);
}

static void start_input()
{
	XDEVICE_PREALLOC_TYPE types[] = { { XDEVICE_TYPE_GAMEPAD, 4 } };
	XInitDevices(1, types);
}

static int present_test_frame()
{
	make_frame(320, 240, 320 * 4, 9);
	return port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_ARGB8888);
}

/* Present a frame to open the window and open its gamepad for the game.
   Return true if the frame is shown and the gamepad opens. Check separately
   that the game sees the gamepad arrive on the expected port. */
static bool open_window_and_pad(int expect_port)
{
	DWORD insertions = 0, removals = 0;
	if (!present_test_frame())
		return false;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("gamepad", "the window plugs the keyboard and mouse into the lowest free port",
		status.port == expect_port && (insertions & (1u << expect_port)) != 0);
	g_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, (DWORD)status.port, XDEVICE_NO_SLOT, 0);
	TEST_CHECK("gamepad", "the game opens that port", g_pad != 0);
	return g_pad != 0;
}

/* ---- the modes ---- */

#include "window_test_picture.h"
#include "window_test_size.h"
#include "window_test_input.h"
#include "window_test_mouse_aim.h"
#include "window_test_counts.h"
#include "window_test_close.h"

/* whether the library makes an accelerated 2-D renderer on this
   host's driver (SDL_VIDEODRIVER, test.py), for a hidden window of
   its own, asked here without the window's code */
static bool library_accelerates()
{
	int (__cdecl *start)(unsigned int) = 0;
	void *(__cdecl *create)(const char *, int, int, int, int, unsigned int) = 0;
	void *(__cdecl *renderer)(void *, int, unsigned int) = 0;
	int (__cdecl *tell)(void *, unsigned int *) = 0;
	unsigned int info[32] = { 0 }; /* its name, its kinds (LIBRARY_RENDER_ACCELERATED is one) and more */
	void *made = 0;
	if (load_library())
	{
		*(void **)&start = host_dlsym(g_library, "SDL_Init");
		*(void **)&create = host_dlsym(g_library, "SDL_CreateWindow");
		*(void **)&renderer = host_dlsym(g_library, "SDL_CreateRenderer");
		*(void **)&tell = host_dlsym(g_library, "SDL_GetRendererInfo");
	}
	if (start && create && renderer && tell && start(LIBRARY_VIDEO) == 0)
	{
		void *window = create("accelerates", 0, 0, 64, 48, LIBRARY_HIDDEN);
		made = window ? renderer(window, -1, LIBRARY_RENDER_ACCELERATED) : 0;
	}
	return made != 0 && tell(made, info) == 0 && (info[1] & LIBRARY_RENDER_ACCELERATED) != 0;
}

/* the modes that take no word */
static const struct
{
	const char *name;
	void (*run)();
} g_modes[] = {
	{"frames", mode_frames}, {"input", mode_input}, {"late-input", mode_late_input},
	{"script-missing", mode_script_missing}, {"changes", mode_changes}, {"map", mode_map}, {"aim-map", mode_aim_map},
	{"map-file", mode_map_file}, {"beside-four", mode_beside_four}, {"beside-first", mode_beside_first},
	{"beside", mode_beside}, {"cost", mode_cost}, {"events", mode_events}, {"identical", mode_identical},
	{"renderer", mode_renderer}, {"lost", mode_lost}, {"filter", mode_filter}, {"vsync", mode_vsync},
	{"rate", mode_rate}, {"title", mode_title}, {"summary", mode_summary}, {"resize", mode_resize},
	{"fullscreen", mode_fullscreen}, {"fullscreen-start", mode_fullscreen_start},
	{"fullscreen-key", mode_fullscreen_key}, {"answer", mode_answer}};

/* Run the named mode with its arguments. Return true if the mode runs,
   even if a check fails. Return false for an unknown mode or too few
   arguments. The checks record their own failures in test_failures. */
static bool run_mode(const char *mode, int words, char **word)
{
	for (unsigned i = 0; i < sizeof(g_modes) / sizeof(g_modes[0]); i++)
		if (test_same(mode, g_modes[i].name))
		{
			g_modes[i].run();
			return true;
		}
	if (test_same(mode, "frame-file") && words > 0)
		mode_frame_file(word[0]);
	else if (test_same(mode, "script") || test_same(mode, "script-first"))
		mode_script(test_same(mode, "script-first"));
	else if (test_same(mode, "keys"))
		mode_keys(words > 0 ? word[0] : "0");
	else if (test_same(mode, "walk") && words > 1)
		mode_walk(word[0], word[1]);
	else if (test_same(mode, "aim") && words > 0)
		mode_aim(test_same(word[0], "1"));
	else if (test_same(mode, "scale-auto") && words > 1)
		mode_scale_auto(word[0], word[1]);
	else if (test_same(mode, "close") || test_same(mode, "quit"))
		mode_close(test_same(mode, "quit"));
	else if (test_same(mode, "close-handler") || test_same(mode, "quit-handler"))
		mode_close_handler(test_same(mode, "quit-handler"));
	else if (test_same(mode, "interrupt") || test_same(mode, "terminate"))
		mode_signal(test_same(mode, "interrupt") ? HOST_SIGINT : HOST_SIGTERM);
	else
		return false;
	return true;
}

int main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "";
	if (test_same(mode, "library") || test_same(mode, "accelerates"))
	{
		/* what this host has, for test.py */
		if (test_same(mode, "library"))
			printf("LIBRARY %s\n", !load_library() ? "no" : library_is_layer_over_sdl3() ? "yes, made on version 3" : "yes");
		else
			printf("ACCELERATES %s\n", library_accelerates() ? "yes" : "no");
		return 0;
	}
	/* (these three are about a window switched off or unable to open) */
	if (test_same(mode, "off"))
		mode_off();
	else if (test_same(mode, "no-library"))
		mode_without("without the window library the frame is not shown, and the run goes on");
	else if (test_same(mode, "no-display"))
		mode_without("without a display the frame is not shown, and the run goes on");
	else if (!load_library())
	{
		printf("FAIL test the window library cannot be loaded by the test\n");
		return 1;
	}
	else if (!run_mode(mode, argc - 2, argv + 2))
	{
		printf("FAIL test no such mode: %s\n", mode);
		return 1;
	}
	printf("done %d\n", test_failures);
	return test_failures ? 1 : 0;
}
