/* port/window/window_test.cpp: tests of the port's window (window.c and
   its backends) through the game's own input calls. Built the way a game
   object is (port/window/test.py: the port's clang command, <xtl.h> from
   port/platform), linked with the window's and the runtime's host code.
   The window library runs with its off-screen or dummy video driver
   (test.py sets it), so no window ever reaches a display. The test
   presents frames as the graphics device would and reads them back from
   the library's surface of the window, puts keyboard, mouse and window
   events in the library's own event queue, and reads the gamepad the
   runtime then gives the game (XGetDeviceChanges, XInputOpen,
   XInputGetState). One mode a run (the first argument); each check prints
   "PASS <part> <what>" or "FAIL <part> <what>". */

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
extern "C" int __cdecl host_pipe(int fds[2]) __asm__("pipe");
extern "C" int __cdecl host_write(int fd, const void *data, unsigned int size) __asm__("write");
extern "C" int __cdecl host_fflush(void *file) __asm__("fflush");
extern "C" char *__cdecl host_getenv(const char *name) __asm__("getenv");
extern "C" int __cdecl host_kill(int pid, int signal) __asm__("kill");
extern "C" int __cdecl host_getpid(void) __asm__("getpid");

enum { HOST_RTLD_NOW = 2 };

/* ---- the window library, as the test reaches it (README.md) ---- */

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
	unsigned char bytes[56];
};

struct library_format { unsigned int format; void *palette; unsigned char bits, bytes; };
struct library_surface { unsigned int flags; library_format *format; int width, height, pitch; void *pixels; };

enum
{
	LIBRARY_QUIT = 0x100, LIBRARY_WINDOW_EVENT = 0x200, LIBRARY_KEY_DOWN = 0x300, LIBRARY_KEY_UP = 0x301,
	LIBRARY_MOTION = 0x400, LIBRARY_BUTTON_DOWN = 0x401, LIBRARY_BUTTON_UP = 0x402, LIBRARY_WHEEL = 0x403,
	LIBRARY_FOCUS_GAINED = 12, LIBRARY_FOCUS_LOST = 13, LIBRARY_CLOSE = 14
};
#define LIBRARY_XRGB32 0x16161804u
#define LIBRARY_ARGB32 0x16362004u

static void *g_library;
static int (__cdecl *g_push)(library_event *event);
static void *(__cdecl *g_window_from_id)(unsigned int id);
static library_surface *(__cdecl *g_window_surface)(void *window);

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
	return g_push && g_window_from_id && g_window_surface;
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

static void push_wheel(int y)
{
	library_event event;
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
	KEY_A = 4, KEY_C = 6, KEY_D = 7, KEY_E = 8, KEY_F = 9, KEY_G = 10, KEY_I = 12, KEY_J = 13, KEY_K = 14, KEY_L = 15,
	KEY_Q = 20, KEY_S = 22, KEY_W = 26, KEY_1 = 30, KEY_ENTER = 40, KEY_ESCAPE = 41, KEY_TAB = 43, KEY_SPACE = 44,
	KEY_RIGHT = 79, KEY_LEFT = 80, KEY_DOWN = 81, KEY_UP = 82, KEY_LCTRL = 224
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

/* the window's surface against the frame, each frame pixel scale x scale;
   the pixels that differ, or -1 when the surface cannot be read */
static long compare_window(unsigned int width, unsigned int height, unsigned int pitch, unsigned int scale)
{
	struct port_window_status status;
	port_window_read_status(&status);
	void *window = g_window_from_id(status.window_id);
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

static bool analog_is(int a0, int a1, int a2, int a3, int a4, int a5, int a6, int a7)
{
	const BYTE *b = g_state.Gamepad.bAnalogButtons;
	return b[0] == a0 && b[1] == a1 && b[2] == a2 && b[3] == a3 && b[4] == a4 && b[5] == a5 && b[6] == a6 && b[7] == a7;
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

static unsigned long g_frames_presented;

static int present_test_frame()
{
	make_frame(320, 240, 320 * 4, 9);
	g_frames_presented++;
	return port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

/* the window open and its gamepad opened for the game */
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

/* ---- modes ---- */

static void mode_frames()
{
	struct port_window_status status;
	TEST_CHECK("port_window_wanted", "HALO2_PORT_WINDOW=1 asks for a window", port_window_wanted() == 1);
	/* the device's back buffer as the frame file has it: 640 x 480, rows
	   with room after them, format 0x12 */
	unsigned int pitch = 640 * 4 + 64;
	make_frame(640, 480, pitch, 0);
	int shown = port_window_present(g_frame, 640, 480, pitch, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "the first frame opens the window and is shown", shown == 1 &&
		status.state == PORT_WINDOW_OPEN && status.frames == 1);
	TEST_CHECK("port_window_present", "the window is the frame's size times HALO2_PORT_WINDOW_SCALE (2)",
		status.width == 1280 && status.height == 960 && status.scale == 2);
	TEST_CHECK("port_window_present", "the library's surface holds the frame, each pixel 2 x 2 (the rows' room "
		"and the fourth byte left out)", compare_window(640, 480, pitch, 2) == 0);
	printf("NOTE backend: %s\n", status.backend);
	make_frame(640, 480, 640 * 4, 77);
	shown = port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_B);
	TEST_CHECK("port_window_present", "a frame of the other linear format (0x1e), rows end to end, replaces it",
		shown == 1 && compare_window(640, 480, 640 * 4, 2) == 0);
	make_frame(320, 240, 320 * 4, 31);
	shown = port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "a frame of another size resizes the window (320 x 240 -> 640 x 480)",
		shown == 1 && status.width == 640 && status.height == 480 && compare_window(320, 240, 320 * 4, 2) == 0);
	TEST_CHECK("port_window_present", "a format the window does not show is left out (0)",
		port_window_present(g_frame, 320, 240, 320 * 4, 0x05) == 0);
	TEST_CHECK("port_window_present", "a pitch shorter than the row is refused (0)",
		port_window_present(g_frame, 320, 240, 100, PORT_WINDOW_FORMAT_LINEAR_A) == 0);
	port_window_read_status(&status);
	TEST_CHECK("port_window_read_status", "three frames shown", status.frames == 3);
	/* 300 frames in a row: the window keeps up */
	for (int i = 0; i < 300; i++)
		port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "300 more frames shown", status.frames == 303);
}

/* the frame file the graphics device writes (HALO2_PORT_FRAME_FILE: a
   54-byte header, then the rows from the bottom one up, four bytes a
   pixel), shown as the device would hand it over */
static void mode_frame_file(const char *path)
{
	static unsigned char file_bytes[54 + 2048 * 1536 * 4];
	void *file = host_fopen(path, "rb");
	unsigned int length = file ? host_fread(file_bytes, 1, sizeof(file_bytes), file) : 0;
	if (file)
		host_fclose(file);
	unsigned int width = file_bytes[18] | file_bytes[19] << 8 | file_bytes[20] << 16 | (unsigned int)file_bytes[21] << 24;
	unsigned int height = file_bytes[22] | file_bytes[23] << 8 | file_bytes[24] << 16 | (unsigned int)file_bytes[25] << 24;
	bool ok = length >= 54 && file_bytes[0] == 'B' && file_bytes[1] == 'M' && file_bytes[28] == 32 && width && height &&
		width <= 2048 && height <= 1536 && length >= 54 + width * height * 4;
	TEST_CHECK("frame-file", "the frame file reads (a 32-bit picture)", ok);
	if (!ok)
		return;
	unsigned long sum = 0, lit = 0;
	for (unsigned int y = 0; y < height; y++)
		for (unsigned int x = 0; x < width * 4; x++)
		{
			unsigned char b = file_bytes[54 + (height - 1 - y) * width * 4 + x];
			g_frame[y * width * 4 + x] = b;
			sum = sum * 31 + b;
			if ((x & 3) != 3 && b)
				lit++;
		}
	int shown = port_window_present(g_frame, width, height, width * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("frame-file", "the game's frame is shown in a window of its size times the scale", shown == 1 &&
		status.width == width * status.scale && status.height == height * status.scale);
	TEST_CHECK("frame-file", "the library's surface holds the game's frame pixel for pixel",
		compare_window(width, height, width * 4, status.scale) == 0);
	printf("NOTE frame file: %u x %u, checksum %08lx, colour bytes not zero %lu\n", width, height, sum & 0xffffffffu, lit);
}

static void mode_input()
{
	struct port_window_status status;
	start_input();
	if (!open_window_and_pad(0))
		return;
	port_window_read_status(&status);
	TEST_CHECK("gamepad", "the runtime calls the window before each read of its port", status.before_read == 1);
	TEST_CHECK("gamepad", "a new keyboard gamepad reads nothing held", read_pad(g_pad) && nothing_held());

	push_window(LIBRARY_FOCUS_GAINED);
	present_test_frame();
	port_window_read_status(&status);
	TEST_CHECK("focus", "the focus asks for the mouse's capture", status.focused == 1 && status.capture_wanted == 1);
	printf("NOTE the library's answer to the capture on this driver: %s\n", status.captured ? "captured" : "refused");

	/* keys reach the read with no frame between: the call before the read
	   takes the waiting events on the presenting thread */
	unsigned long reads = status.reads;
	push_key(KEY_W, true);
	push_key(KEY_D, true);
	TEST_CHECK("keyboard", "W and D: the left stick up and right, at the game's read (no frame between)",
		read_pad(g_pad) && sticks_are(32767, 32767, 0, 0));
	port_window_read_status(&status);
	TEST_CHECK("keyboard", "the read went through the window's call before it", status.reads > reads);
	push_key(KEY_W, false);
	push_key(KEY_D, false);
	push_key(KEY_S, true);
	push_key(KEY_A, true);
	TEST_CHECK("keyboard", "S and A: down and left", read_pad(g_pad) && sticks_are(-32768, -32768, 0, 0));
	push_key(KEY_W, true);
	TEST_CHECK("keyboard", "W with S: the stick's y centred, A still left", read_pad(g_pad) &&
		sticks_are(-32768, 0, 0, 0));
	push_key(KEY_W, false);
	push_key(KEY_S, false);
	push_key(KEY_A, false);
	TEST_CHECK("keyboard", "every key up: nothing held", read_pad(g_pad) && nothing_held());

	push_key(KEY_SPACE, true);
	push_key(KEY_Q, true);
	push_key(KEY_E, true);
	push_key(KEY_1, true);
	TEST_CHECK("keyboard", "space, Q, E, 1: A, B, X, Y at 255", read_pad(g_pad) && analog_is(255, 255, 255, 255, 0, 0, 0, 0));
	push_key(KEY_SPACE, false);
	push_key(KEY_Q, false);
	push_key(KEY_E, false);
	push_key(KEY_1, false);
	push_key(KEY_G, true);
	push_key(KEY_F, true);
	TEST_CHECK("keyboard", "G and F: black and white", read_pad(g_pad) && analog_is(0, 0, 0, 0, 255, 255, 0, 0));
	push_key(KEY_G, false);
	push_key(KEY_F, false);
	push_key(KEY_UP, true);
	push_key(KEY_LEFT, true);
	push_key(KEY_ESCAPE, true);
	push_key(KEY_TAB, true);
	push_key(KEY_LCTRL, true);
	TEST_CHECK("keyboard", "up and left arrows, escape, tab, left control: the pad's up and left, start, back, the "
		"left stick's press", read_pad(g_pad) && g_state.Gamepad.wButtons == (0x01 | 0x04 | 0x10 | 0x20 | 0x40));
	push_key(KEY_UP, false);
	push_key(KEY_LEFT, false);
	push_key(KEY_ESCAPE, false);
	push_key(KEY_TAB, false);
	push_key(KEY_LCTRL, false);
	push_key(KEY_DOWN, true);
	push_key(KEY_RIGHT, true);
	push_key(KEY_ENTER, true);
	TEST_CHECK("keyboard", "down and right arrows, enter: the pad's down and right, A", read_pad(g_pad) &&
		g_state.Gamepad.wButtons == (0x02 | 0x08) && analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	push_key(KEY_DOWN, false);
	push_key(KEY_RIGHT, false);
	push_key(KEY_ENTER, false);
	push_key(KEY_I, true);
	push_key(KEY_L, true);
	TEST_CHECK("keyboard", "I and L: the right stick up and right", read_pad(g_pad) && sticks_are(0, 0, 32767, 32767));
	push_key(KEY_I, false);
	push_key(KEY_L, false);
	TEST_CHECK("keyboard", "all up again", read_pad(g_pad) && nothing_held());

	/* the mouse */
	push_button(1, true);
	push_button(3, true);
	push_button(2, true);
	TEST_CHECK("mouse", "left and right buttons: the right and left triggers; the middle: the right stick's press",
		read_pad(g_pad) && analog_is(0, 0, 0, 0, 0, 0, 255, 255) && g_state.Gamepad.wButtons == 0x80);
	push_button(1, false);
	push_button(3, false);
	push_button(2, false);
	present_test_frame();
	host_usleep(30000);
	push_motion(30, 15);
	present_test_frame();
	TEST_CHECK("mouse", "motion right and down: the right stick right and down, past the game's dead zone (9000)",
		read_pad(g_pad) && g_state.Gamepad.sThumbRX > 9000 && g_state.Gamepad.sThumbRY < -9000 &&
		g_state.Gamepad.sThumbLX == 0 && g_state.Gamepad.sThumbLY == 0);
	short faster_x = g_state.Gamepad.sThumbRX;
	TEST_CHECK("mouse", "the same state at a second read before the next frame", read_pad(g_pad) &&
		g_state.Gamepad.sThumbRX == faster_x);
	host_usleep(30000);
	present_test_frame();
	TEST_CHECK("mouse", "no motion since: the stick back in the middle", read_pad(g_pad) && sticks_are(0, 0, 0, 0));
	host_usleep(30000);
	push_motion(-3, 0);
	present_test_frame();
	TEST_CHECK("mouse", "a slow motion left: left, still past the dead zone, less than the fast one",
		read_pad(g_pad) && g_state.Gamepad.sThumbRX < -9000 && -g_state.Gamepad.sThumbRX < faster_x);
	host_usleep(30000);
	present_test_frame();
	read_pad(g_pad);

	/* the wheel: Y down for two reads, then up for one */
	push_wheel(1);
	bool first = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[3] == 255;
	bool second = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[3] == 255;
	bool third = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[3] == 0;
	TEST_CHECK("mouse", "a wheel notch: Y held for two reads, then let go", first && second && third);
	push_wheel(-2);
	int presses = 0, previous = 0;
	for (int i = 0; i < 12; i++)
	{
		read_pad(g_pad);
		int now = g_state.Gamepad.bAnalogButtons[3] == 255;
		if (now && !previous)
			presses++;
		previous = now;
	}
	TEST_CHECK("mouse", "two notches the other way: two presses of Y", presses == 2);

	/* the focus lost lets go of everything */
	push_key(KEY_W, true);
	push_button(1, true);
	TEST_CHECK("focus", "held: W and the left button", read_pad(g_pad) && g_state.Gamepad.sThumbLY == 32767 &&
		g_state.Gamepad.bAnalogButtons[7] == 255);
	push_window(LIBRARY_FOCUS_LOST);
	TEST_CHECK("focus", "the focus lost: nothing stays held", read_pad(g_pad) && nothing_held());
	port_window_read_status(&status);
	TEST_CHECK("focus", "the focus lost: the capture let go", status.focused == 0 && status.capture_wanted == 0 &&
		status.captured == 0);
	push_key(KEY_W, false);
	push_button(1, false);
	push_window(LIBRARY_FOCUS_GAINED);
	read_pad(g_pad);
	port_window_read_status(&status);
	TEST_CHECK("focus", "the focus back: the capture asked for again", status.capture_wanted == 1);
	printf("NOTE events handled %lu, reads %lu\n", status.events, status.reads);
}

static void mode_map()
{
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_key(KEY_K, true);
	TEST_CHECK("map", "the last keyboard line rules: K is A", read_pad(g_pad) && analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	push_key(KEY_K, false);
	push_key(KEY_SPACE, true);
	push_key(KEY_W, true);
	TEST_CHECK("map", "keys the line does not bind do nothing (space, W)", read_pad(g_pad) && nothing_held());
	push_key(KEY_SPACE, false);
	push_key(KEY_W, false);
	push_key(KEY_ENTER, true);
	push_key(KEY_RIGHT, true);
	TEST_CHECK("map", "enter is start, the right arrow the left stick's right half", read_pad(g_pad) &&
		g_state.Gamepad.wButtons == 0x10 && sticks_are(32767, 0, 0, 0));
	push_key(KEY_ENTER, false);
	push_key(KEY_RIGHT, false);
	push_key(KEY_C, true);
	TEST_CHECK("map", "a key by its position number (key6, C) is B", read_pad(g_pad) &&
		analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	push_key(KEY_C, false);
	push_button(5, true);
	TEST_CHECK("map", "the fifth mouse button is the right trigger", read_pad(g_pad) &&
		analog_is(0, 0, 0, 0, 0, 0, 0, 255));
	push_button(5, false);
	present_test_frame();
	host_usleep(30000);
	push_motion(0, 20);
	present_test_frame();
	TEST_CHECK("map", "mousey~: the mouse's y turned round (down is up)", read_pad(g_pad) &&
		g_state.Gamepad.sThumbRY > 9000 && g_state.Gamepad.sThumbRX == 0);
}

static void mode_map_file()
{
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_key(KEY_A, true);
	TEST_CHECK("map", "a map file's keyboard line: A (the key) is X", read_pad(g_pad) &&
		analog_is(0, 0, 255, 0, 0, 0, 0, 0));
	push_key(KEY_A, false);
	push_key(KEY_E, true);
	TEST_CHECK("map", "the file's last keyboard line replaces its first and the default (E binds nothing)",
		read_pad(g_pad) && nothing_held());
}

/* the keyboard's port beside a gamepad of the event-device backend: each
   reads its own */
static void send_pad_event(int fd, unsigned short type, unsigned short code, long value)
{
	struct { unsigned long seconds, microseconds; unsigned short type, code; long value; } event;
	test_fill(&event, 0, sizeof(event));
	event.type = type;
	event.code = code;
	event.value = value;
	host_write(fd, &event, sizeof(event));
}

static void mode_beside()
{
	start_input();
	Sleep(50);
	if (!open_window_and_pad(0))
		return;
	int fds[2];
	host_pipe(fds);
	int pad_port = port_evdev_attach(fds[0]);
	TEST_CHECK("beside", "a gamepad of the event-device backend takes the next port", pad_port == 1);
	DWORD insertions = 0, removals = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, 0);
	TEST_CHECK("beside", "the game sees it and opens it", (insertions & 2) != 0 && pad != 0);
	send_pad_event(fds[1], 1, 0x130, 1); /* its A down */
	send_pad_event(fds[1], 0, 0, 0);     /* the report */
	bool seen = false;
	for (int i = 0; i < 2000 && !seen; i++)
	{
		seen = read_pad(pad) && g_state.Gamepad.bAnalogButtons[0] == 255;
		if (!seen)
			Sleep(1);
	}
	TEST_CHECK("beside", "the gamepad's A reaches its port", seen);
	TEST_CHECK("beside", "the keyboard's port does not see it", read_pad(g_pad) && nothing_held());
	push_key(KEY_Q, true);
	TEST_CHECK("beside", "the keyboard's Q reaches the keyboard's port", read_pad(g_pad) &&
		analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	TEST_CHECK("beside", "the gamepad's port keeps its own state", read_pad(pad) && analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	push_key(KEY_Q, false);
}

static void mode_close(bool quit)
{
	start_input();
	present_test_frame();
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("close", "the window is open", status.state == PORT_WINDOW_OPEN);
	if (quit)
	{
		library_event event;
		test_fill(&event, 0, sizeof(event));
		event.kind = LIBRARY_QUIT;
		push(&event);
	}
	else
		push_window(LIBRARY_CLOSE);
	host_fflush(0);
	present_test_frame();
	/* the run must be over by now */
	Sleep(3000);
	TEST_CHECK("close", "the program ended at the close", false);
}

/* Ctrl+C and the termination signal after the library has started: the
   library's own handlers are off, so each keeps its default (the process
   ends by it, with no frame and no event read) */
static void mode_signal(int number)
{
	start_input();
	present_test_frame();
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("signals", "the window is open", status.state == PORT_WINDOW_OPEN);
	host_fflush(0);
	host_kill(host_getpid(), number);
	Sleep(3000);
	TEST_CHECK("signals", "the signal ended the program", false);
}

static void mode_without(const char *why)
{
	struct port_window_status status;
	start_input();
	int first = present_test_frame();
	int second = present_test_frame();
	port_window_read_status(&status);
	TEST_CHECK("fallback", why, first == 0 && second == 0 && status.state == PORT_WINDOW_FAILED &&
		port_window_wanted() == 0);
	DWORD insertions = 0, removals = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK("fallback", "no keyboard gamepad is plugged in", insertions == 0 && status.port == -1);
}

static void mode_off()
{
	struct port_window_status status;
	start_input();
	TEST_CHECK("fallback", "without HALO2_PORT_WINDOW=1 no window is asked for", port_window_wanted() == 0);
	int shown = present_test_frame();
	port_window_read_status(&status);
	TEST_CHECK("fallback", "without the switch a frame is not shown and the window stays off", shown == 0 &&
		status.state == PORT_WINDOW_OFF && status.port == -1);
	TEST_CHECK("fallback", "without the switch the window library is not loaded", !library_mapped());
}

int main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "";
	if (test_same(mode, "library"))
	{
		/* whether this host has the window library at all */
		printf("LIBRARY %s\n", load_library() ? "yes" : "no");
		return 0;
	}
	if (test_same(mode, "off"))
		mode_off();
	else if (test_same(mode, "no-library"))
		mode_without("without the window library the frame is not shown, and the run goes on");
	else if (test_same(mode, "no-display"))
		mode_without("without a display the frame is not shown, and the run goes on");
	else
	{
		if (!load_library())
		{
			printf("FAIL test the window library cannot be loaded by the test\n");
			return 1;
		}
		if (test_same(mode, "frames"))
			mode_frames();
		else if (test_same(mode, "frame-file") && argc > 2)
			mode_frame_file(argv[2]);
		else if (test_same(mode, "input"))
			mode_input();
		else if (test_same(mode, "map"))
			mode_map();
		else if (test_same(mode, "map-file"))
			mode_map_file();
		else if (test_same(mode, "beside"))
			mode_beside();
		else if (test_same(mode, "close"))
			mode_close(false);
		else if (test_same(mode, "quit"))
			mode_close(true);
		else if (test_same(mode, "interrupt"))
			mode_signal(2);
		else if (test_same(mode, "terminate"))
			mode_signal(15);
		else
		{
			printf("FAIL test no such mode: %s\n", mode);
			return 1;
		}
	}
	printf("done %d\n", test_failures);
	return test_failures ? 1 : 0;
}
