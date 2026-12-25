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
   XInputGetState). The player's resizing is made through the library's
   own size call, as the window system's would be, and the full-screen
   switch through its keys in the event queue; the picture and its bars
   are checked against the rule README.md gives for them, worked out here
   again. One mode a run (the first argument); each check prints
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

/* the library backend's 2-D renderer, for tests (window_backend.h) */
extern "C" const char *__cdecl port_window_library_renderer(void);
extern "C" void __cdecl port_window_library_keep_drawn(int on);
extern "C" const unsigned char *__cdecl port_window_library_drawn(unsigned int *width, unsigned int *height);

enum { HOST_RTLD_NOW = 2 };
/* the host's clocks: the steady one, and the calling thread's own CPU time */
enum { HOST_CLOCK_STEADY = 1, HOST_CLOCK_THREAD_CPU = 3 };

static double host_seconds(int clock)
{
	long now[2] = { 0, 0 };
	host_clock_gettime(clock, now);
	return (double)now[0] + (double)now[1] * 1e-9;
}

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
/* the mode of the display a window is on (its refresh rate, for the wait
   for the display's refresh) */
static int (__cdecl *g_window_mode)(void *window, library_mode *mode);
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
	*(void **)&g_window_mode = host_dlsym(g_library, "SDL_GetWindowDisplayMode");
	*(void **)&g_get_title = host_dlsym(g_library, "SDL_GetWindowTitle");
	return g_push && g_window_from_id && g_window_surface && g_set_size && g_desktop_mode && g_window_flags;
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
	KEY_A = 4, KEY_C = 6, KEY_D = 7, KEY_E = 8, KEY_F = 9, KEY_G = 10, KEY_I = 12, KEY_J = 13, KEY_K = 14, KEY_L = 15, KEY_V = 25,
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

/* ---- the picture in a window of another size (README.md, "The
   picture"), worked out here again from its rule ---- */

struct fit { unsigned int x, y, width, height; };

static unsigned int setting_number(const char *text, const char **end)
{
	unsigned int value = 0;
	while (*text >= '0' && *text <= '9')
		value = value * 10 + (unsigned int)(*text++ - '0');
	*end = text;
	return value;
}

/* the shape: the frame's own, or a third wider with HALO2_PORT_WIDESCREEN=1 */
static void shape_of(unsigned int frame_width, unsigned int frame_height, unsigned int *across, unsigned int *down)
{
	const char *wide = host_getenv("HALO2_PORT_WIDESCREEN");
	const bool third = wide && test_same(wide, "1");
	*across = third ? frame_width * 4 : frame_width;
	*down = third ? frame_height * 3 : frame_height;
}

/* x rounded to the nearest whole number, halves up */
static unsigned int nearest(double x)
{
	return (unsigned int)(x + 0.5);
}

/* the largest picture of the shape that fits the area (with
   HALO2_PORT_WINDOW_FIT=whole: the frame's height times the largest whole
   factor that fits, when one does), centred */
static fit expected_fit(unsigned int frame_width, unsigned int frame_height, unsigned int area_width,
	unsigned int area_height)
{
	unsigned int across, down, width = 0, height = 0;
	shape_of(frame_width, frame_height, &across, &down);
	const char *how = host_getenv("HALO2_PORT_WINDOW_FIT");
	if (how && test_same(how, "whole"))
		for (unsigned int k = area_height / frame_height; k >= 1 && !height; k--)
			if (nearest((double)frame_height * k * across / down) <= area_width)
				height = frame_height * k, width = nearest((double)frame_height * k * across / down);
	if (!height)
	{
		if ((double)area_width / area_height <= (double)across / down)
			width = area_width, height = nearest((double)area_width * down / across);
		else
			height = area_height, width = nearest((double)area_height * across / down);
	}
	fit f = { (area_width - width) / 2, (area_height - height) / 2, width, height };
	return f;
}

/* the window's natural size for a frame: its height times the scale, the
   width of the shape */
static void natural_size(unsigned int frame_width, unsigned int frame_height, unsigned int scale, unsigned int *width,
	unsigned int *height)
{
	unsigned int across, down;
	shape_of(frame_width, frame_height, &across, &down);
	*height = frame_height * scale;
	*width = nearest((double)*height * across / down);
}

/* an area of pixels (rows area_pitch bytes apart) against the frame
   fitted into it: the status's picture must be the rule's, each picture
   pixel the frame's pixel nearest its centre, each other pixel black. The
   pixels that differ (a wrong place counts as all of them). With near
   given, a picture pixel whose centre lies on the edge between two frame
   pixels (within a sixteenth of a frame pixel of it, across or down) and
   that is the frame's pixel on the edge's other side is counted there and
   not as wrong: another scaler (the renderer's) rounds such a tie its own
   way. Any other pixel is wrong, so a picture one pixel out of place
   still fails */
static long compare_fitted_area(const unsigned char *area, unsigned int area_width, unsigned int area_height,
	unsigned int area_pitch, unsigned int width, unsigned int height, unsigned int pitch, long *near)
{
	struct port_window_status status;
	port_window_read_status(&status);
	fit f = expected_fit(width, height, area_width, area_height);
	if (status.width != area_width || status.height != area_height || status.picture_x != f.x ||
		status.picture_y != f.y || status.picture_width != f.width || status.picture_height != f.height)
		return (long)area_width * area_height;
	long wrong = 0;
	if (near)
		*near = 0;
	for (unsigned int y = 0; y < area_height; y++)
		for (unsigned int x = 0; x < area_width; x++)
		{
			const unsigned char *s = area + y * area_pitch + x * 4;
			if (x < f.x || x >= f.x + f.width || y < f.y || y >= f.y + f.height)
			{
				if (s[0] || s[1] || s[2])
					wrong++;
				continue;
			}
			double ux = ((2.0 * (x - f.x) + 1) * width) / (2.0 * f.width);
			double uy = ((2.0 * (y - f.y) + 1) * height) / (2.0 * f.height);
			unsigned int fx = (unsigned int)ux, fy = (unsigned int)uy;
			const unsigned char *p = g_frame + fy * pitch + fx * 4;
			if (s[0] == p[0] && s[1] == p[1] && s[2] == p[2])
				continue;
			bool over = false;
			if (near)
			{
				/* the places allowed across and down: the rule's, and the
				   one over an edge the centre lies on */
				const double edge = 1.0 / 16;
				int across[2] = { 0, 0 }, down[2] = { 0, 0 };
				across[1] = ux - fx < edge ? -1 : ux - fx > 1 - edge ? 1 : 0;
				down[1] = uy - fy < edge ? -1 : uy - fy > 1 - edge ? 1 : 0;
				for (int i = 0; i < 2 && !over; i++)
					for (int k = 0; k < 2 && !over; k++)
					{
						int nx = (int)fx + across[i], ny = (int)fy + down[k];
						if ((i == 0 && k == 0) || nx < 0 || ny < 0 || nx >= (int)width || ny >= (int)height)
							continue;
						const unsigned char *q = g_frame + (unsigned int)ny * pitch + (unsigned int)nx * 4;
						over = s[0] == q[0] && s[1] == q[1] && s[2] == q[2];
					}
			}
			if (over)
				(*near)++;
			else
				wrong++;
		}
	return wrong;
}

/* the window's surface against the frame fitted into it (above), or -1
   when the surface cannot be read */
static long compare_fitted(unsigned int width, unsigned int height, unsigned int pitch)
{
	struct port_window_status status;
	port_window_read_status(&status);
	void *window = g_window_from_id(status.window_id);
	library_surface *surface = window ? g_window_surface(window) : 0;
	if (!surface || !surface->pixels || !surface->format ||
		(surface->format->format != LIBRARY_XRGB32 && surface->format->format != LIBRARY_ARGB32))
		return -1;
	return compare_fitted_area((const unsigned char *)surface->pixels, (unsigned int)surface->width,
		(unsigned int)surface->height, (unsigned int)surface->pitch, width, height, pitch, 0);
}

static void *test_window()
{
	struct port_window_status status;
	port_window_read_status(&status);
	return g_window_from_id(status.window_id);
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
	TEST_CHECK("port_window_present", "the display's screen saver is held off while the window is open (the "
		"library's own default, not turned round)", g_screen_saver_on && g_screen_saver_on() == 0);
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
	TEST_CHECK("port_window_present", "300 more frames shown", status.frames == 303 && status.undrawn == 0);
	/* hidden (or minimised): nothing drawn, and the window's events still
	   answered; shown again: the next frame drawn whole */
	if (!g_hide || !g_show)
	{
		TEST_CHECK("port_window_present", "the library's calls to hide and show a window are there", false);
		return;
	}
	unsigned long events = status.events;
	g_hide(test_window());
	push_key(4, true);
	make_frame(320, 240, 320 * 4, 45);
	shown = port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "a hidden window draws nothing: 0, the frame counted as not drawn and not as "
		"shown, the window's own surface left as it was", shown == 0 && status.frames == 303 &&
		status.undrawn == 1 && compare_window(320, 240, 320 * 4, 2) > 0);
	TEST_CHECK("port_window_present", "and answers its events still (a key's press taken)", status.events > events);
	for (int i = 0; i < 9; i++)
		port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "10 frames while hidden, none drawn", status.frames == 303 &&
		status.undrawn == 10);
	g_show(test_window());
	make_frame(320, 240, 320 * 4, 46);
	shown = port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	TEST_CHECK("port_window_present", "shown again: the next frame drawn whole and counted", shown == 1 &&
		status.frames == 304 && status.undrawn == 10 && compare_window(320, 240, 320 * 4, 2) == 0);
	push_key(4, false);
	port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

static int present(unsigned int width, unsigned int height, unsigned int seed)
{
	make_frame(width, height, width * 4, seed);
	return port_window_present(g_frame, width, height, width * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

static bool window_is(unsigned int width, unsigned int height)
{
	struct port_window_status status;
	port_window_read_status(&status);
	return status.width == width && status.height == height;
}

/* the player's resizing (made through the library's own size call, as the
   window system's would be) and the window's following of the frames'
   size; run with the default fit, HALO2_PORT_WINDOW_FIT=whole and
   HALO2_PORT_WIDESCREEN=1 (test.py), the checks the same */
static void mode_resize()
{
	struct port_window_status status;
	unsigned int width, height;
	start_input();
	TEST_CHECK("resize", "the first frame opens the window", present(320, 240, 1) == 1);
	natural_size(320, 240, 2, &width, &height);
	port_window_read_status(&status);
	printf("NOTE resize: the first window %u x %u, picture %u x %u at %u, %u\n", status.width, status.height,
		status.picture_width, status.picture_height, status.picture_x, status.picture_y);
	TEST_CHECK("resize", "the window opens at the frame's height times the scale, the shape's width",
		window_is(width, height) && status.player_sized == 0);
	/* the library's flag that lets the player drag the window's edges
	   (0x20 in its window flags) */
	TEST_CHECK("resize", "the window is one the player can resize", (g_window_flags(test_window()) & 0x20u) != 0);
	TEST_CHECK("resize", "the picture fills it (or keeps the shape asked for, with bars)",
		compare_fitted(320, 240, 320 * 4) == 0);
	present(400, 300, 2);
	natural_size(400, 300, 2, &width, &height);
	TEST_CHECK("resize", "a frame of another size: the window follows it while the player has not resized it",
		window_is(width, height) && compare_fitted(400, 300, 400 * 4) == 0);
	g_set_size(test_window(), 1000, 500);
	present(400, 300, 3);
	port_window_read_status(&status);
	printf("NOTE resize: the player's 1000 x 500, picture %u x %u at %u, %u\n", status.picture_width,
		status.picture_height, status.picture_x, status.picture_y);
	TEST_CHECK("resize", "the player's size (1000 x 500): the picture keeps its shape, centred, black bars at the "
		"sides", window_is(1000, 500) && status.player_sized == 1 && compare_fitted(400, 300, 400 * 4) == 0);
	present(640, 400, 4);
	TEST_CHECK("resize", "a frame of another shape (640 x 400) in the player's window: the window keeps its size, the "
		"picture is fitted again", window_is(1000, 500) && compare_fitted(640, 400, 640 * 4) == 0);
	/* a frame of the window's own shape (not the size the window would
	   have for it, which would make the window follow it) fills it; the
	   next one leaves bars where that picture was: they must be made
	   black, not left as they were */
	present(400, 200, 13);
	present(400, 300, 14);
	TEST_CHECK("resize", "bars where the frame before had its picture are black again",
		window_is(1000, 500) && compare_fitted(400, 300, 400 * 4) == 0);
	/* the player's resize just before a frame of another size: the
	   window's size now decides, not the last frame's */
	natural_size(640, 400, 2, &width, &height);
	g_set_size(test_window(), (int)width, (int)height);
	present(640, 400, 4);
	g_set_size(test_window(), 900, 600);
	present(320, 200, 4);
	TEST_CHECK("resize", "the player resizes the window just before a frame of another size: the player's size stays",
		window_is(900, 600) && compare_fitted(320, 200, 320 * 4) == 0);
	present(640, 400, 4);
	g_set_size(test_window(), 400, 700);
	present(640, 400, 5);
	TEST_CHECK("resize", "a tall narrow window (400 x 700): the bars above and below",
		window_is(400, 700) && compare_fitted(640, 400, 640 * 4) == 0);
	g_set_size(test_window(), 200, 150);
	present(640, 400, 6);
	TEST_CHECK("resize", "a window smaller than the frame (200 x 150): the frame made smaller, by the nearest pixel",
		window_is(200, 150) && compare_fitted(640, 400, 640 * 4) == 0);
	g_set_size(test_window(), 1001, 777);
	present(640, 400, 7);
	TEST_CHECK("resize", "an odd size (1001 x 777)", window_is(1001, 777) && compare_fitted(640, 400, 640 * 4) == 0);
	/* a change of size reported in a frame's events (as the display's
	   server reports the player's drag): the frame is shown again at once */
	port_window_read_status(&status);
	unsigned long frames = status.frames, redraws = status.redraws;
	push_window(LIBRARY_SIZE_CHANGED);
	present(640, 400, 8);
	port_window_read_status(&status);
	TEST_CHECK("resize", "a change of size in the frame's events: the same frame is shown again at once",
		status.frames == frames + 1 && status.redraws == redraws + 1 && compare_fitted(640, 400, 640 * 4) == 0);
	push_window(LIBRARY_EXPOSED);
	present(640, 400, 9);
	port_window_read_status(&status);
	TEST_CHECK("resize", "a part of the window uncovered: the same", status.redraws == redraws + 2);
	present(640, 400, 10);
	port_window_read_status(&status);
	TEST_CHECK("resize", "and no redraw without such an event", status.redraws == redraws + 2);
	/* the natural size again: the window follows the frames once more */
	natural_size(640, 400, 2, &width, &height);
	g_set_size(test_window(), (int)width, (int)height);
	present(640, 400, 11);
	port_window_read_status(&status);
	TEST_CHECK("resize", "the player gives the window the frames' size back: it is not the player's size any more",
		window_is(width, height) && status.player_sized == 0);
	present(320, 240, 12);
	natural_size(320, 240, 2, &width, &height);
	TEST_CHECK("resize", "and follows the next frame of another size again", window_is(width, height) &&
		compare_fitted(320, 240, 320 * 4) == 0);
}

/* full screen: the key (F11), Alt+Enter, a frame of another size there,
   the way back */
static void mode_fullscreen()
{
	struct port_window_status status;
	library_mode mode;
	start_input();
	if (!open_window_and_pad(0))
		return;
	/* the display's size, once the library has started */
	test_fill(&mode, 0, sizeof(mode));
	g_desktop_mode(0, &mode);
	printf("NOTE fullscreen: the driver's display is %d x %d\n", mode.width, mode.height);
	present(320, 200, 1);
	TEST_CHECK("fullscreen", "a window of the frame's size times the scale (640 x 400), not full screen",
		window_is(640, 400) && compare_fitted(320, 200, 320 * 4) == 0);
	push_key(KEY_F11, true);
	TEST_CHECK("fullscreen", "F11 is the window's: it does not reach the game", read_pad(g_pad) && nothing_held());
	present(320, 200, 2);
	port_window_read_status(&status);
	printf("NOTE fullscreen: picture %u x %u at %u, %u\n", status.picture_width, status.picture_height,
		status.picture_x, status.picture_y);
	TEST_CHECK("fullscreen", "F11: full screen, the window the display's size",
		status.fullscreen == 1 && status.switches == 1 && window_is((unsigned int)mode.width, (unsigned int)mode.height));
	TEST_CHECK("fullscreen", "the picture keeps its shape there, centred, with black bars",
		compare_fitted(320, 200, 320 * 4) == 0);
	push_key(KEY_F11, false);
	TEST_CHECK("fullscreen", "nor does its release", read_pad(g_pad) && nothing_held());
	present(640, 480, 3);
	TEST_CHECK("fullscreen", "a frame of another size in full screen: the window stays, the picture is fitted again",
		window_is((unsigned int)mode.width, (unsigned int)mode.height) && compare_fitted(640, 480, 640 * 4) == 0);
	push_key(KEY_F11, true);
	push_key(KEY_F11, false);
	present(320, 200, 4);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "F11 again: a window as before, the frame's size times the scale",
		status.fullscreen == 0 && status.switches == 2 && window_is(640, 400) && compare_fitted(320, 200, 320 * 4) == 0);
	/* Alt+Enter: Enter is A in the default map, but not with Alt held */
	push_key(KEY_LALT, true);
	push_key(KEY_ENTER, true);
	TEST_CHECK("fullscreen", "Alt+Enter: Enter does not reach the game as A", read_pad(g_pad) && nothing_held());
	present(320, 200, 5);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "Alt+Enter: full screen", status.fullscreen == 1 && status.switches == 3 &&
		compare_fitted(320, 200, 320 * 4) == 0);
	push_key(KEY_ENTER, false);
	push_key(KEY_LALT, false);
	TEST_CHECK("fullscreen", "nor its release", read_pad(g_pad) && nothing_held());
	push_key(KEY_RALT, true);
	push_key(KEY_KEYPAD_ENTER, true);
	push_key(KEY_KEYPAD_ENTER, false);
	push_key(KEY_RALT, false);
	present(320, 200, 6);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "the right Alt with the keypad's Enter: a window again", status.fullscreen == 0 &&
		status.switches == 4 && window_is(640, 400));
	push_key(KEY_ENTER, true);
	TEST_CHECK("fullscreen", "Enter without Alt is A again", read_pad(g_pad) && analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	push_key(KEY_ENTER, false);
	push_key(KEY_F11, true);
	push_key(KEY_F11, false);
	push_key(KEY_F11, true);
	push_key(KEY_F11, false);
	present(320, 200, 7);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "F11 twice between two frames: the window as it was", status.fullscreen == 0 &&
		status.switches == 4);
	/* the focus lost while the key is down: it comes up elsewhere */
	push_key(KEY_F11, true);
	push_window(LIBRARY_FOCUS_LOST);
	push_window(LIBRARY_FOCUS_GAINED);
	present(320, 200, 8);
	push_key(KEY_F11, true);
	present(320, 200, 9);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "after the focus was lost with F11 down, F11 switches again", status.switches == 6 &&
		status.fullscreen == 0);
	push_key(KEY_F11, false);
	/* Alt+Enter, and the focus lost before Enter comes up (its release
	   then goes to another window): Enter alone must be A again */
	push_key(KEY_LALT, true);
	push_key(KEY_ENTER, true);
	push_window(LIBRARY_FOCUS_LOST);
	push_window(LIBRARY_FOCUS_GAINED);
	present(320, 200, 10);
	/* (the game's last read had Enter down, further up) */
	TEST_CHECK("fullscreen", "with the focus lost nothing is held", read_pad(g_pad) && nothing_held());
	push_key(KEY_ENTER, true);
	TEST_CHECK("fullscreen", "after the focus was lost during Alt+Enter, Enter alone is A again", read_pad(g_pad) &&
		analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	push_key(KEY_ENTER, false);
}

/* the last frame the renderer drew, read back before its hand-over,
   against the frame fitted into it (compare_fitted_area, near pixels
   counted apart); -1 when none was read */
static long compare_drawn(unsigned int width, unsigned int height, unsigned int pitch, long *near)
{
	unsigned int area_width = 0, area_height = 0;
	const unsigned char *drawn = port_window_library_drawn(&area_width, &area_height);
	if (!drawn)
		return -1;
	return compare_fitted_area(drawn, area_width, area_height, area_width * 4, width, height, pitch, near);
}

/* the picture as the window shows it, by the way it draws: the renderer's
   read-back, or the window's surface. A renderer's ties on the edges of
   frame pixels rounded the other way are allowed (none can come at a
   whole scale up to 8) and added to g_near */
static long g_near;
static bool shown_right(unsigned int width, unsigned int height, unsigned int pitch, bool whole)
{
	if (!port_window_library_renderer())
		return compare_fitted(width, height, pitch) == 0;
	long near = 0;
	long wrong = compare_drawn(width, height, pitch, &near);
	struct port_window_status status;
	port_window_read_status(&status);
	g_near += near;
	if (wrong != 0 || (whole && near != 0))
	{
		printf("NOTE renderer: %ld pixels wrong, %ld ties the other way, in %u x %u (picture %u x %u at %u, %u)\n", wrong,
			near, status.width, status.height, status.picture_width, status.picture_height, status.picture_x,
			status.picture_y);
		return false;
	}
	return true;
}

static bool text_has(const char *text, const char *part)
{
	for (; *text; text++)
	{
		unsigned int k = 0;
		while (part[k] && text[k] == part[k])
			k++;
		if (!part[k])
			return true;
	}
	return false;
}

/* the frames drawn by the library's 2-D renderer or the window's surface,
   as HALO2_PORT_WINDOW_RENDERER and the driver give (test.py runs it with
   each setting on both drivers and names what it expects in
   WINDOW_TEST_RENDERER: a renderer's name, "none" for the window's
   surface, "accelerated" for any but the software one), at scale 4. Each picture is read back as the window draws
   it: the renderer's frames before their hand-over to the display, the
   surface's from the surface. Every later size is within the first
   window's 1280 x 960: the off-screen driver's drawing buffer for the
   accelerated renderer keeps the size the window had when the renderer
   was made (a window on a display has one that follows the window) */
static void mode_renderer()
{
	struct port_window_status status;
	library_mode mode;
	const char *expect = host_getenv("WINDOW_TEST_RENDERER");
	port_window_library_keep_drawn(1);
	start_input();
	/* the device's form: rows with room after them, the fourth byte set */
	unsigned int pitch = 320 * 4 + 64;
	make_frame(320, 240, pitch, 5);
	int shown = port_window_present(g_frame, 320, 240, pitch, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	const char *name = port_window_library_renderer();
	printf("NOTE renderer: %s; the window: %s\n", name ? name : "none (the window's surface draws)", status.backend);
	TEST_CHECK("renderer", "the first frame opens the window and is shown", shown == 1 &&
		status.state == PORT_WINDOW_OPEN && status.frames == 1);
	bool as_expected = expect && (test_same(expect, "none") ? name == 0 :
		test_same(expect, "accelerated") ? (name != 0 && !test_same(name, "software")) :
		(name != 0 && test_same(name, expect)));
	TEST_CHECK("renderer", "the way to draw is the one the setting and the driver give", as_expected);
	TEST_CHECK("renderer", "the window's line names the renderer while one draws, and none while the surface does",
		name ? text_has(status.backend, ", renderer ") && text_has(status.backend, name) :
		!text_has(status.backend, "renderer"));
	TEST_CHECK("renderer", "the frame at scale 4 (the rows' room and the fourth byte left out)",
		window_is(1280, 960) && shown_right(320, 240, pitch, true));
	if (name)
	{
		TEST_CHECK("renderer", "the renderer's drawing is read back before its hand-over, the window's size",
			compare_drawn(320, 240, pitch, 0) >= 0);
	}
	make_frame(320, 240, 320 * 4, 6);
	shown = port_window_present(g_frame, 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_B);
	TEST_CHECK("renderer", "a frame of the other format, rows end to end, replaces it",
		shown == 1 && shown_right(320, 240, 320 * 4, true));
	/* a frame of another size: the window follows it (the texture of the
	   frame's size made again), and back */
	present(160, 120, 7);
	TEST_CHECK("renderer", "a frame of another size (160 x 120): the window follows it (640 x 480)",
		window_is(640, 480) && shown_right(160, 120, 160 * 4, true));
	present(320, 240, 8);
	TEST_CHECK("renderer", "and the first size again (1280 x 960)", window_is(1280, 960) &&
		shown_right(320, 240, 320 * 4, true));
	/* the player's sizes: the picture fitted with bars */
	g_set_size(test_window(), 1000, 500);
	present(320, 240, 9);
	TEST_CHECK("renderer", "the player's 1000 x 500: the picture keeps its shape, black bars at the sides",
		window_is(1000, 500) && shown_right(320, 240, 320 * 4, false));
	present(400, 200, 10);
	present(320, 240, 11);
	TEST_CHECK("renderer", "bars where the frame before had its picture are black again",
		window_is(1000, 500) && shown_right(320, 240, 320 * 4, false));
	g_set_size(test_window(), 400, 700);
	present(320, 240, 12);
	TEST_CHECK("renderer", "a tall narrow window (400 x 700): the bars above and below",
		window_is(400, 700) && shown_right(320, 240, 320 * 4, false));
	g_set_size(test_window(), 200, 150);
	present(320, 240, 13);
	TEST_CHECK("renderer", "a window smaller than the frame (200 x 150): the frame made smaller",
		window_is(200, 150) && shown_right(320, 240, 320 * 4, false));
	g_set_size(test_window(), 1001, 777);
	present(320, 240, 14);
	TEST_CHECK("renderer", "an odd size (1001 x 777)", window_is(1001, 777) && shown_right(320, 240, 320 * 4, false));
	/* a change of size in a frame's events: the frame again at once */
	port_window_read_status(&status);
	unsigned long frames = status.frames, redraws = status.redraws;
	push_window(LIBRARY_SIZE_CHANGED);
	present(320, 240, 15);
	port_window_read_status(&status);
	TEST_CHECK("renderer", "a change of size in the frame's events: the same frame shown again at once",
		status.frames == frames + 1 && status.redraws == redraws + 1 && shown_right(320, 240, 320 * 4, false));
	/* the renderer's device lost (its event, as a graphics card's reset
	   sends it): the frame's texture is made again and the frame shown
	   again at once; the targets' event shows it again too */
	library_event event;
	test_fill(&event, 0, sizeof(event));
	event.kind = LIBRARY_RENDER_DEVICE_RESET;
	push(&event);
	present(320, 240, 16);
	port_window_read_status(&status);
	TEST_CHECK("renderer", "the renderer's device lost: the frame shown again at once, right",
		status.redraws == redraws + 2 && shown_right(320, 240, 320 * 4, false));
	test_fill(&event, 0, sizeof(event));
	event.kind = LIBRARY_RENDER_TARGETS_RESET;
	push(&event);
	present(320, 240, 17);
	port_window_read_status(&status);
	TEST_CHECK("renderer", "its drawing targets lost: the same", status.redraws == redraws + 3 &&
		shown_right(320, 240, 320 * 4, false));
	/* full screen, and back */
	test_fill(&mode, 0, sizeof(mode));
	g_desktop_mode(0, &mode);
	g_set_size(test_window(), 640, 480);
	present(320, 240, 18);
	push_key(KEY_F11, true);
	push_key(KEY_F11, false);
	present(320, 240, 19);
	port_window_read_status(&status);
	printf("NOTE renderer: full screen %u x %u, picture %u x %u at %u, %u\n", status.width, status.height,
		status.picture_width, status.picture_height, status.picture_x, status.picture_y);
	TEST_CHECK("renderer", "F11: full screen, the display's size, the picture fitted with bars",
		status.fullscreen == 1 && window_is((unsigned int)mode.width, (unsigned int)mode.height) &&
		shown_right(320, 240, 320 * 4, false));
	present(640, 480, 20);
	TEST_CHECK("renderer", "a frame of another size in full screen", shown_right(640, 480, 640 * 4, false));
	push_key(KEY_F11, true);
	push_key(KEY_F11, false);
	present(320, 240, 21);
	port_window_read_status(&status);
	TEST_CHECK("renderer", "F11 again: the window as before", status.fullscreen == 0 && window_is(640, 480) &&
		shown_right(320, 240, 320 * 4, true));
	/* many frames: the window keeps up, the drawing unchanged */
	port_window_library_keep_drawn(0);
	port_window_read_status(&status);
	frames = status.frames;
	for (int i = 0; i < 200; i++)
		present_test_frame();
	port_window_library_keep_drawn(1);
	present(320, 240, 22);
	port_window_read_status(&status);
	TEST_CHECK("renderer", "200 frames more, then the drawing still right", status.frames == frames + 201 &&
		shown_right(320, 240, 320 * 4, true));
	/* hidden: nothing drawn; shown again: the next frame drawn */
	if (g_hide && g_show)
	{
		g_hide(test_window());
		int hidden_shown = present(320, 240, 23);
		port_window_read_status(&status);
		TEST_CHECK("renderer", "hidden: nothing drawn (0, the frame counted as not drawn)", hidden_shown == 0 &&
			status.frames == frames + 201 && status.undrawn == 1);
		g_show(test_window());
		hidden_shown = present(320, 240, 24);
		port_window_read_status(&status);
		TEST_CHECK("renderer", "shown again: the next frame drawn, right", hidden_shown == 1 &&
			status.frames == frames + 202 && status.undrawn == 1 && shown_right(320, 240, 320 * 4, true));
	}
	else
		TEST_CHECK("renderer", "the library's calls to hide and show a window are there", false);
	TEST_CHECK("renderer", "the renderer, if any, drew to the end (no fall back to the surface on the way)",
		(port_window_library_renderer() != 0) == (name != 0));
	printf("NOTE renderer: %ld picture pixels whose centre lies on an edge between two frame pixels came from the "
		"other side of it\n", g_near);
}

/* ---- the wait for the display's refresh (HALO2_PORT_WINDOW_VSYNC,
   README.md "Waiting for the display's refresh") ----

   test.py names the renderer the run must have (WINDOW_TEST_RENDERER, as
   in the renderer mode) and whether its hand-overs must wait
   (WINDOW_TEST_REFRESH: waits, or none) and, where they wait, whether the
   wait can be timed on this driver (WINDOW_TEST_REFRESH_TIMED: 1 for the
   library's software renderer, which waits by its own clock at the
   display's rate; the off-screen driver's accelerated renderer takes the
   wait, but its drawing buffer is never shown, so nothing waits there).
   The display's refresh rate the window told is printed for test.py,
   which finds it in the opening line. */
static void mode_vsync()
{
	enum { FRAMES = 30 };
	struct port_window_status status;
	const char *expect = host_getenv("WINDOW_TEST_RENDERER");
	const char *refresh = host_getenv("WINDOW_TEST_REFRESH");
	const char *timed = host_getenv("WINDOW_TEST_REFRESH_TIMED");
	bool waits = refresh && test_same(refresh, "waits");
	start_input();
	int shown = present(320, 240, 31);
	port_window_read_status(&status);
	const char *name = port_window_library_renderer();
	printf("NOTE vsync: renderer %s; waits %d at %d Hz; the window: %s\n", name ? name : "none (the window's surface)",
		status.refresh_wait, status.refresh_hertz, status.backend);
	TEST_CHECK("vsync", "the first frame opens the window and is shown", shown == 1 &&
		status.state == PORT_WINDOW_OPEN && status.frames == 1);
	bool as_expected = expect && (test_same(expect, "none") ? name == 0 :
		test_same(expect, "accelerated") ? (name != 0 && !test_same(name, "software")) :
		(name != 0 && test_same(name, expect)));
	TEST_CHECK("vsync", "the way to draw is the one the setting and the driver give", as_expected);
	TEST_CHECK("vsync", waits ? "the window's drawing waits for the display's refresh" :
		"the window's drawing does not wait for the display's refresh", status.refresh_wait == (waits ? 1 : 0));
	/* the rate the library gives for the window's display, asked here
	   apart from the window's code (0 where it knows none) */
	library_mode display;
	test_fill(&display, 0, sizeof(display));
	int rate = g_window_mode && g_window_mode(test_window(), &display) == 0 && display.rate > 0 &&
		display.rate < 1000 ? display.rate : 0;
	printf("NOTE vsync: the library gives the window's display a refresh rate of %d Hz (0: none)\n", rate);
	TEST_CHECK("vsync", "the refresh rate the window tells is the library's for the window's display, and only "
		"with the wait", status.refresh_hertz == (waits ? rate : 0));
	unsigned long first_show = status.show_microseconds, first_wait = status.wait_microseconds;
	double began = host_seconds(HOST_CLOCK_STEADY);
	for (int i = 0; i < FRAMES; i++)
		shown += present(320, 240, 32 + (unsigned int)i);
	double took = host_seconds(HOST_CLOCK_STEADY) - began;
	port_window_read_status(&status);
	unsigned long waited = status.wait_microseconds - first_wait, showing = status.show_microseconds - first_show;
	printf("NOTE vsync: %d frames took %.1f ms by the test's clock; the window's showing %.1f ms, of which its "
		"hand-overs while waiting %.1f ms\n", (int)FRAMES, took * 1e3, showing / 1e3, waited / 1e3);
	TEST_CHECK("vsync", "every frame shown", shown == FRAMES + 1 && status.frames == FRAMES + 1);
	if (waits)
	{
		TEST_CHECK("vsync", "the hand-overs' time is counted apart, as a part of the showing's",
			waited > 0 && waited <= showing && status.wait_microseconds <= status.show_microseconds);
		if (timed && test_same(timed, "1"))
		{
			/* at the display's rate (60 Hz when the library knows none), 30
			   frames span at least about 29 refreshes: a fifth of that is
			   left for the clocks' own steps */
			double hertz = status.refresh_hertz > 0 ? status.refresh_hertz : 60.0;
			double least = (FRAMES - 1) / hertz * 0.8;
			TEST_CHECK("vsync", "the frames come no faster than the display's refresh (by the test's clock, and in "
				"the window's waiting hand-overs)", took >= least && waited >= least * 1e6 * 0.9);
		}
	}
	else
		TEST_CHECK("vsync", "no time counted as waiting", status.wait_microseconds == 0);
	/* hidden: nothing drawn, so no hand-over and no wait */
	if (g_hide && g_show)
	{
		unsigned long before = status.wait_microseconds, undrawn = status.undrawn;
		g_hide(test_window());
		for (int i = 0; i < 5; i++)
			present(320, 240, 70 + (unsigned int)i);
		port_window_read_status(&status);
		TEST_CHECK("vsync", "hidden: nothing drawn and no wait", status.undrawn == undrawn + 5 &&
			status.wait_microseconds == before);
		g_show(test_window());
		port_window_library_keep_drawn(1);
		shown = present(320, 240, 80);
		port_window_read_status(&status);
		TEST_CHECK("vsync", "shown again: drawn right, and the wait as before", shown == 1 &&
			status.refresh_wait == (waits ? 1 : 0) && (waits ? status.wait_microseconds > before :
			status.wait_microseconds == 0) && shown_right(320, 240, 320 * 4, true));
	}
	else
		TEST_CHECK("vsync", "the library's calls to hide and show a window are there", false);
}

/* ---- the picture's filter (README.md, "Sharp or smooth pixels"), worked
   out here again from its rule ---- */

/* a frame for the filter: every colour byte of every pixel from a hash of
   its place, so that neighbours differ by much and a blend of the wrong
   pixels, or at the wrong place, is far from the rule's */
static void make_noise_frame(unsigned int width, unsigned int height, unsigned int pitch, unsigned int seed)
{
	for (unsigned int y = 0; y < height; y++)
		for (unsigned int x = 0; x < width; x++)
		{
			unsigned char *p = g_frame + y * pitch + x * 4;
			for (unsigned int c = 0; c < 3; c++)
			{
				unsigned int h = (x * 73856093u) ^ (y * 19349663u) ^ ((c + 1) * 83492791u) ^ (seed * 2654435761u);
				h ^= h >> 13;
				h *= 0x5bd1e995u;
				h ^= h >> 15;
				p[c] = (unsigned char)h;
			}
			p[3] = 0x5a;
		}
}

/* the filter the test expects: HALO2_PORT_WINDOW_FILTER's word, nearest
   for any other */
static int filter_asked()
{
	const char *how = host_getenv("HALO2_PORT_WINDOW_FILTER");
	return how && test_same(how, "linear") ? 1 : how && test_same(how, "sharp") ? 2 : 0;
}

/* one colour byte of the magnified frame (each frame pixel factor_x
   across and factor_y down), its place held to the frame's edges */
static double magnified_byte(unsigned int width, unsigned int height, unsigned int pitch, unsigned int factor_x,
	unsigned int factor_y, int i, int j, int c)
{
	int last_i = (int)(width * factor_x) - 1, last_j = (int)(height * factor_y) - 1;
	i = i < 0 ? 0 : i > last_i ? last_i : i;
	j = j < 0 ? 0 : j > last_j ? last_j : j;
	return g_frame[(unsigned int)j / factor_y * pitch + (unsigned int)i / factor_x * 4 + (unsigned int)c];
}

/* the largest whole number not above x, for x above -1 */
static int whole_below(double x)
{
	return (int)(x + 1.0) - 1;
}

/* the place of a picture pixel's centre in the magnified frame, less a
   half (so that whole numbers are the magnified pixels' centres); rounded
   to a 256th of a magnified pixel, halves up, as the window's own drawing
   places it (README.md), or exact */
static double filter_place(unsigned int at, unsigned int magnified, unsigned int count, bool rounded)
{
	double place = (at + 0.5) * magnified / count;
	if (rounded)
		place = (double)(unsigned long long)(place * 256 + 0.5) / 256;
	return place - 0.5;
}

/* the rule's colour byte c of the picture pixel (x, y) of a picture of
   across x down from the frame, by the filter: the pixel's centre placed
   in the frame magnified by the sharp filter's whole factors (1 for
   linear), whose pixels' centres are at whole numbers plus a half; the
   four magnified pixels round it blended by its distance from each. With
   rounded, the place rounded to a 256th first (filter_place) */
static double filtered_byte(unsigned int width, unsigned int height, unsigned int pitch, unsigned int across,
	unsigned int down, int filter, unsigned int x, unsigned int y, int c, bool rounded)
{
	unsigned int factor_x = 1, factor_y = 1;
	if (filter == 2)
	{
		factor_x = across / width ? across / width : 1;
		factor_y = down / height ? down / height : 1;
	}
	double u = filter_place(x, width * factor_x, across, rounded);
	double v = filter_place(y, height * factor_y, down, rounded);
	int i = whole_below(u), j = whole_below(v);
	double fu = u - i, fv = v - j;
	double top = (1 - fu) * magnified_byte(width, height, pitch, factor_x, factor_y, i, j, c) +
		fu * magnified_byte(width, height, pitch, factor_x, factor_y, i + 1, j, c);
	double bottom = (1 - fu) * magnified_byte(width, height, pitch, factor_x, factor_y, i, j + 1, c) +
		fu * magnified_byte(width, height, pitch, factor_x, factor_y, i + 1, j + 1, c);
	return (1 - fv) * top + fv * bottom;
}

/* an area against the frame filtered into it: the status's picture must be
   the fit's, each picture pixel's bytes within tolerance of the rule's
   (with rounded, the place rounded to a 256th), each bar pixel black. The
   pixels out of tolerance (a wrong place counts as all of them); the
   largest difference in *most */
static long compare_filtered_area(const unsigned char *area, unsigned int area_width, unsigned int area_height,
	unsigned int area_pitch, unsigned int width, unsigned int height, unsigned int pitch, int filter, double tolerance,
	bool rounded, double *most)
{
	struct port_window_status status;
	port_window_read_status(&status);
	fit f = expected_fit(width, height, area_width, area_height);
	*most = 0;
	if (status.width != area_width || status.height != area_height || status.picture_x != f.x ||
		status.picture_y != f.y || status.picture_width != f.width || status.picture_height != f.height)
		return (long)area_width * area_height;
	long wrong = 0;
	for (unsigned int y = 0; y < area_height; y++)
		for (unsigned int x = 0; x < area_width; x++)
		{
			const unsigned char *s = area + y * area_pitch + x * 4;
			if (x < f.x || x >= f.x + f.width || y < f.y || y >= f.y + f.height)
			{
				if (s[0] || s[1] || s[2])
					wrong++;
				continue;
			}
			bool out = false;
			for (int c = 0; c < 3; c++)
			{
				double want = filtered_byte(width, height, pitch, f.width, f.height, filter, x - f.x, y - f.y, c,
					rounded);
				double off = s[c] > want ? s[c] - want : want - s[c];
				if (off > *most)
					*most = off;
				if (off > tolerance)
					out = true;
			}
			if (out)
				wrong++;
		}
	return wrong;
}

/* the picture as the window shows it (the renderer's read-back, or the
   window's surface) against the filter's rule: the window's own drawing
   within half a step of the blend at the place rounded to a 256th (its
   rule: only its last rounding to a byte is left), an accelerated
   renderer's within 4 of the exact blend (its own fixed-point place and
   weights; 1.6 with Mesa's llvmpipe here), the library's software
   renderer's within 10 (its weights in 128ths and its sums of a
   fixed-point step drift: up to 8 here, in about one pixel of a hundred).
   A blend of the wrong pixels or at a place half a pixel out is tens of
   steps off on these frames of noise. The largest difference seen is kept
   in g_filter_most, by way */
static double g_filter_most[2];
static bool filtered_right(unsigned int width, unsigned int height, unsigned int pitch)
{
	struct port_window_status status;
	port_window_read_status(&status);
	const unsigned char *area;
	unsigned int area_width = 0, area_height = 0, area_pitch;
	int by_renderer = port_window_library_renderer() != 0;
	if (by_renderer)
	{
		area = port_window_library_drawn(&area_width, &area_height);
		area_pitch = area_width * 4;
	}
	else
	{
		void *window = g_window_from_id(status.window_id);
		library_surface *surface = window ? g_window_surface(window) : 0;
		if (!surface || !surface->pixels || !surface->format ||
			(surface->format->format != LIBRARY_XRGB32 && surface->format->format != LIBRARY_ARGB32))
			return false;
		area = (const unsigned char *)surface->pixels;
		area_width = (unsigned int)surface->width;
		area_height = (unsigned int)surface->height;
		area_pitch = (unsigned int)surface->pitch;
	}
	if (!area)
		return false;
	double most = 0;
	const char *renderer = port_window_library_renderer();
	long wrong = compare_filtered_area(area, area_width, area_height, area_pitch, width, height, pitch,
		filter_asked(), !by_renderer ? 0.5 + 1e-6 : test_same(renderer, "software") ? 10.0 : 4.0, !by_renderer, &most);
	if (most > g_filter_most[by_renderer])
		g_filter_most[by_renderer] = most;
	if (wrong)
		printf("NOTE filter: %ld pixels out of the rule's tolerance (the largest difference %.2f) in %u x %u (picture "
			"%u x %u at %u, %u)\n", wrong, most, status.width, status.height, status.picture_width,
			status.picture_height, status.picture_x, status.picture_y);
	return wrong == 0;
}

/* the picture's filter (HALO2_PORT_WINDOW_FILTER, as test.py sets it with
   each way to draw): frames of noise shown at whole and other scales, in
   the player's sizes, after the renderer's lost device and in full screen,
   each read back as the window draws it and checked against the filter's
   rule, worked out above (for nearest: the renderer mode's rule). Every
   size within the first window's 1280 x 960, as in the renderer mode */
static void present_noise(unsigned int width, unsigned int height, unsigned int seed)
{
	make_noise_frame(width, height, width * 4, seed);
	port_window_present(g_frame, width, height, width * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

/* the renderer's device lost for a while
   (the library behind window_test_lost.c, which makes it fail): the frames
   it fails are left out, and it draws again; only one that fails for
   seconds while the window has the focus is given up */
extern "C" int __cdecl host_usleep(unsigned int microseconds) __asm__("usleep");
static void mode_lost()
{
	struct port_window_status status;
	int *lost, *failed;
	unsigned int *without, *with;
	const unsigned int focus = 0x200u;
	port_window_library_keep_drawn(1);
	start_input();
	*(void **)&lost = host_dlsym(g_library, "window_test_lost_frames");
	*(void **)&failed = host_dlsym(g_library, "window_test_lost_failed");
	*(void **)&without = host_dlsym(g_library, "window_test_lost_flags");
	*(void **)&with = host_dlsym(g_library, "window_test_lost_more_flags");
	int shown = present(320, 240, 1);
	TEST_CHECK("lost", "the renderer draws the first frame", lost && failed && without && with && shown == 1 &&
		port_window_library_renderer() != 0 && shown_right(320, 240, 320 * 4, false));
	if (!lost || !failed || !without || !with)
		return;
	*with = focus;
	*lost = 5;
	int left_out = 0;
	for (int i = 0; i < 5; i++)
		left_out += present(320, 240, 2 + i) == 0;
	port_window_read_status(&status);
	TEST_CHECK("lost", "its device lost for five frames: they are left out, and it is kept", left_out == 5 &&
		status.undrawn == 5 && *failed == 5 && port_window_library_renderer() != 0);
	shown = present(320, 240, 8);
	TEST_CHECK("lost", "and the next is drawn by it, right", shown == 1 && port_window_library_renderer() != 0 &&
		shown_right(320, 240, 320 * 4, false));
	/* behind a locked screen: no focus, however long */
	*with = 0;
	*without = focus;
	*lost = -1;
	for (int i = 0; i < 80; i++)
	{
		present(320, 240, 9);
		host_usleep(50000);
	}
	TEST_CHECK("lost", "lost for four seconds behind a locked screen: it is kept", port_window_library_renderer() != 0);
	*lost = 0;
	shown = present(320, 240, 10);
	TEST_CHECK("lost", "and draws when the screen is back", shown == 1 && port_window_library_renderer() != 0 &&
		shown_right(320, 240, 320 * 4, false));
	*without = 0;
	*with = focus;
	*lost = -1;
	int frames = 0;
	for (shown = 0; !shown && frames < 400; frames++)
	{
		shown = present(320, 240, 11);
		host_usleep(50000);
	}
	printf("NOTE lost: given up after %d frames 50 ms apart\n", frames);
	TEST_CHECK("lost", "one that fails for three seconds in front of the player is given up, and the surface draws",
		shown == 1 && frames >= 20 && frames < 400 && port_window_library_renderer() == 0 &&
		shown_right(320, 240, 320 * 4, false));
}

static void mode_filter()
{
	struct port_window_status status;
	library_mode mode;
	const char *expect = host_getenv("WINDOW_TEST_RENDERER");
	int filter = filter_asked();
	port_window_library_keep_drawn(1);
	start_input();
	/* nearest: the renderer mode's own rule (with its ties at frame-pixel
	   edges allowed); linear and sharp: the blend */
#define FILTER_RIGHT(w, h, p, whole) (filter ? filtered_right(w, h, p) : shown_right(w, h, p, whole))
	unsigned int pitch = 320 * 4 + 64;
	make_noise_frame(320, 240, pitch, 1);
	int shown = port_window_present(g_frame, 320, 240, pitch, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&status);
	const char *name = port_window_library_renderer();
	printf("NOTE filter: %s; the window: %s\n", name ? name : "none (the window's surface draws)", status.backend);
	TEST_CHECK("filter", "the first frame opens the window and is shown", shown == 1 &&
		status.state == PORT_WINDOW_OPEN && status.frames == 1);
	bool as_expected = expect && (test_same(expect, "none") ? name == 0 :
		test_same(expect, "accelerated") ? (name != 0 && !test_same(name, "software")) :
		(name != 0 && test_same(name, expect)));
	TEST_CHECK("filter", "the way to draw is the one the setting and the driver give", as_expected);
	unsigned int first_width, first_height;
	natural_size(320, 240, 4, &first_width, &first_height);
	TEST_CHECK("filter", "the frame at scale 4 (a whole scale: sharp is the nearest pixel, linear blends; with "
		"HALO2_PORT_WIDESCREEN=1 a third wider)", window_is(first_width, first_height) &&
		FILTER_RIGHT(320, 240, pitch, true));
	/* the player's sizes */
	static const struct { unsigned int width, height; const char *what; } sizes[] = {
		{ 1000, 500, "the player's 1000 x 500: a picture of 667 x 500, sharp's factor 2 both ways" },
		{ 720, 540, "720 x 540: 2.25 times the frame" },
		{ 960, 720, "960 x 720: 3 times, where sharp is the nearest pixel again" },
		{ 400, 700, "400 x 700: a picture of 400 x 300, 1.25 times (sharp's factor 1, as linear)" },
		{ 200, 150, "200 x 150: smaller than the frame" },
		{ 1001, 777, "1001 x 777: a picture of 1001 x 751, sharp's factor 3 both ways" },
		{ 1280, 400, "1280 x 400: a picture of 533 x 400" },
		{ 641, 960, "641 x 960: a picture of 641 x 481, a pixel over twice the frame" },
	};
	for (unsigned int k = 0; k < sizeof(sizes) / sizeof(sizes[0]); k++)
	{
		g_set_size(test_window(), (int)sizes[k].width, (int)sizes[k].height);
		present_noise(320, 240, 10 + k);
		TEST_CHECK("filter", sizes[k].what, window_is(sizes[k].width, sizes[k].height) &&
			FILTER_RIGHT(320, 240, 320 * 4, false));
	}
	/* a frame of another size in the player's window, and back */
	g_set_size(test_window(), 1000, 750);
	present_noise(640, 480, 30);
	TEST_CHECK("filter", "a frame of another size (640 x 480) in the player's 1000 x 750",
		window_is(1000, 750) && FILTER_RIGHT(640, 480, 640 * 4, false));
	present_noise(160, 120, 31);
	TEST_CHECK("filter", "and of 160 x 120 (6.25 times: sharp's factor 6)",
		window_is(1000, 750) && FILTER_RIGHT(160, 120, 160 * 4, false));
	/* the renderer's device lost, its targets lost: the frame again at
	   once, filtered right (the sharp filter's texture made again) */
	port_window_read_status(&status);
	unsigned long redraws = status.redraws;
	library_event event;
	test_fill(&event, 0, sizeof(event));
	event.kind = LIBRARY_RENDER_DEVICE_RESET;
	push(&event);
	present_noise(320, 240, 32);
	port_window_read_status(&status);
	TEST_CHECK("filter", "the renderer's device lost: the frame shown again at once, filtered right",
		status.redraws == redraws + 1 && FILTER_RIGHT(320, 240, 320 * 4, false));
	test_fill(&event, 0, sizeof(event));
	event.kind = LIBRARY_RENDER_TARGETS_RESET;
	push(&event);
	present_noise(320, 240, 33);
	port_window_read_status(&status);
	TEST_CHECK("filter", "its drawing targets lost: the same", status.redraws == redraws + 2 &&
		FILTER_RIGHT(320, 240, 320 * 4, false));
	/* full screen and back */
	test_fill(&mode, 0, sizeof(mode));
	g_desktop_mode(0, &mode);
	g_set_size(test_window(), 640, 480);
	present_noise(320, 240, 34);
	push_key(KEY_F11, true);
	push_key(KEY_F11, false);
	present_noise(320, 240, 35);
	port_window_read_status(&status);
	printf("NOTE filter: full screen %u x %u, picture %u x %u at %u, %u\n", status.width, status.height,
		status.picture_width, status.picture_height, status.picture_x, status.picture_y);
	TEST_CHECK("filter", "F11: full screen, the picture filtered to the display's size",
		status.fullscreen == 1 && window_is((unsigned int)mode.width, (unsigned int)mode.height) &&
		FILTER_RIGHT(320, 240, 320 * 4, false));
	push_key(KEY_F11, true);
	push_key(KEY_F11, false);
	present_noise(320, 240, 36);
	TEST_CHECK("filter", "F11 again: the window as before, filtered right", window_is(640, 480) &&
		FILTER_RIGHT(320, 240, 320 * 4, true));
	TEST_CHECK("filter", "the renderer, if any, drew to the end (no fall back to the surface on the way)",
		(port_window_library_renderer() != 0) == (name != 0));
#undef FILTER_RIGHT
	printf("NOTE filter: the largest difference from the rule's blend: %.2f (the window's own drawing), %.2f (a "
		"renderer's)\n", g_filter_most[0], g_filter_most[1]);
}

/* HALO2_PORT_WINDOW_SCALE=auto: the largest whole scale up to 16 whose
   window fits the first display's usable room less the allowance for the
   window's frame (16 x 64; window_library.c), 1 when none does */
static void mode_scale_auto(const char *width_text, const char *height_text)
{
	struct port_window_status status;
	library_rect usable = { 0, 0, 0, 0 };
	const char *end;
	unsigned int frame_width = setting_number(width_text, &end), frame_height = setting_number(height_text, &end);
	unsigned int expect = 1, width = 0, height = 0, room_width = 0, room_height = 0;
	start_input();
	TEST_CHECK("scale", "HALO2_PORT_WINDOW_SCALE=auto: the first frame is shown",
		present(frame_width, frame_height, 1) == 1);
	if (g_usable && g_usable(0, &usable) == 0 && usable.width > 16 && usable.height > 64)
	{
		room_width = (unsigned int)usable.width - 16;
		room_height = (unsigned int)usable.height - 64;
		for (unsigned int scale = 16; scale > 1; scale--)
		{
			natural_size(frame_width, frame_height, scale, &width, &height);
			if (width <= room_width && height <= room_height)
			{
				expect = scale;
				break;
			}
		}
	}
	natural_size(frame_width, frame_height, expect, &width, &height);
	port_window_read_status(&status);
	printf("NOTE scale auto: a %u x %u frame, the display's free room %u x %u: scale %u, window %u x %u\n",
		frame_width, frame_height, room_width, room_height, status.scale, status.width, status.height);
	TEST_CHECK("scale", "auto: the largest whole scale whose window fits the display's free room",
		status.scale == expect && window_is(width, height) && status.player_sized == 0 &&
		compare_fitted(frame_width, frame_height, frame_width * 4) == 0);
	present(frame_width / 2, frame_height / 2, 2);
	natural_size(frame_width / 2, frame_height / 2, expect, &width, &height);
	TEST_CHECK("scale", "auto: a frame of half the size later: the window follows it at the same scale",
		window_is(width, height) && compare_fitted(frame_width / 2, frame_height / 2, frame_width / 2 * 4) == 0);
}

/* HALO2_PORT_WINDOW_FULLSCREEN=1: full screen from the first frame */
static void mode_fullscreen_start()
{
	struct port_window_status status;
	library_mode mode;
	start_input();
	TEST_CHECK("fullscreen", "HALO2_PORT_WINDOW_FULLSCREEN=1: the first frame is shown", present(320, 200, 1) == 1);
	test_fill(&mode, 0, sizeof(mode));
	g_desktop_mode(0, &mode);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "HALO2_PORT_WINDOW_FULLSCREEN=1: full screen from the first frame, the picture fitted",
		status.fullscreen == 1 && window_is((unsigned int)mode.width, (unsigned int)mode.height) &&
		compare_fitted(320, 200, 320 * 4) == 0);
	push_key(KEY_F11, true);
	push_key(KEY_F11, false);
	present(320, 200, 2);
	TEST_CHECK("fullscreen", "F11 there: a window of the frame's size times the scale", window_is(640, 400) &&
		compare_fitted(320, 200, 320 * 4) == 0);
}

/* HALO2_PORT_WINDOW_FULLSCREEN_KEY: another key (f10), or none */
static void mode_fullscreen_key()
{
	struct port_window_status status;
	const char *key = host_getenv("HALO2_PORT_WINDOW_FULLSCREEN_KEY");
	bool none = key && test_same(key, "none");
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_key(KEY_F11, true);
	push_key(KEY_F11, false);
	present(320, 200, 1);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "with another full-screen key (or none), F11 does nothing", status.switches == 0);
	push_key(KEY_F10, true);
	TEST_CHECK("fullscreen", none ? "with none, F10 is not the window's either (it binds nothing: nothing held)" :
		"the key named (F10) is the window's: it does not reach the game", read_pad(g_pad) && nothing_held());
	push_key(KEY_F10, false);
	present(320, 200, 2);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", none ? "with none, F10 does not switch" : "the key named (F10) switches",
		status.switches == (none ? 0u : 1u) && status.fullscreen == (none ? 0 : 1));
	push_key(KEY_LALT, true);
	push_key(KEY_ENTER, true);
	push_key(KEY_ENTER, false);
	push_key(KEY_LALT, false);
	present(320, 200, 3);
	port_window_read_status(&status);
	TEST_CHECK("fullscreen", "Alt+Enter switches whatever the key", status.switches == (none ? 1u : 2u));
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

	/* a tap: down and up again before the state is next handed over */
	push_key(KEY_SPACE, true);
	push_key(KEY_SPACE, false);
	push_button(1, true);
	push_button(1, false);
	TEST_CHECK("keyboard", "a key and a button tapped between two reads still read as held at the next one",
		read_pad(g_pad) && analog_is(255, 0, 0, 0, 0, 0, 0, 255));
	TEST_CHECK("keyboard", "and as let go at the read after it", read_pad(g_pad) && nothing_held());
	/* the game reading less often than it presents: after half a second
	   with no read, a frame's events hand the state over themselves; a tap
	   they show must still be there for the read that follows */
	host_usleep(600000);
	push_key(KEY_Q, true);
	push_key(KEY_Q, false);
	present_test_frame();
	TEST_CHECK("keyboard", "a tap a frame's events handed over while the reads had paused is still held at the next "
		"read", read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	TEST_CHECK("keyboard", "and let go at the read after that", read_pad(g_pad) && nothing_held());
	/* two presses between two reads */
	{
		char found[8];
		for (int i = 0; i < 2; i++)
		{
			push_key(KEY_W, true);
			push_key(KEY_W, false);
			push_key(KEY_Q, true);
			push_key(KEY_Q, false);
			push_button(1, true);
			push_button(1, false);
		}
		for (int i = 0; i < 5; i++)
			found[i] = !read_pad(g_pad) ? '?' : nothing_held() ? '.' :
				g_state.Gamepad.sThumbLY == 32767 && analog_is(0, 255, 0, 0, 0, 0, 0, 255) ? 'D' : '?';
		TEST_CHECK("keyboard", "a key of a stick, a key of a button and a mouse button tapped twice between two reads: two "
			"presses, with a read between them that has all three let go",
			found[0] == 'D' && found[1] == '.' && found[2] == 'D' && found[3] == '.' && found[4] == '.');
		push_key(KEY_Q, true);
		read_pad(g_pad);
		bool held = analog_is(0, 255, 0, 0, 0, 0, 0, 0);
		for (int i = 0; i < 4; i++)
		{
			/* the key's repeats while it is held, as a system may send them */
			push_key(KEY_Q, true);
			present_test_frame();
			held = read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0) && held;
		}
		TEST_CHECK("keyboard", "a key that is held is down at every read", held);
		push_key(KEY_Q, false);
		push_key(KEY_Q, true);
		found[0] = read_pad(g_pad) && nothing_held() ? '.' : '?';
		found[1] = read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0) ? 'D' : '?';
		found[2] = read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0) ? 'D' : '?';
		TEST_CHECK("keyboard", "let go and pressed again between two reads it is let go for one read, and then held",
			found[0] == '.' && found[1] == 'D' && found[2] == 'D');
		push_key(KEY_Q, false);
		TEST_CHECK("keyboard", "and let go when it is", read_pad(g_pad) && nothing_held());
		/* a film ends at any button that is down */
		push_key(KEY_Q, true);
		push_key(KEY_Q, false);
		push_button(1, true);
		push_button(1, false);
		push_wheel(1);
		push_wheel(1);
		present_test_frame();
		port_gamepad_film(1);
		for (int i = 0; i < 6; i++)
			found[i] = read_pad(g_pad) && nothing_held() && g_state.Gamepad.bAnalogButtons[3] == 0 ? '.' : 'D';
		found[6] = 0;
		TEST_CHECK("film", "a key, a mouse button and the wheel's notches that were over before a film began are none",
			!strcmp(found, "......"));
		push_key(KEY_Q, true);
		push_key(KEY_Q, false);
		TEST_CHECK("film", "a key tapped while it is shown is a press", read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0) &&
			read_pad(g_pad) && nothing_held());
		push_key(KEY_Q, true);
		present_test_frame();
		port_gamepad_film(1);
		TEST_CHECK("film", "a key still held as it begins is down", read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0) &&
			read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0));
		push_key(KEY_Q, false);
		read_pad(g_pad);
		push_button(1, true);
		push_button(1, false);
		for (int i = 0; i < 12; i++)
		{
			present_test_frame();
			host_usleep(100000);
		}
		TEST_CHECK("film", "a click made while a film hid a loading, in which the game read nothing, is none",
			read_pad(g_pad) && nothing_held() && read_pad(g_pad) && nothing_held());
		port_gamepad_film(0);
	}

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
	push_key(KEY_E, true); /* down just before the focus goes: not kept as a tap either */
	push_window(LIBRARY_FOCUS_LOST);
	TEST_CHECK("focus", "the focus lost: nothing stays held", read_pad(g_pad) && nothing_held());
	port_window_read_status(&status);
	TEST_CHECK("focus", "the focus lost: the capture let go", status.focused == 0 && status.capture_wanted == 0 &&
		status.captured == 0);
	push_key(KEY_W, false);
	push_key(KEY_E, false);
	push_button(1, false);
	push_window(LIBRARY_FOCUS_GAINED);
	read_pad(g_pad);
	port_window_read_status(&status);
	TEST_CHECK("focus", "the focus back: the capture asked for again", status.capture_wanted == 1);
	printf("NOTE events handled %lu, reads %lu\n", status.events, status.reads);
}

/* the whole game's order: the window opens at the first frame, and the
   game starts its input after it. The event-device backend's start then
   takes the runtime's own call before a read; the window's call is kept
   for its port alone (port_gamepad_port_calls), so every read of that
   port still goes through it. Keys, a tap shorter than a frame and a
   wheel notch must arrive. */
static void mode_late_input()
{
	struct port_window_status status;
	DWORD insertions = 0, removals = 0;
	TEST_CHECK("late-input", "the first frame opens the window before the game's input starts",
		present_test_frame() == 1);
	start_input();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	port_window_read_status(&status);
	g_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, (DWORD)status.port, XDEVICE_NO_SLOT, 0);
	TEST_CHECK("late-input", "the keyboard's port is still plugged in after the input start, and the game opens it",
		status.port == 0 && (insertions & 1) != 0 && g_pad != 0);
	if (!g_pad)
		return;
	push_key(KEY_W, true);
	present_test_frame();
	TEST_CHECK("late-input", "a key held reaches the game's read after the frame's events", read_pad(g_pad) &&
		sticks_are(0, 32767, 0, 0));
	TEST_CHECK("late-input", "and stays until the next frame's events (a second read)", read_pad(g_pad) &&
		sticks_are(0, 32767, 0, 0));
	port_window_read_status(&status);
	TEST_CHECK("late-input", "both reads went through the window's call, kept for its port though another backend's "
		"start took the runtime's own", status.reads == 2 && status.before_read == 1);
	push_key(KEY_W, false);
	present_test_frame();
	TEST_CHECK("late-input", "the key let go: nothing held after the next frame", read_pad(g_pad) && nothing_held());
	push_key(KEY_Q, true);
	push_key(KEY_Q, false);
	push_button(1, true);
	push_button(1, false);
	present_test_frame();
	TEST_CHECK("late-input", "a key and a button tapped within one frame read as held for that frame",
		read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 255));
	present_test_frame();
	TEST_CHECK("late-input", "and as let go after the next frame", read_pad(g_pad) && nothing_held());
	push_wheel(1);
	present_test_frame();
	bool first = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[3] == 255;
	present_test_frame();
	bool second = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[3] == 255;
	present_test_frame();
	bool third = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[3] == 0;
	TEST_CHECK("late-input", "a wheel notch: Y held for two frames, then let go", first && second && third);
}

/* a gamepad script beside the window (HALO2_PORT_GAMEPAD_SCRIPT; test.py
   writes one that holds start for 60 of the game's reads, from the 30th
   on). In a whole-game run the first frame opens the window before the
   game's input start plugs the script's gamepad into the first port; the
   window must leave that port to the script and take the next, so the
   script's presses reach the game while the window gives its own state
   after every frame. With input_first the game's input starts before the
   first frame (the script plugged in first): the same ports. */
static void mode_script(bool input_first)
{
	struct port_window_status status;
	DWORD insertions = 0, removals = 0;
	const char *part = input_first ? "script-first" : "script";
	if (input_first)
		start_input();
	TEST_CHECK(part, "the first frame opens the window", present_test_frame() == 1);
	port_window_read_status(&status);
	TEST_CHECK(part, "the window takes port 1 and leaves port 0 to the script", status.port == 1 &&
		status.script_port == 0);
	if (!input_first)
		start_input();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK(part, "the game sees two gamepads come (the script's in port 0, the window's in port 1) and none go",
		insertions == 3 && removals == 0);
	HANDLE script_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, 0);
	g_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, 0);
	TEST_CHECK(part, "the game opens both ports", script_pad != 0 && g_pad != 0);
	if (!script_pad || !g_pad)
		return;
	/* 150 frames, 10 ms apart, each port read after each frame's events:
	   the script's start must show in port 0 and go again, the window's
	   port must stay at rest */
	int down = 0, up_after = 0, window_quiet = 1;
	for (int frame = 0; frame < 150; frame++)
	{
		present_test_frame();
		if (read_pad(script_pad) && g_state.Gamepad.wButtons == 0x10)
			down++;
		else if (down && read_pad(script_pad) && nothing_held())
			up_after++;
		if (!read_pad(g_pad) || !nothing_held())
			window_quiet = 0;
		host_usleep(10000);
	}
	TEST_CHECK(part, "the script's start press reaches the game in port 0 after the window's frames", down >= 10);
	TEST_CHECK(part, "and its release after it", up_after >= 10);
	TEST_CHECK(part, "the window's port stays at rest meanwhile", window_quiet);
	push_key(KEY_W, true);
	present_test_frame();
	TEST_CHECK(part, "a key held reaches the window's port", read_pad(g_pad) && sticks_are(0, 32767, 0, 0));
	TEST_CHECK(part, "and not the script's", read_pad(script_pad) && nothing_held());
	push_key(KEY_W, false);
	present_test_frame();
}

/* The scripted keyboard and mouse (HALO2_PORT_WINDOW_KEY_SCRIPT) beside
   the runtime's scripted gamepad (README.md "A scripted keyboard
   and mouse"). test.py writes two scripts of the same steps on the game's
   reads: the gamepad's presses for port 0, and for the window's port 1 the
   keys and mouse buttons the default map gives each of them. The first
   `mirrored` steps of the key script have a twin in the gamepad script:
   every read of the two ports must then give the game the same state (a
   stick's low end is -32768 from a key and -32767 from the gamepad script,
   the one difference, a step the game's own dead zone treats alike). The
   key script's steps after those have no twin (the mouse's motion, the
   wheel, the map's second keys, a hold in seconds): their reads are
   checked by what they must show, in the script's order. */
struct keys_run { unsigned int signature; int length; int rx_middle, ry_middle, rx_low, rx_high, ry_low, ry_high; };

static unsigned int keys_signature(const XINPUT_STATE &state)
{
	/* the digital bits, the analog buttons at 255 by bit, and each stick
	   axis as rest, low or high */
	unsigned int signature = state.Gamepad.wButtons & 0xffu;
	for (int i = 0; i < 8; i++)
		if (state.Gamepad.bAnalogButtons[i] == 255)
			signature |= 0x100u << i;
		else if (state.Gamepad.bAnalogButtons[i] != 0)
			signature |= 0x80000000u;
	const int sticks[4] = { state.Gamepad.sThumbLX, state.Gamepad.sThumbLY, state.Gamepad.sThumbRX,
		state.Gamepad.sThumbRY };
	for (int i = 0; i < 4; i++)
		signature |= (sticks[i] > 0 ? 1u : sticks[i] < 0 ? 2u : 0u) << (16 + 2 * i);
	return signature;
}

static bool keys_same(const XINPUT_STATE &pad, const XINPUT_STATE &keys)
{
	if (pad.Gamepad.wButtons != keys.Gamepad.wButtons)
		return false;
	for (int i = 0; i < 8; i++)
		if (pad.Gamepad.bAnalogButtons[i] != keys.Gamepad.bAnalogButtons[i])
			return false;
	const int a[4] = { pad.Gamepad.sThumbLX, pad.Gamepad.sThumbLY, pad.Gamepad.sThumbRX, pad.Gamepad.sThumbRY };
	const int b[4] = { keys.Gamepad.sThumbLX, keys.Gamepad.sThumbLY, keys.Gamepad.sThumbRX, keys.Gamepad.sThumbRY };
	for (int i = 0; i < 4; i++)
		if (a[i] != b[i] && !(a[i] == -32767 && b[i] == -32768))
			return false;
	return true;
}

/* each read's state of the window's port, a line: test.py compares the
   Windows program's reads of the same script with them */
static void keys_state_line(int read, const XINPUT_STATE &state)
{
	printf("STATE %d %04x %02x%02x%02x%02x%02x%02x%02x%02x %d %d %d %d\n", read, state.Gamepad.wButtons,
		state.Gamepad.bAnalogButtons[0], state.Gamepad.bAnalogButtons[1], state.Gamepad.bAnalogButtons[2],
		state.Gamepad.bAnalogButtons[3], state.Gamepad.bAnalogButtons[4], state.Gamepad.bAnalogButtons[5],
		state.Gamepad.bAnalogButtons[6], state.Gamepad.bAnalogButtons[7], state.Gamepad.sThumbLX,
		state.Gamepad.sThumbLY, state.Gamepad.sThumbRX, state.Gamepad.sThumbRY);
}

static bool keys_near(int value, int wanted)
{
	int apart = value - wanted;
	if (apart < 0)
		apart = -apart;
	return apart * 100 <= (wanted < 0 ? -wanted : wanted) * 3;
}

static void mode_keys(const char *mirrored_text)
{
	struct port_window_status status;
	DWORD insertions = 0, removals = 0;
	unsigned long mirrored = 0;
	for (const char *c = mirrored_text; *c >= '0' && *c <= '9'; c++)
		mirrored = mirrored * 10 + (unsigned long)(*c - '0');
	TEST_CHECK("keys", "the first frame opens the window", present_test_frame() == 1);
	port_window_read_status(&status);
	TEST_CHECK("keys", "the window read its key script: steps, and the lines it cannot read counted and left out",
		status.key_script_steps > (int)mirrored && status.key_script_refused == 8 && status.key_script_made == 0);
	TEST_CHECK("keys", "the window takes port 1 beside the gamepad script's port 0", status.port == 1 &&
		status.script_port == 0);
	start_input();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	HANDLE script_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, 0);
	g_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, 0);
	TEST_CHECK("keys", "the game opens both ports", insertions == 3 && script_pad != 0 && g_pad != 0);
	if (!script_pad || !g_pad)
		return;
	/* a frame every 10 ms; after each, one read of the gamepad script's
	   port and one of the window's, as the game reads every port in a pass */
	int reads = 0, differing = 0, held_reads = 0, quiet = 0;
	unsigned int digital_seen = 0, analog_seen = 0, ends_seen = 0, together = 0;
	while (reads < 600)
	{
		XINPUT_STATE pad, keys;
		present_test_frame();
		bool pad_read = read_pad(script_pad);
		pad = g_state;
		bool keys_read = read_pad(g_pad);
		keys = g_state;
		reads++;
		keys_state_line(reads, keys);
		if (!pad_read || !keys_read || !keys_same(pad, keys))
		{
			if (differing++ < 6)
				printf("NOTE keys: read %d differs: the gamepad script's port %04x %02x%02x%02x%02x%02x%02x%02x%02x "
					"%d %d %d %d, the window's %04x %02x%02x%02x%02x%02x%02x%02x%02x %d %d %d %d\n", reads,
					pad.Gamepad.wButtons, pad.Gamepad.bAnalogButtons[0], pad.Gamepad.bAnalogButtons[1],
					pad.Gamepad.bAnalogButtons[2], pad.Gamepad.bAnalogButtons[3], pad.Gamepad.bAnalogButtons[4],
					pad.Gamepad.bAnalogButtons[5], pad.Gamepad.bAnalogButtons[6], pad.Gamepad.bAnalogButtons[7],
					pad.Gamepad.sThumbLX, pad.Gamepad.sThumbLY, pad.Gamepad.sThumbRX, pad.Gamepad.sThumbRY,
					keys.Gamepad.wButtons, keys.Gamepad.bAnalogButtons[0], keys.Gamepad.bAnalogButtons[1],
					keys.Gamepad.bAnalogButtons[2], keys.Gamepad.bAnalogButtons[3], keys.Gamepad.bAnalogButtons[4],
					keys.Gamepad.bAnalogButtons[5], keys.Gamepad.bAnalogButtons[6], keys.Gamepad.bAnalogButtons[7],
					keys.Gamepad.sThumbLX, keys.Gamepad.sThumbLY, keys.Gamepad.sThumbRX, keys.Gamepad.sThumbRY);
		}
		unsigned int signature = keys_signature(keys);
		if (signature)
			held_reads++;
		digital_seen |= signature & 0xffu;
		analog_seen |= (signature >> 8) & 0xffu;
		ends_seen |= (signature >> 16) & 0xffu;
		/* two things at once: both triggers; A with the left stick up */
		if ((signature & 0xc000u) == 0xc000u)
			together |= 1;
		if ((signature & 0x100u) && ((signature >> 18) & 3u) == 1u)
			together |= 2;
		port_window_read_status(&status);
		quiet = signature == 0 && keys_signature(pad) == 0 ? quiet + 1 : 0;
		if (status.key_script_made >= mirrored && quiet >= 3)
			break;
		host_usleep(10000);
	}
	printf("NOTE keys: %d reads of each port while the mirrored steps ran, %d of them with something held\n", reads,
		held_reads);
	TEST_CHECK("keys", "every read of the two ports gave the game the same state: the gamepad script's presses and "
		"the key script's keys through the default map", differing == 0 && held_reads >= 60);
	TEST_CHECK("keys", "the keys reached each of the pad's eight digital buttons", digital_seen == 0xffu);
	TEST_CHECK("keys", "and each of its eight analog buttons, at 255", analog_seen == 0xffu);
	TEST_CHECK("keys", "and both ends of each stick axis", ends_seen == 0xffu);
	TEST_CHECK("keys", "and two at once: both triggers, and A with the left stick up", together == 3);

	/* the steps with no twin: the window's port by runs of reads with the
	   same things held */
	static keys_run runs[64];
	int run_count = 0;
	static int rx_values[600], ry_values[600];
	int in_run = 0;
	quiet = 0;
	double began = host_seconds(HOST_CLOCK_STEADY);
	while (reads < 1400 && host_seconds(HOST_CLOCK_STEADY) - began < 60.0)
	{
		present_test_frame();
		if (!read_pad(g_pad))
			break;
		reads++;
		keys_state_line(reads, g_state);
		unsigned int signature = keys_signature(g_state);
		if (signature)
		{
			if (!run_count || !in_run || runs[run_count - 1].signature != signature)
			{
				if (run_count == 64)
					break;
				runs[run_count].signature = signature;
				runs[run_count].length = 0;
				runs[run_count].rx_low = runs[run_count].rx_high = g_state.Gamepad.sThumbRX;
				runs[run_count].ry_low = runs[run_count].ry_high = g_state.Gamepad.sThumbRY;
				run_count++;
			}
			keys_run &run = runs[run_count - 1];
			if (g_state.Gamepad.sThumbRX < run.rx_low)
				run.rx_low = g_state.Gamepad.sThumbRX;
			if (g_state.Gamepad.sThumbRX > run.rx_high)
				run.rx_high = g_state.Gamepad.sThumbRX;
			if (g_state.Gamepad.sThumbRY < run.ry_low)
				run.ry_low = g_state.Gamepad.sThumbRY;
			if (g_state.Gamepad.sThumbRY > run.ry_high)
				run.ry_high = g_state.Gamepad.sThumbRY;
			if (run.length < 600)
			{
				rx_values[run.length] = g_state.Gamepad.sThumbRX;
				ry_values[run.length] = g_state.Gamepad.sThumbRY;
			}
			run.length++;
			run.rx_middle = rx_values[run.length / 2];
			run.ry_middle = ry_values[run.length / 2];
			in_run = 1;
			quiet = 0;
		}
		else
		{
			in_run = 0;
			quiet++;
		}
		port_window_read_status(&status);
		if (status.key_script_made == (unsigned long)status.key_script_steps && quiet >= 40)
			break;
		host_usleep(10000);
	}
	for (int i = 0; i < run_count; i++)
		printf("NOTE keys: run %d: signature %08x for %d reads, the right stick in its middle read %d, %d (over the "
			"run %d to %d, %d to %d)\n", i + 1, runs[i].signature, runs[i].length, runs[i].rx_middle,
			runs[i].ry_middle, runs[i].rx_low, runs[i].rx_high, runs[i].ry_low, runs[i].ry_high);
	TEST_CHECK("keys", "the script made every step it read", status.key_script_made ==
		(unsigned long)status.key_script_steps);
	/* the mouse at 500 pixels a second to the right: the right stick's x at
	   the dead zone and half the travel past it (9000 + 0.5 x 23767) */
	TEST_CHECK("keys", "the mouse at 500 pixels a second to the right: the right stick right, half its travel past "
		"the game's dead zone, for the ten reads and no more than two after", run_count >= 9 &&
		runs[0].signature == (1u << 20) && runs[0].length >= 9 && runs[0].length <= 12 &&
		keys_near(runs[0].rx_middle, 20883));
	TEST_CHECK("keys", "the mouse at 250 pixels a second up: the right stick up, a quarter of its travel past the "
		"dead zone", run_count >= 9 && runs[1].signature == (1u << 22) && runs[1].length >= 9 &&
		runs[1].length <= 12 && keys_near(runs[1].ry_middle, 14941));
	/* the scripted mouse's motion is given up to the instant its speed is
	   sampled at, so every read of a run gives the one value, the last
	   too, however busy the host is (9000 + 0.5 x 23767 and 9000 + 0.25 x
	   23767, cut to whole numbers) */
	TEST_CHECK("keys", "every read of the mouse's two runs gave the same speed, the first and the last too: 20883 "
		"to the right, then 14941 up", run_count >= 9 && runs[0].rx_low == 20883 && runs[0].rx_high == 20883 &&
		runs[0].ry_low == 0 && runs[0].ry_high == 0 && runs[1].ry_low == 14941 && runs[1].ry_high == 14941 &&
		runs[1].rx_low == 0 && runs[1].rx_high == 0);
	TEST_CHECK("keys", "a notch of the wheel up, then one down: Y for two reads each", run_count >= 9 &&
		runs[2].signature == 0x800u && runs[2].length == 2 && runs[3].signature == 0x800u && runs[3].length == 2);
	TEST_CHECK("keys", "the map's second keys: enter A, backspace B, R X, C the left stick pressed, Z the right, "
		"each for its two reads", run_count >= 9 && runs[4].signature == 0x100u && runs[4].length == 2 &&
		runs[5].signature == 0x200u && runs[5].length == 2 && runs[6].signature == 0x400u && runs[6].length == 2 &&
		runs[7].signature == 0x40u && runs[7].length == 2 && runs[8].signature == 0x80u && runs[8].length == 2);
	TEST_CHECK("keys", "a press timed and held in seconds (0.3 s after the step before, for 0.2 s): B, for some "
		"reads, and nothing after it", run_count == 10 && runs[9].signature == 0x200u && runs[9].length >= 2 &&
		runs[9].length <= 40);
	TEST_CHECK("keys", "the gamepad script's port stayed at rest through the steps with no twin",
		read_pad(script_pad) && nothing_held());
}

/* The walk key (README.md "Your own keys"): the map's own element
   `walk`, a key that while held makes the left stick's keys push it part
   of the way, HALO2_PORT_WINDOW_WALK of the travel the game sees past its
   dead zone (half by default; left shift in the default map). The keys go
   through the library's own event queue. test.py gives the value a held
   key of the left stick must then give (9000 + the part x 23767, cut to a
   whole number; 32767 for the end: a setting of 1, or a map with no walk
   key) and the walk key's position (225, left shift, unless the run's map
   names another). */
static int walk_number(const char *text)
{
	int value = 0;
	for (; *text >= '0' && *text <= '9'; text++)
		value = value * 10 + (*text - '0');
	return value;
}

/* the game's own dead zone on one axis (input_gamepads.cpp), for what the
   game makes of a value */
static int walk_game_sees(int value)
{
	if (value > 9000)
		return (value - 9000) * 32767 / (32767 - 9000);
	if (value < -9000)
		return (value + 9000) * -32768 / (-32768 + 9000);
	return 0;
}

static void mode_walk(const char *value_text, const char *key_text)
{
	const int high = walk_number(value_text), key = walk_number(key_text);
	const int low = high == 32767 ? -32768 : -high;
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_window(LIBRARY_FOCUS_GAINED);
	present_test_frame();
	read_pad(g_pad);
	printf("NOTE walk: a held key of the left stick must give %d (the game's dead zone makes that %d of 32767) with "
		"the walk key, position %d, down\n", high, walk_game_sees(high), key);

	push_key(key, true);
	TEST_CHECK("walk", "the walk key alone: nothing held", read_pad(g_pad) && nothing_held());
	push_key(KEY_W, true);
	TEST_CHECK("walk", "the walk key with W: the left stick up, part of the way", read_pad(g_pad) &&
		sticks_are(0, high, 0, 0));
	TEST_CHECK("walk", "the same at the next read", read_pad(g_pad) && sticks_are(0, high, 0, 0));
	push_key(KEY_D, true);
	TEST_CHECK("walk", "with W and D: up and right, each axis that part", read_pad(g_pad) &&
		sticks_are(high, high, 0, 0));
	push_key(KEY_W, false);
	push_key(KEY_D, false);
	push_key(KEY_S, true);
	push_key(KEY_A, true);
	TEST_CHECK("walk", "with S and A: down and left, each axis that part", read_pad(g_pad) &&
		sticks_are(low, low, 0, 0));
	push_key(KEY_W, true);
	TEST_CHECK("walk", "W with S: the stick's y centred, A still that part to the left", read_pad(g_pad) &&
		sticks_are(low, 0, 0, 0));
	push_key(KEY_W, false);
	/* the walk key let go and pressed again while the stick's keys stay down */
	push_key(key, false);
	TEST_CHECK("walk", "the walk key up, S and A still down: the stick at its end again", read_pad(g_pad) &&
		sticks_are(-32768, -32768, 0, 0));
	push_key(KEY_RSHIFT, true);
	TEST_CHECK("walk", "the right shift is no walk key: the stick stays at its end", read_pad(g_pad) &&
		sticks_are(-32768, -32768, 0, 0));
	push_key(KEY_RSHIFT, false);
	push_key(key, true);
	TEST_CHECK("walk", "and down again: part of the way again", read_pad(g_pad) && sticks_are(low, low, 0, 0));
	push_key(KEY_S, false);
	push_key(KEY_A, false);

	/* the walk key is the left stick's alone */
	push_key(KEY_I, true);
	push_key(KEY_L, true);
	push_key(KEY_SPACE, true);
	push_key(KEY_UP, true);
	push_button(1, true);
	TEST_CHECK("walk", "with the walk key down the right stick's keys keep its end, and the buttons, the pad's "
		"directions and the triggers are as without it", read_pad(g_pad) && sticks_are(0, 0, 32767, 32767) &&
		analog_is(255, 0, 0, 0, 0, 0, 0, 255) && g_state.Gamepad.wButtons == 0x01);
	push_key(KEY_I, false);
	push_key(KEY_L, false);
	push_key(KEY_SPACE, false);
	push_key(KEY_UP, false);
	push_button(1, false);
	push_key(key, false);
	TEST_CHECK("walk", "every key up: nothing held", read_pad(g_pad) && nothing_held());

	/* the walk key tapped between two reads counts at the next one, as any
	   key does; then the stick is at its end */
	push_key(KEY_W, true);
	push_key(key, true);
	push_key(key, false);
	TEST_CHECK("walk", "the walk key tapped between two reads while W is down: that read has the stick part of "
		"the way", read_pad(g_pad) && sticks_are(0, high, 0, 0));
	TEST_CHECK("walk", "and the read after it at its end", read_pad(g_pad) && sticks_are(0, 32767, 0, 0));
	push_key(KEY_W, false);
	read_pad(g_pad);

	/* the focus lost with the walk key down lets go of it too */
	push_key(key, true);
	push_key(KEY_W, true);
	TEST_CHECK("walk", "held: the walk key and W", read_pad(g_pad) && sticks_are(0, high, 0, 0));
	push_window(LIBRARY_FOCUS_LOST);
	TEST_CHECK("walk", "the focus lost: nothing stays held", read_pad(g_pad) && nothing_held());
	push_key(key, false);
	push_key(KEY_W, false);
	push_window(LIBRARY_FOCUS_GAINED);
	push_key(KEY_W, true);
	TEST_CHECK("walk", "the focus back and W alone: the stick at its end (the walk key did not stay down)",
		read_pad(g_pad) && sticks_are(0, 32767, 0, 0));
	push_key(KEY_W, false);
	TEST_CHECK("walk", "all up again", read_pad(g_pad) && nothing_held());

	/* what the game makes of it: its own dead zone gives the part asked for */
	printf("NOTE walk: the game's dead zone makes %d and %d of the two directions\n", walk_game_sees(high),
		walk_game_sees(low));
}

/* a gamepad script whose file is not there plugs nothing in: the window
   takes the first port as without one */
static void mode_script_missing()
{
	struct port_window_status status;
	DWORD insertions = 0, removals = 0;
	TEST_CHECK("script-missing", "the first frame opens the window", present_test_frame() == 1);
	port_window_read_status(&status);
	start_input();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK("script-missing", "the window takes port 0, no port is left to a script, and only the window's "
		"gamepad comes", status.port == 0 && status.script_port == -1 && insertions == 1 && removals == 0);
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

/* a line of changes (CHANGES in test.py): F is the left trigger, V white and
   the right mouse button the right stick pressed; all else is the port's own */
static void mode_changes()
{
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_key(KEY_F, true);
	push_key(KEY_V, true);
	push_button(3, true);
	TEST_CHECK("map", "changes: the two keys and the mouse button do what the line says, and not what they did", read_pad(g_pad) &&
		analog_is(0, 0, 0, 0, 0, 255, 255, 0) && g_state.Gamepad.wButtons == 0x80);
	push_key(KEY_F, false);
	push_key(KEY_V, false);
	push_button(3, false);
	push_button(2, true);
	TEST_CHECK("map", "changes: the middle mouse button, which had the right stick, does nothing", read_pad(g_pad) &&
		nothing_held());
	push_button(2, false);
	push_key(KEY_SPACE, true);
	push_key(KEY_W, true);
	push_button(1, true);
	TEST_CHECK("map", "changes: what the line does not name is as it was", read_pad(g_pad) &&
		analog_is(255, 0, 0, 0, 0, 0, 0, 255) && sticks_are(0, 32767, 0, 0));
}

/* ---- aiming with the mouse itself (README.md) ----

   The game's side is window_test_aim.cpp: one player's made-up records under
   mouse_look.cpp. A picture is the game's read of the gamepad and then that
   player's turn, in this order, as in the game's own frame. */

bool port_mouse_aims(long player_index);
void port_mouse_look(long player_index, float *yaw_delta, float *pitch_delta);
void aim_test_player(long port);
void aim_test_far_player();
void aim_test_update();
void aim_test_zoom(float magnification);
void aim_test_stun(float amount, float most);
void aim_test_pause(bool paused);
void aim_test_invert(long port, bool always, bool in_flight, bool flies);
void aim_test_script(bool holds_view, unsigned long locks);
unsigned long aim_test_locks();
unsigned long aim_test_seen();

/* what the scripts see of a look, and the four ways they block, as the bits
   of the game's s_player_control_flags */
enum
{
	SEEN_UP = 1 << 10, SEEN_DOWN = 1 << 11, SEEN_LEFT = 1 << 12, SEEN_RIGHT = 1 << 13,
	SEEN_HAND_UP = 1 << 23, SEEN_HAND_DOWN = 1 << 24, WAITS_FOR_CONFIRM = 1 << 2
};

/* one pixel of motion at sensitivity 1, in radians */
static const double AIM_PIXEL = 0.05 * 3.14159265358979 / 180;

static double g_left, g_up; /* the turn so far */

static void aim_picture()
{
	float yaw = 0, pitch = 0;
	aim_test_update();
	read_pad(g_pad);
	port_mouse_look(0, &yaw, &pitch);
	g_left += yaw;
	g_up += pitch;
}

/* the turn so far is this many pixels', to the right and down (to one part
   in a hundred thousand, the rounding of the game's own numbers); then none */
static bool aim_turned(double right, double down)
{
	double x = g_left / AIM_PIXEL + right, y = g_up / AIM_PIXEL + down;
	double room = 1e-5 * (1 + (right < 0 ? -right : right) + (down < 0 ? -down : down));
	bool same = x < room && x > -room && y < room && y > -room;
	if (!same)
		printf("NOTE aim: %.5f right and %.5f down in place of %.5f and %.5f\n", -g_left / AIM_PIXEL,
			-g_up / AIM_PIXEL, right, down);
	g_left = g_up = 0;
	return same;
}

/* a second of a hand that goes this far, in so many pictures and with this
   many reports of the mouse in each */
static void aim_second(int right, int down, int pictures, int reports)
{
	int steps = pictures * reports, x = 0, y = 0;
	for (int i = 1; i <= steps; i++)
	{
		int to_x = right * i / steps, to_y = down * i / steps;
		push_motion(to_x - x, to_y - y);
		x = to_x;
		y = to_y;
		if (i % reports == 0)
			aim_picture();
	}
}

static void mode_aim(bool on)
{
	struct port_window_status status;
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_window(LIBRARY_FOCUS_GAINED);
	port_window_read_status(&status);
	aim_test_player(status.port);
	aim_picture();
	if (!on)
	{
		TEST_CHECK("aim", "not asked for: nobody aims with the mouse", !port_mouse_aims(0));
		present_test_frame();
		host_usleep(30000);
		push_motion(30, 15);
		aim_picture();
		TEST_CHECK("aim", "not asked for: the mouse is the right stick and turns nothing beside it",
			aim_turned(0, 0) && g_state.Gamepad.sThumbRX > 9000 && g_state.Gamepad.sThumbRY < -9000);
		TEST_CHECK("aim", "not asked for: the scripts have seen no look of the mouse's own", aim_test_seen() == 0);
		return;
	}
	TEST_CHECK("aim", "the player of the window's port aims with the mouse", port_mouse_aims(0));

	/* the angle is the counts', whatever the pictures, the hand and the zoom */
	static const int paces[2] = { 30, 60 };
	for (int i = 0; i < 2; i++)
	{
		int pictures = paces[i];
		char what[160];
		aim_second(37, -11, pictures, 1);
		host_snprintf(what, sizeof(what), "%d pictures a second: a slow hand's 37 right and 11 up turn just that", pictures);
		TEST_CHECK("aim", what, aim_turned(37, -11));
		aim_second(-12007, 3001, pictures, 8);
		host_snprintf(what, sizeof(what), "%d pictures a second: a quick hand's 12,007 left and 3,001 down too, in 8 reports a picture",
			pictures);
		TEST_CHECK("aim", what, aim_turned(-12007, 3001));
		aim_test_zoom(5);
		aim_second(1000, 500, pictures, 2);
		host_snprintf(what, sizeof(what), "%d pictures a second: zoomed five times, a fifth of the angle", pictures);
		TEST_CHECK("aim", what, aim_turned(200, 100));
		aim_test_player(status.port);
	}
	aim_test_stun(0.5f, 0.8f);
	aim_second(1000, 500, 30, 2);
	TEST_CHECK("aim", "half stunned, where that takes four fifths at most: three fifths of the angle, as with the stick",
		aim_turned(600, 300));
	aim_test_player(status.port);
	TEST_CHECK("aim", "and the right stick stands still all the while", sticks_are(0, 0, 0, 0));

	/* once: not again without motion, and none kept that nobody took */
	push_motion(40, 0);
	aim_picture();
	float yaw = 0, pitch = 0;
	port_mouse_look(0, &yaw, &pitch);
	TEST_CHECK("aim", "a picture's motion is given once", yaw == 0 && pitch == 0 && aim_turned(40, 0));
	push_motion(900, 0);
	read_pad(g_pad);
	push_motion(7, 0);
	aim_picture();
	TEST_CHECK("aim", "the motion of a read that turned no view (a menu, a loading) is gone at the next",
		aim_turned(7, 0));
	push_motion(300, 0);
	push_window(LIBRARY_FOCUS_LOST);
	push_motion(300, 0);
	push_window(LIBRARY_FOCUS_GAINED);
	aim_picture();
	TEST_CHECK("aim", "motion before the focus was lost, and at another program's window, turns nothing",
		aim_turned(0, 0));

	/* when the game lets nobody turn */
	aim_test_pause(true);
	push_motion(50, 50);
	aim_picture();
	aim_test_pause(false);
	aim_picture();
	TEST_CHECK("aim", "a pause: no turn, and none of it afterwards", aim_turned(0, 0));
	aim_test_script(true, 0);
	aim_test_seen();
	push_motion(50, 50);
	aim_picture();
	aim_test_script(false, 0);
	TEST_CHECK("aim", "a script that holds the view still: no turn", aim_turned(0, 0) && aim_test_seen() == 0);
	aim_test_script(false, SEEN_LEFT | SEEN_DOWN | WAITS_FOR_CONFIRM);
	push_motion(-20, 20);
	aim_picture();
	bool blocked = aim_turned(0, 0);
	push_motion(20, -20);
	aim_picture();
	TEST_CHECK("aim", "a script that blocks left and down: neither, but right and up", blocked && aim_turned(20, -20));
	TEST_CHECK("aim", "and the button it waits to be let go of is still waited for",
		aim_test_locks() == (SEEN_LEFT | SEEN_DOWN | WAITS_FOR_CONFIRM));
	aim_test_script(false, 0);
	aim_test_seen();
	push_motion(5, -5);
	aim_picture();
	TEST_CHECK("aim", "a lesson that waits for a look sees one up and right", aim_turned(5, -5) &&
		aim_test_seen() == (SEEN_UP | SEEN_RIGHT | SEEN_HAND_UP));

	/* up and down turned round in the game's menu */
	aim_test_invert(status.port, true, false, false);
	push_motion(0, 30);
	aim_picture();
	TEST_CHECK("aim", "the game's own setting turns up and down round, and a lesson still sees the hand's way",
		aim_turned(0, -30) && aim_test_seen() == (SEEN_UP | SEEN_HAND_DOWN));
	aim_test_invert(status.port, false, true, false);
	push_motion(0, 30);
	aim_picture();
	bool on_foot = aim_turned(0, 30);
	aim_test_invert(status.port, false, true, true);
	push_motion(0, 30);
	aim_picture();
	TEST_CHECK("aim", "turned round for flight alone: on foot not, in flight yes", on_foot && aim_turned(0, -30));

	/* the keys of the right stick, and a player at another gamepad */
	push_key(KEY_L, true);
	push_motion(10, 0);
	aim_picture();
	TEST_CHECK("aim", "a key of the right stick still pushes it, beside the mouse's turn", aim_turned(10, 0) &&
		sticks_are(0, 0, 32767, 0));
	push_key(KEY_L, false);
	aim_test_player(status.port + 1);
	push_motion(10, 0);
	aim_picture();
	TEST_CHECK("aim", "a player at another gamepad is not turned by the mouse", !port_mouse_aims(0) &&
		aim_turned(0, 0));
	aim_test_player(status.port);
	aim_test_far_player();
	TEST_CHECK("aim", "nor is a player of another PC, or none", !port_mouse_aims(0) && !port_mouse_aims(-1));
}

/* sensitivity 2.5, and the mouse's y turned round by the player's own map */
static void mode_aim_map()
{
	struct port_window_status status;
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_window(LIBRARY_FOCUS_GAINED);
	port_window_read_status(&status);
	aim_test_player(status.port);
	aim_picture();
	push_motion(100, 40);
	aim_picture();
	TEST_CHECK("aim", "the mouse's speed is the measure, and mousey~ in a map turns up and down round",
		aim_turned(250, -100));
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
	/* the first press is the keyboard's, so it stays the first gamepad (port/runtime/input.c) */
	push_key(KEY_SPACE, true);
	read_pad(g_pad);
	push_key(KEY_SPACE, false);
	read_pad(g_pad);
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

/* HALO2_PORT_WINDOW_PLAYER=first: the keyboard and the first gamepad are one
   player, whichever came first; the gamepad pulled out is asked for as ever,
   and a key answers */
static void mode_beside_first()
{
	start_input();
	Sleep(50);
	if (!open_window_and_pad(0))
		return;
	int fds[2];
	host_pipe(fds);
	TEST_CHECK("beside-first", "a gamepad that comes gets the keyboard's port", port_evdev_attach(fds[0]) == 0);
	push_key(KEY_Q, true);
	send_pad_event(fds[1], 1, 0x130, 1); /* its A down */
	send_pad_event(fds[1], 0, 0, 0);     /* the report */
	bool seen = false;
	for (int i = 0; i < 2000 && !seen; i++)
	{
		seen = read_pad(g_pad) && analog_is(255, 255, 0, 0, 0, 0, 0, 0);
		if (!seen)
			Sleep(1);
	}
	TEST_CHECK("beside-first", "the game reads the gamepad's A and the keyboard's Q from the one port", seen);
	push_key(KEY_Q, false);
	TEST_CHECK("beside-first", "a key let go leaves the gamepad's button held", read_pad(g_pad) &&
		analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	/* the gamepad says something new between any two reads: the window
	   still knows that the game has read what the window gave */
	push_wheel(1);
	bool notch[4];
	for (int i = 0; i < 4; i++)
	{
		notch[i] = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[3] == 255;
		send_pad_event(fds[1], 1, 0x131, 1 - i % 2); /* its B down, up */
		send_pad_event(fds[1], 0, 0, 0);
		Sleep(60);
	}
	TEST_CHECK("beside-first", "a notch of the wheel is Y for two reads, whatever the gamepad does between them",
		notch[0] && notch[1] && !notch[2] && !notch[3]);
	DWORD insertions = 0, removals = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	host_close(fds[1]);
	for (int i = 0; i < 2000 && removals == 0; i++)
	{
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
		if (removals == 0)
			Sleep(1);
	}
	TEST_CHECK("beside-first", "the gamepad pulled out empties the port, so the game asks for it",
		removals == 1 && !read_pad(g_pad));
	/* a desk that was bumped is no answer to the game's question */
	host_usleep(30000);
	push_motion(-3, 0);
	present_test_frame();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK("beside-first", "the mouse moved without a button leaves the port empty", insertions == 0 && !read_pad(g_pad));
	host_usleep(30000);              /* (its speed is over at the next sample) */
	present_test_frame();
	XInputClose(g_pad);
	push_key(KEY_Q, true);
	present_test_frame();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	g_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, 0);
	TEST_CHECK("beside-first", "a key plugs the port in again, and the game reads it", insertions == 1 && g_pad != 0 &&
		read_pad(g_pad) && analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	push_key(KEY_Q, false);
	TEST_CHECK("beside-first", "and reads it let go", read_pad(g_pad) && nothing_held());
}

/* the window's own cost: frames of the game's size presented one after
   another and the port read many times, each timed from outside the call
   and by the window's own account (port_window_read_status), which a frame
   rate measurement takes off. The numbers go out as NOTE lines; the checks
   are of the account, not of the speed (the host may be busy). */
static void mode_cost()
{
	enum { FRAMES = 240, READS = 2000 };
	static double took[FRAMES];
	struct port_window_status before, after;
	start_input();
	make_frame(640, 480, 640 * 4, 3);
	int shown = port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	port_window_read_status(&before);
	TEST_CHECK("cost", "the first frame opens the window; the opening's time is counted apart from the frames'",
		shown == 1 && before.frames == 1 && before.open_microseconds > 0);
	double wall = 0, cpu = 0;
	for (int i = 0; i < FRAMES; i++)
	{
		g_frame[(i * 4) % (640 * 4)] ^= 0xff; /* each frame differs from the last */
		double wall_before = host_seconds(HOST_CLOCK_STEADY), cpu_before = host_seconds(HOST_CLOCK_THREAD_CPU);
		port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
		double cpu_after = host_seconds(HOST_CLOCK_THREAD_CPU), wall_after = host_seconds(HOST_CLOCK_STEADY);
		took[i] = wall_after - wall_before;
		wall += took[i];
		cpu += cpu_after - cpu_before;
	}
	port_window_read_status(&after);
	double show = (after.show_microseconds - before.show_microseconds) * 1e-6;
	double events = (after.events_microseconds - before.events_microseconds) * 1e-6;
	TEST_CHECK("cost", "every frame was shown", after.frames == before.frames + FRAMES);
	TEST_CHECK("cost", "the window's account of its frames' time (showing and events) lies inside the time the calls "
		"took, and is most of it", show + events <= wall + 0.001 && show + events >= wall * 0.5);
	TEST_CHECK("cost", "the longest frame of the account is no shorter than the mean one",
		after.worst_frame_microseconds + 1 >= (unsigned long)((show + events) / FRAMES * 1e6));
	/* the showing's parts (the frame's copy, the drawing, the
	   hand-over) lie inside the showing, the copy is never nothing */
	double copy = (after.copy_microseconds - before.copy_microseconds) * 1e-6;
	double draw = (after.draw_microseconds - before.draw_microseconds) * 1e-6;
	double handover = (after.handover_microseconds - before.handover_microseconds) * 1e-6;
	TEST_CHECK("cost", "the showing's parts (the frame's copy, the drawing, the hand-over) lie inside the showing, and "
		"the copy took time", copy > 0 && copy + draw + handover <= show + 0.001);
	for (int i = 1; i < FRAMES; i++) /* in order, for the middle one */
		for (int k = i; k > 0 && took[k] < took[k - 1]; k--)
		{
			double swap = took[k];
			took[k] = took[k - 1];
			took[k - 1] = swap;
		}
	printf("NOTE cost: 640 x 480 at scale %u, %s: a frame takes %lu us in the middle (least %lu, mean %lu, longest %lu; "
		"the thread's own CPU time, mean %lu us); by the window's account showing %lu us and events %lu us a frame; "
		"the opening took %lu us\n", after.scale, after.backend, (unsigned long)(took[FRAMES / 2] * 1e6),
		(unsigned long)(took[0] * 1e6), (unsigned long)(wall / FRAMES * 1e6), (unsigned long)(took[FRAMES - 1] * 1e6),
		(unsigned long)(cpu / FRAMES * 1e6), (unsigned long)(show / FRAMES * 1e6),
		(unsigned long)(events / FRAMES * 1e6), before.open_microseconds);
	printf("NOTE cost: 640 x 480 at scale %u, %s: of the showing, the frame's copy %.1f us, the drawing %.1f us and the "
		"hand-over %.1f us a frame\n", after.scale, after.backend, copy / FRAMES * 1e6, draw / FRAMES * 1e6,
		handover / FRAMES * 1e6);

	/* the game's reads of the port, each through the window's call */
	DWORD insertions = 0, removals = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	g_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, (DWORD)after.port, XDEVICE_NO_SLOT, 0);
	TEST_CHECK("cost", "the game opens the keyboard's port", g_pad != 0);
	if (!g_pad)
		return;
	port_window_read_status(&before);
	double reads_before = host_seconds(HOST_CLOCK_STEADY);
	for (int i = 0; i < READS; i++)
		read_pad(g_pad);
	double reads_wall = host_seconds(HOST_CLOCK_STEADY) - reads_before;
	port_window_read_status(&after);
	double reads_inside = (after.read_microseconds - before.read_microseconds) * 1e-6;
	TEST_CHECK("cost", "every read went through the window's call and was counted", after.reads == before.reads + READS);
	TEST_CHECK("cost", "the window's account of the reads' time lies inside the time the reads took",
		reads_inside > 0 && reads_inside <= reads_wall + 0.001);
	printf("NOTE cost: a read of the keyboard's port takes %lu ns, of which the window's call before it %lu ns "
		"(%d reads, no event waiting)\n", (unsigned long)(reads_wall / READS * 1e9),
		(unsigned long)(reads_inside / READS * 1e9), (int)READS);
}

/* where the events' time goes (README.md "Where the events'
   time goes"). The game's rhythm, a frame and then a read of the window's
   port, nothing waiting; then events of each kind pushed into the
   library's own queue and taken at a read, and again at a frame; with
   HALO2_PORT_WINDOW_TITLE_RATE=1 the frames run over a second, so the
   title is set. The window's account by where the events were taken and
   by part must lie inside its own times for them, count every taking and
   each message by its kind, and leave the answers as they were: the state
   each read gives is the input mode's. The parts are read in
   nanoseconds (window.h, event_part_nanoseconds): the whole microseconds
   are cut from running sums, so one read's handling of a few events, under
   a microsecond, could leave them unchanged (a check below failed so in
   about one run of twenty) */
static void events_parts(const struct port_window_status &a, const struct port_window_status &b, int source,
	double *parts)
{
	for (int i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		parts[i] = (unsigned long)(b.event_part_nanoseconds[source][i] - a.event_part_nanoseconds[source][i]) * 1e-9;
}

/* the same parts in whole microseconds agree with them: within a
   microsecond each, both being cut from the same sums */
static bool events_parts_agree(const struct port_window_status &a, const struct port_window_status &b)
{
	for (int source = 0; source < PORT_WINDOW_SOURCES; source++)
		for (int i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		{
			double nanoseconds = (unsigned long)(b.event_part_nanoseconds[source][i] -
				a.event_part_nanoseconds[source][i]);
			double microseconds = (double)(b.event_part_microseconds[source][i] -
				a.event_part_microseconds[source][i]);
			if (nanoseconds / 1000.0 - microseconds > 1.0 || microseconds - nanoseconds / 1000.0 > 1.0)
				return false;
		}
	return true;
}

static bool events_ends_with(const char *text, const char *tail)
{
	unsigned long length = test_length(text), tail_length = test_length(tail);
	return length >= tail_length && test_same(text + length - tail_length, tail);
}

static double events_sum(const double *parts)
{
	double sum = 0;
	for (int i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		sum += parts[i];
	return sum;
}

static unsigned long events_kind(const struct port_window_status &a, const struct port_window_status &b, int source,
	int kind)
{
	return b.messages[source][kind] - a.messages[source][kind];
}

static void mode_events()
{
	enum { FRAMES = 80 };
	struct port_window_status a, b;
	double frame_parts[PORT_WINDOW_EVENT_PARTS], read_parts[PORT_WINDOW_EVENT_PARTS];
	start_input();
	if (!open_window_and_pad(0))
		return;
	read_pad(g_pad);
	/* the game's rhythm with nothing waiting: a frame, then a read */
	port_window_read_status(&a);
	for (int i = 0; i < FRAMES; i++)
	{
		present_test_frame();
		read_pad(g_pad);
		host_usleep(15000);
	}
	port_window_read_status(&b);
	events_parts(a, b, PORT_WINDOW_AT_FRAME, frame_parts);
	events_parts(a, b, PORT_WINDOW_AT_READ, read_parts);
	double events = (b.events_microseconds - a.events_microseconds) * 1e-6;
	double reads = (b.read_microseconds - a.read_microseconds) * 1e-6;
	TEST_CHECK("events", "every frame and every read took the events once (the takings counted where they were made)",
		b.frames - a.frames == FRAMES && b.takings[PORT_WINDOW_AT_FRAME] - a.takings[PORT_WINDOW_AT_FRAME] == FRAMES &&
		b.reads - a.reads == FRAMES && b.takings[PORT_WINDOW_AT_READ] - a.takings[PORT_WINDOW_AT_READ] == FRAMES &&
		b.takings[PORT_WINDOW_AT_ANSWER] == a.takings[PORT_WINDOW_AT_ANSWER]);
	TEST_CHECK("events", "the frames' events by part lie inside the frames' events, and the queue's empty asks took "
		"time", events_sum(frame_parts) <= events + 0.001 && frame_parts[PORT_WINDOW_EVENT_EMPTY] > 0);
	TEST_CHECK("events", "the parts in nanoseconds agree with the parts in whole microseconds (within one each)",
		events_parts_agree(a, b));
	TEST_CHECK("events", "the reads' events by part lie inside the reads' time, and the gamepad state took time",
		events_sum(read_parts) <= reads + 0.001 && read_parts[PORT_WINDOW_EVENT_STATE] > 0);
	TEST_CHECK("events", "with the frame rate in the title, the title was set within the frames' events (over a "
		"second of frames)", b.title_updates > a.title_updates && frame_parts[PORT_WINDOW_EVENT_TITLE] > 0);
	printf("NOTE events: %s, a frame then a read, nothing waiting (%d of each): the frames' events %.1f us a frame (the "
		"queue asked %.1f, found empty %.1f, messages handled %.1f, the window kept %.1f, the gamepad state %.1f, the "
		"title %.1f); the reads' %.1f us a read (asked %.1f, empty %.1f, handled %.1f, kept %.1f, state %.1f); "
		"messages %lu at the frames, %lu at the reads\n", b.backend, (int)FRAMES, events / FRAMES * 1e6,
		frame_parts[0] / FRAMES * 1e6, frame_parts[1] / FRAMES * 1e6, frame_parts[2] / FRAMES * 1e6,
		frame_parts[3] / FRAMES * 1e6, frame_parts[4] / FRAMES * 1e6, frame_parts[5] / FRAMES * 1e6,
		reads / FRAMES * 1e6, read_parts[0] / FRAMES * 1e6, read_parts[1] / FRAMES * 1e6, read_parts[2] / FRAMES * 1e6,
		read_parts[3] / FRAMES * 1e6, read_parts[4] / FRAMES * 1e6,
		events_kind(a, b, 0, 0) + events_kind(a, b, 0, 1) + events_kind(a, b, 0, 2),
		events_kind(a, b, 1, 0) + events_kind(a, b, 1, 1) + events_kind(a, b, 1, 2));

	/* each kind pushed, taken at a read: W, D and the left button down and
	   a motion (input), the window uncovered (the window's own), an event
	   of a kind the window does not know (other) */
	port_window_read_status(&a);
	push_key(KEY_W, true);
	push_key(KEY_D, true);
	push_button(1, true);
	push_motion(3, 0);
	push_window(LIBRARY_EXPOSED);
	library_event other;
	test_fill(&other, 0, sizeof(other));
	other.kind = 0x8000; /* the library's first event number for a program's own events */
	push(&other);
	read_pad(g_pad);
	port_window_read_status(&b);
	events_parts(a, b, PORT_WINDOW_AT_READ, read_parts);
	TEST_CHECK("events", "a read takes the waiting events: 4 input, 1 of the window's own, 1 other",
		events_kind(a, b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT) == 4 &&
		events_kind(a, b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_WINDOW) == 1 &&
		events_kind(a, b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_OTHER) == 1 &&
		events_kind(a, b, PORT_WINDOW_AT_FRAME, PORT_WINDOW_MESSAGE_INPUT) == 0);
	TEST_CHECK("events", "and the asks that gave them and their handling took time",
		read_parts[PORT_WINDOW_EVENT_ASK] > 0 && read_parts[PORT_WINDOW_EVENT_HANDLE] > 0);
	TEST_CHECK("events", "the read gives W, D and the left button as the input mode does: the left stick up and "
		"right, the right trigger", sticks_are(32767, 32767, g_state.Gamepad.sThumbRX, g_state.Gamepad.sThumbRY) &&
		g_state.Gamepad.bAnalogButtons[7] == 255);
	/* let go, taken by a frame this time, then a read gives nothing held */
	port_window_read_status(&a);
	push_key(KEY_W, false);
	push_key(KEY_D, false);
	push_button(1, false);
	present_test_frame();
	port_window_read_status(&b);
	TEST_CHECK("events", "a frame takes the waiting events: 3 input",
		events_kind(a, b, PORT_WINDOW_AT_FRAME, PORT_WINDOW_MESSAGE_INPUT) == 3 &&
		events_kind(a, b, PORT_WINDOW_AT_READ, PORT_WINDOW_MESSAGE_INPUT) == 0);
	host_usleep(20000);
	read_pad(g_pad);
	TEST_CHECK("events", "the next read: nothing held", analog_is(0, 0, 0, 0, 0, 0, 0, 0) &&
		g_state.Gamepad.wButtons == 0 && g_state.Gamepad.sThumbLX == 0 && g_state.Gamepad.sThumbLY == 0);
	/* a pause with answers every 20 ms (README.md "While the game loads"):
	   after a rate or two the title says that the game loads, and is then
	   left alone until frames come */
	port_window_read_status(&a);
	double began = host_seconds(HOST_CLOCK_STEADY), said = 0;
	struct port_window_status first = a;
	do
	{
		port_window_answer();
		host_usleep(20000);
		port_window_read_status(&b);
		if (!said && events_ends_with(b.title, "): loading, please wait"))
		{
			said = host_seconds(HOST_CLOCK_STEADY);
			first = b;
		}
	} while (host_seconds(HOST_CLOCK_STEADY) - began < 9.0 && !(said && host_seconds(HOST_CLOCK_STEADY) - said > 1.5));
	const char *kept = g_get_title ? g_get_title(g_window_from_id(b.window_id)) : NULL;
	printf("NOTE events: a pause with answers: %lu rates, then after %.1f s the title \"%s\", the library keeps \"%s\"\n",
		b.title_updates - a.title_updates, said - began, b.title, kept ? kept : "(not read)");
	TEST_CHECK("events", "in a pause of over two seconds the title says that the game loads, as the library reads it too, "
		"and no rate comes after that", said && said - began > 1.4 && b.title_updates == first.title_updates &&
		events_ends_with(b.title, "): loading, please wait") && kept && test_same(kept, b.title));
	present_test_frame();
	present_test_frame();
	port_window_read_status(&b);
	kept = g_get_title ? g_get_title(g_window_from_id(b.window_id)) : NULL;
	TEST_CHECK("events", "with the next frames it is the window's own again", events_ends_with(b.title, "(native port)") &&
		kept && test_same(kept, b.title));
}

/* every presented picture byte for byte (README.md "The
   window's own cost"). Frames of noise, their fourth bytes noise too,
   rows with room after them or none, both formats, presented at the
   window's first size (HALO2_PORT_WINDOW_SCALE, test.py runs 1, 2 and 3),
   at two of the player's sizes with bars, at the first size again, and a
   frame of another size the window follows. After each one the whole
   picture as the window drew it is read: the window's surface (every
   byte: the picture's pixels the frame's nearest with the fourth byte
   opaque, the bars black and opaque) or the renderer's read-back
   (HALO2_PORT_WINDOW_RENDERER; its colours, a tie on an edge between two
   frame pixels allowed off whole scales, as the renderer mode does). A
   checksum of all of its bytes goes out as a NOTE line, so two builds of
   the window can be held against each other on the same frames: the
   conversion a word at a time, and the clear left out under a picture that
   covers the inside, must change no byte */
static void make_identical_frame(unsigned int width, unsigned int height, unsigned int pitch, unsigned int seed)
{
	for (unsigned int y = 0; y < height; y++)
	{
		unsigned char *row = g_frame + y * pitch;
		for (unsigned int x = 0; x < pitch; x++)
		{
			unsigned int h = (x * 73856093u) ^ (y * 19349663u) ^ (seed * 2654435761u);
			h ^= h >> 13;
			h *= 0x5bd1e995u;
			h ^= h >> 15;
			row[x] = (unsigned char)h; /* the rows' room as well: never shown */
		}
	}
}

static unsigned long identical_checksum(const unsigned char *area, unsigned int width, unsigned int height,
	unsigned int area_pitch)
{
	unsigned long sum = 2166136261ul;
	for (unsigned int y = 0; y < height; y++)
		for (unsigned int x = 0; x < width * 4; x++)
			sum = ((sum ^ area[y * area_pitch + x]) * 16777619ul) & 0xfffffffful;
	return sum;
}

static void identical_step(const char *what, unsigned int width, unsigned int height, unsigned int pitch,
	unsigned int format, unsigned int seed, bool whole)
{
	struct port_window_status status;
	make_identical_frame(width, height, pitch, seed);
	int shown = port_window_present(g_frame, width, height, pitch, format);
	port_window_read_status(&status);
	const unsigned char *area = 0;
	unsigned int area_width = 0, area_height = 0, area_pitch = 0;
	const char *renderer = port_window_library_renderer();
	if (renderer)
	{
		area = port_window_library_drawn(&area_width, &area_height);
		area_pitch = area_width * 4;
	}
	else
	{
		library_surface *surface = test_window() ? g_window_surface(test_window()) : 0;
		if (surface && surface->pixels && surface->format &&
			(surface->format->format == LIBRARY_XRGB32 || surface->format->format == LIBRARY_ARGB32))
		{
			area = (const unsigned char *)surface->pixels;
			area_width = (unsigned int)surface->width;
			area_height = (unsigned int)surface->height;
			area_pitch = (unsigned int)surface->pitch;
		}
	}
	bool read = shown == 1 && area && area_width == status.width && area_height == status.height;
	long near = 0, wrong = read ? compare_fitted_area(area, area_width, area_height, area_pitch, width, height, pitch,
		renderer ? &near : 0) : -1;
	long fourth = 0;
	if (read && !renderer)
		for (unsigned int y = 0; y < area_height; y++)
			for (unsigned int x = 0; x < area_width; x++)
				fourth += area[y * area_pitch + x * 4 + 3] != 0xff;
	/* the check's text: the step, then what is checked of it */
	printf("NOTE identical: %s: every %s\n", what, renderer ? "colour of the renderer's read-back as the rule gives it" :
		"byte of the window's surface as the rule gives it (the fourth opaque)");
	TEST_CHECK("identical", what, read && wrong == 0 && fourth == 0 && (!whole || near == 0));
	printf("NOTE identical: %s: %u x %u, rows %u bytes apart, format %s, in %u x %u, picture %u x %u at %u, %u, by %s: "
		"checksum %08lx (%ld wrong, %ld fourth bytes not opaque, %ld ties the other way)\n", what, width, height, pitch,
		format == PORT_WINDOW_FORMAT_LINEAR_A ? "A" : "B", status.width, status.height, status.picture_width,
		status.picture_height, status.picture_x, status.picture_y, renderer ? renderer : "the surface",
		read ? identical_checksum(area, area_width, area_height, area_pitch) : 0ul, wrong, fourth, near);
}

static void mode_identical()
{
	struct port_window_status status;
	port_window_library_keep_drawn(1);
	start_input();
	identical_step("the first frame, at the window's first size", 320, 240, 320 * 4 + 64, PORT_WINDOW_FORMAT_LINEAR_A, 1,
		true);
	port_window_read_status(&status);
	unsigned int width = status.width, height = status.height;
	identical_step("the next, the other format, rows end to end", 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_B, 2, true);
	g_set_size(test_window(), (int)(width * 7 / 8), (int)height);
	identical_step("the player's narrower size: bars above and below", 320, 240, 320 * 4 + 64,
		PORT_WINDOW_FORMAT_LINEAR_A, 3, false);
	g_set_size(test_window(), (int)width, (int)(height * 3 / 4));
	identical_step("the player's lower size: bars at the sides", 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A, 4,
		false);
	g_set_size(test_window(), (int)width, (int)height);
	identical_step("the first size again: no bars, where bars were drawn", 320, 240, 320 * 4 + 64,
		PORT_WINDOW_FORMAT_LINEAR_B, 5, true);
	identical_step("a frame of another size: the window follows it", 256, 192, 256 * 4 + 64, PORT_WINDOW_FORMAT_LINEAR_A,
		6, true);
	identical_step("the first frame size again", 320, 240, 320 * 4, PORT_WINDOW_FORMAT_LINEAR_A, 7, true);
}

/* the frame rate in the line of counts (HALO2_PORT_WINDOW_COUNTS=30):
   frames presented a known pause apart, so no more than 100 a second can
   be shown. The time each 30 frames took by the test's own clock goes out
   as a NOTE line; test.py holds the window's lines against them. */
static void mode_rate()
{
	enum { FRAMES = 90, EVERY = 30, PAUSE_US = 10000 };
	start_input();
	make_frame(640, 480, 640 * 4, 3);
	double mark = 0;
	int shown = 0;
	for (int i = 0; i < FRAMES; i++)
	{
		g_frame[(i * 4) % (640 * 4)] ^= 0xff; /* each frame differs from the last */
		shown += port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
		double now = host_seconds(HOST_CLOCK_STEADY);
		if (i == 0)
			mark = now;         /* the window's own first count starts when it has opened */
		if ((i + 1) % EVERY == 0)
		{
			printf("NOTE rate: frames %d to %d took %lu us by the test's clock (a pause of %d us after each)\n",
				i + 2 - EVERY, i + 1, (unsigned long)((now - mark) * 1e6), (int)PAUSE_US);
			mark = now;
		}
		host_usleep(PAUSE_US);
	}
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("rate", "every frame was shown", shown == FRAMES && status.frames == FRAMES);
}

/* the window's title as the library reads it, 0 when it cannot */
static const char *library_title()
{
	void *window = test_window();
	return g_get_title && window ? g_get_title(window) : 0;
}

/* a title of the form "Halo 2 (native port), R frames a second", R with
   one decimal: true, with R in rate; false for any other text */
static bool title_rate(const char *title, double *rate)
{
	static const char head[] = "Halo 2 (native port), ";
	unsigned long i = 0;
	if (!title)
		return false;
	for (; head[i]; i++)
		if (title[i] != head[i])
			return false;
	const char *at = title + i;
	double value = 0;
	int digits = 0;
	for (; *at >= '0' && *at <= '9'; at++, digits++)
		value = value * 10 + (*at - '0');
	if (!digits || *at != '.' || at[1] < '0' || at[1] > '9')
		return false;
	value += (at[1] - '0') / 10.0;
	if (!test_same(at + 2, " frames a second"))
		return false;
	*rate = value;
	return true;
}

/* the game's frame rate in the title (HALO2_PORT_WINDOW_TITLE_RATE=1): 260
   frames a pause of 10 ms apart, the last 110 with the window hidden (not
   drawn, still the game's frames). Each time the status says the title
   was given a new rate, the title is held against its form, the library's
   own reading of it, the frames the test handed over since the last one
   (the first: since the window opened, the first frame too) and the
   test's own clock for them. Without the setting (or with 0, or another
   word) the title stays the window's own. A NOTE line gives each title. */
static void mode_title()
{
	enum { FRAMES = 260, HIDE_AT = 150, PAUSE_US = 10000 };
	const char *setting = host_getenv("HALO2_PORT_WINDOW_TITLE_RATE");
	bool on = setting && test_same(setting, "1");
	static double after[FRAMES];
	struct port_window_status status;
	start_input();
	make_frame(640, 480, 640 * 4, 5);
	int last = -1, updates = 0, hidden_updates = 0, shown = 0;
	bool forms = true, library = true, counted = true, spaced = true, bounded = true, agree = true, early = true;
	bool hidden = false;
	double longest = 0, first_frame = 0;
	unsigned long seen = 0;
	for (int i = 0; i < FRAMES; i++)
	{
		if (i == HIDE_AT && g_hide)
		{
			g_hide(test_window());
			hidden = true;
		}
		g_frame[(i * 4) % (640 * 4)] ^= 0xff; /* each frame differs from the last */
		shown += port_window_present(g_frame, 640, 480, 640 * 4, PORT_WINDOW_FORMAT_LINEAR_A);
		after[i] = host_seconds(HOST_CLOCK_STEADY);
		port_window_read_status(&status);
		/* the window's first rate counts from its opening, which comes
		   before the first frame's showing and events: their time, by the
		   window's own count, is added to the test's clock for the first */
		if (i == 0)
			first_frame = (status.show_microseconds + status.events_microseconds) / 1e6;
		if (status.title_updates != seen)
		{
			double rate = 0;
			const char *read = library_title();
			bool form = title_rate(status.title, &rate);
			double window_rate = status.title_microseconds ? status.title_frames * 1e6 / status.title_microseconds : 0;
			unsigned long expected = last < 0 ? (unsigned long)i + 1 : (unsigned long)(i - last);
			double since = after[i] - (last < 0 ? after[0] : after[last]);
			double own = since > 0 ? expected / since : 0;
			printf("NOTE title: frame %d, %.3f s after the first by the test's clock%s: \"%s\" (the library reads "
				"\"%s\"); the window counted %lu frames in %.3f s, the test %lu in %.3f s\n", i + 1,
				after[i] - after[0], i >= HIDE_AT && hidden ? ", the window hidden" : "", status.title,
				read ? read : "(nothing)", status.title_frames, status.title_microseconds / 1e6, expected, since);
			forms = forms && form && status.title_updates == seen + 1 && rate - window_rate < 0.051 &&
				window_rate - rate < 0.051;
			library = library && read && test_same(read, status.title);
			counted = counted && status.title_frames == expected;
			if (last < 0)
				early = early && since + first_frame >= 0.9;
			else
			{
				spaced = spaced && since >= 0.9;
				/* each frame since the last rate is followed by a pause of
				   the test's, so no rate after the first can be above one
				   frame a pause */
				bounded = bounded && window_rate <= 1e6 / PAUSE_US + 0.001;
				agree = agree && window_rate >= own * 0.75 && window_rate <= own * 1.25;
			}
			if (since > longest)
				longest = since;
			updates++;
			if (i >= HIDE_AT && hidden)
				hidden_updates++;
			last = i;
			seen = status.title_updates;
		}
		host_usleep(PAUSE_US);
	}
	if (hidden && g_show)
		g_show(test_window());
	double tail = after[FRAMES - 1] - (last < 0 ? after[0] : after[last]);
	if (tail > longest)
		longest = tail;
	port_window_read_status(&status);
	const char *read = library_title();
	printf("NOTE title: %d titles with a rate (%d while hidden), the longest stretch without a new one %.3f s by the "
		"test's clock; the title at the end \"%s\" (the library reads \"%s\")\n", updates, hidden_updates, longest,
		status.title, read ? read : "(nothing)");
	TEST_CHECK("title", "every frame was handed to the window; those after it was hidden were not drawn",
		status.frames + status.undrawn == FRAMES && shown == (hidden ? HIDE_AT : FRAMES));
	if (!on)
	{
		TEST_CHECK("title", "without HALO2_PORT_WINDOW_TITLE_RATE=1 the title stays the window's own, with no rate, "
			"as the library reads it too", status.title_rate == 0 && status.title_updates == 0 && updates == 0 &&
			test_same(status.title, "Halo 2 (native port)") && read && test_same(read, status.title));
		return;
	}
	TEST_CHECK("title", "with HALO2_PORT_WINDOW_TITLE_RATE=1 the status says the title shows the frame rate",
		status.title_rate == 1);
	TEST_CHECK("title", "the title is given a rate at least every 2 s by the test's clock (2 or more in the frames' "
		"2.6 s)", updates >= 2 && longest <= 2.0);
	TEST_CHECK("title", "the first rate not before about a second after the window opened (0.9 s by the test's "
		"clock and the first frame's own time)", updates > 0 && early);
	TEST_CHECK("title", "no two rates within about a second (0.9 s by the test's clock)", spaced);
	TEST_CHECK("title", "each title reads \"Halo 2 (native port), R frames a second\", R with one decimal the "
		"window's frames over its seconds", updates > 0 && forms);
	TEST_CHECK("title", "the library reads the title the window set", updates > 0 && library);
	TEST_CHECK("title", "each rate counts the frames handed over since the one before (the first since the window "
		"opened, its first frame too), the hidden window's frames as well", updates > 0 && counted &&
		(!hidden || hidden_updates >= 1));
	TEST_CHECK("title", "no rate after the first above one frame a pause (100 a second), and each within a quarter "
		"of the test's own count over its clock", bounded && agree);
}

/* the frame's line in the counts (HALO2_PORT_WINDOW_COUNTS=1: when the
   frame came, its pixels that are not black, a checksum of its colours).
   Each frame here follows a rule test.py knows, and test.py works the
   numbers out itself: rule 0 is black, rule 1 one pixel with one colour
   byte at 1, rule 2 a pattern of the pixel's place, rule 3 three pixels
   lit in one colour byte each. The fourth bytes and
   the room after the rows differ from frame to frame and must not count;
   a NOTE line says what each frame was. */
static void summary_frame(unsigned int width, unsigned int height, unsigned int pitch, int rule, unsigned char fourth,
	unsigned char room)
{
	memset(g_frame, room, (size_t)pitch * height);
	for (unsigned int y = 0; y < height; y++)
		for (unsigned int x = 0; x < width; x++)
		{
			unsigned char *p = g_frame + y * pitch + x * 4;
			p[0] = rule == 2 ? (unsigned char)(x * 3 + y) : (unsigned char)((rule == 1 || rule == 3) && x == 5 && y == 7);
			p[1] = rule == 2 ? (unsigned char)(x ^ y) : (unsigned char)(rule == 3 && x == 6 && y == 7 ? 2 : 0);
			p[2] = rule == 2 ? (unsigned char)(x * y) : (unsigned char)(rule == 3 && x == 7 && y == 7 ? 0x80 : 0);
			p[3] = fourth;
		}
}

static void mode_summary()
{
	static const struct
	{
		unsigned int width, height, room;
		int rule;
		unsigned char fourth, filler;
		unsigned int format;
	} frames[] = {
		{64, 48, 0, 0, 0xff, 0xff, PORT_WINDOW_FORMAT_LINEAR_A},
		{64, 48, 12, 1, 0x00, 0xee, PORT_WINDOW_FORMAT_LINEAR_A},
		{64, 48, 12, 2, 0x5a, 0x11, PORT_WINDOW_FORMAT_LINEAR_A},
		{64, 48, 0, 2, 0xa5, 0x00, PORT_WINDOW_FORMAT_LINEAR_B},
		{32, 24, 4, 2, 0x01, 0x77, PORT_WINDOW_FORMAT_LINEAR_A},
		{64, 48, 0, 3, 0x80, 0x00, PORT_WINDOW_FORMAT_LINEAR_B},
	};
	enum { FRAMES = sizeof(frames) / sizeof(frames[0]), PAUSE_US = 50000 };
	start_input();
	int shown = 0;
	for (int i = 0; i < FRAMES; i++)
	{
		unsigned int pitch = frames[i].width * 4 + frames[i].room;
		summary_frame(frames[i].width, frames[i].height, pitch, frames[i].rule, frames[i].fourth, frames[i].filler);
		shown += port_window_present(g_frame, frames[i].width, frames[i].height, pitch, frames[i].format);
		printf("NOTE summary: frame %d rule %d size %u x %u pause %d us\n", i + 1, frames[i].rule, frames[i].width,
			frames[i].height, (int)PAUSE_US);
		host_usleep(PAUSE_US);
	}
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("summary", "every frame was shown", shown == FRAMES && status.frames == FRAMES);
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

/* the close in a program that has set its own handler of the interrupt
   signal (as a start-up may: README.md, "Closed in a campaign level"): the
   handler runs once and the close's call comes back, so the program goes
   on until it ends by that handler's way. The window is done with at the
   close: hidden at once (the library's own flags), the mouse let go, its
   gamepad still plugged in with nothing held (a key, a button, a wheel
   notch and the mouse's motion all down or moving just before), no frame
   shown and no event taken after it, so a key pressed then never reaches
   the game, nor does the full-screen key switch anything; the library
   left the handler in place when it started (its own handlers are off).
   The program then ends itself */
static int volatile g_interrupts;

static void __cdecl count_interrupt(int number)
{
	(void)number;
	g_interrupts++;
}

static void mode_close_handler(bool quit)
{
	struct port_window_status status;
	host_handler before = host_signal(2, count_interrupt);
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_window(LIBRARY_FOCUS_GAINED);
	present_test_frame();
	TEST_CHECK("close", "the window library left the program's own interrupt handler in place",
		host_signal(2, count_interrupt) == count_interrupt);
	void *window = test_window();
	unsigned int flags = window ? g_window_flags(window) : 0;
	port_window_read_status(&status);
	TEST_CHECK("close", "before the close: the window open and shown, focused, the mouse's capture asked for",
		status.state == PORT_WINDOW_OPEN && (flags & 0x4u) && !(flags & 0x8u) && status.focused == 1 &&
		status.capture_wanted == 1 && status.hidden_at_close == 0);
	host_usleep(30000);
	push_key(KEY_W, true);
	push_button(1, true);
	push_motion(30, 0);
	present_test_frame();
	push_wheel(1);
	TEST_CHECK("close", "before the close: W, the left button, a wheel notch and the mouse's motion at the game's "
		"read (the left stick up, the right trigger, Y, the right stick right)", read_pad(g_pad) &&
		g_state.Gamepad.sThumbLY == 32767 && g_state.Gamepad.bAnalogButtons[7] == 255 &&
		g_state.Gamepad.bAnalogButtons[3] == 255 && g_state.Gamepad.sThumbRX > 9000);
	if (quit)
	{
		library_event event;
		test_fill(&event, 0, sizeof(event));
		event.kind = LIBRARY_QUIT;
		push(&event);
	}
	else
		push_window(LIBRARY_CLOSE);
	/* in the same turn of the queue after the close: a key, a button, the
	   full-screen key and the focus back */
	unsigned long switches = status.switches;
	push_key(KEY_D, true);
	push_button(3, true);
	push_key(KEY_F11, true);
	push_window(LIBRARY_FOCUS_GAINED);
	host_fflush(0);
	present_test_frame();
	/* the handler: the signal goes to the process, and any of its threads
	   may take it */
	for (int i = 0; i < 200 && g_interrupts == 0; i++)
		host_usleep(10000);
	TEST_CHECK("close", "the program's own handler ran once at the close, and the close's call came back to the "
		"program", g_interrupts == 1);
	port_window_read_status(&status);
	flags = window ? g_window_flags(window) : 0;
	TEST_CHECK("close", "the window closed and hidden at once (the library's flags; the status says so)",
		status.state == PORT_WINDOW_CLOSED && (flags & 0x8u) && !(flags & 0x4u) && status.hidden_at_close == 1);
	TEST_CHECK("close", "the mouse let go, and not asked for again by the focus after the close",
		status.focused == 0 && status.capture_wanted == 0 && status.captured == 0);
	TEST_CHECK("close", "the full-screen key after the close switches nothing", status.switches == switches &&
		status.fullscreen == 0 && !(flags & 0x1u));
	TEST_CHECK("close", "the game's read: nothing held (W and the left button were still down; D and the right "
		"button, pressed after the close, never reach it)", read_pad(g_pad) && nothing_held());
	unsigned long frames = status.frames, undrawn = status.undrawn, events = status.events;
	push_key(KEY_S, true);
	push_window(LIBRARY_CLOSE);
	int later = present_test_frame();
	port_window_read_status(&status);
	TEST_CHECK("close", "a frame after the close is not shown (0), nor counted as not drawn, and no event is taken",
		later == 0 && status.frames == frames && status.undrawn == undrawn && status.events == events);
	TEST_CHECK("close", "port_window_wanted is 0 after the close", port_window_wanted() == 0);
	host_usleep(50000);
	TEST_CHECK("close", "nothing held at later reads either, and no second interrupt (a second close is not taken)",
		read_pad(g_pad) && nothing_held() && read_pad(g_pad) && nothing_held() && g_interrupts == 1);
	DWORD insertions = 0, removals = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK("close", "the keyboard gamepad stays plugged in (no removal for the game to see)", removals == 0);
	host_signal(2, before);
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

/* with no window open, an answer reads
   only the window's flag: the calls' counts on this thread (the host's
   clock and its lock, window_test_calls.c) over many answers, none taking
   the events, stay as they were. No time is measured */
static bool answers_free(int count)
{
	unsigned long clocks, locks, clocks_after, locks_after;
	int taken = 0;
	window_test_calls(&clocks, &locks);
	for (int i = 0; i < count; i++)
		taken += port_window_answer();
	window_test_calls(&clocks_after, &locks_after);
	printf("NOTE answer: %d answers with no window open: %d took the events, %lu clock reads, %lu lock takings\n",
		count, taken, clocks_after - clocks, locks_after - locks);
	return taken == 0 && clocks_after == clocks && locks_after == locks;
}

/* the counts move as the window's own calls make them: a read of the
   window's status takes its lock */
static bool calls_counted()
{
	struct port_window_status status;
	unsigned long clocks, locks, clocks_after, locks_after;
	window_test_calls(&clocks, &locks);
	port_window_read_status(&status);
	host_seconds(HOST_CLOCK_STEADY);
	window_test_calls(&clocks_after, &locks_after);
	return locks_after > locks && clocks_after > clocks;
}

/* the window answered within a long frame (port_window_answer, README.md
   "Answered within a long frame"): with no frame and no read, an answer
   on the presenting thread 50 ms after the last events takes the waiting
   ones (a key and a button), and the game's next read has them; called
   again at once it takes nothing; on another thread nothing; in a frame
   of 2.5 s with the answer called every 20 ms the answers keep taking the
   events at most every 50 ms and
   the title's rate (HALO2_PORT_WINDOW_TITLE_RATE=1, test.py) is given
   again within it, and says at last that the game loads; the close taken by an answer
   (the program's own interrupt handler set, as in close-handler) ends
   the window as at a frame, and later answers do nothing */
static int volatile g_answered_elsewhere = -1;

static DWORD WINAPI answer_elsewhere(LPVOID unused)
{
	(void)unused;
	g_answered_elsewhere = port_window_answer();
	return 0;
}

static void mode_answer()
{
	struct port_window_status status;
	host_handler before = host_signal(2, count_interrupt);
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_window(LIBRARY_FOCUS_GAINED);
	present_test_frame();
	read_pad(g_pad);
	port_window_read_status(&status);
	unsigned long events = status.events, reads = status.reads, answers = status.answers;
	TEST_CHECK("answer", "no answer counted before any call", answers == 0);
	push_key(KEY_W, true);
	push_button(1, true);
	host_usleep(60000);
	int first = port_window_answer();
	port_window_read_status(&status);
	TEST_CHECK("answer", "within a frame, with no read, 50 ms after the last events: the answer takes the waiting "
		"ones (a key and a button)", first == 1 && status.events == events + 2 && status.reads == reads &&
		status.answers == 1);
	TEST_CHECK("answer", "the game's next read: W and the left button held", read_pad(g_pad) &&
		g_state.Gamepad.sThumbLY == 32767 && g_state.Gamepad.bAnalogButtons[7] == 255);
	int quick = 0;
	for (int i = 0; i < 100; i++)
		quick += port_window_answer();
	printf("NOTE answer: of 100 calls back to back, %d took the events\n", quick);
	TEST_CHECK("answer", "called again at once (100 calls back to back): within 50 ms of the last events nothing "
		"is taken (at most a few of them, a call held up by the host)", quick <= 5);
	host_usleep(60000);
	void *thread = CreateThread(NULL, 0, answer_elsewhere, NULL, 0, NULL);
	if (thread)
	{
		WaitForSingleObject(thread, INFINITE);
		CloseHandle(thread);
	}
	TEST_CHECK("answer", "on a thread other than the presenting one: nothing (0)", thread &&
		g_answered_elsewhere == 0);
	/* the 50 ms run from the last taking of the events, the frames' and
	   the reads' own as well as the answers' */
	host_usleep(60000);
	present_test_frame();
	int after_frame = port_window_answer();
	host_usleep(60000);
	read_pad(g_pad);
	int after_read = port_window_answer();
	TEST_CHECK("answer", "an answer at once after a frame, or after a read, takes nothing: they took the events "
		"themselves", after_frame == 0 && after_read == 0);
	/* a frame of 2.5 s: answered every 20 ms, keys let go within it */
	push_key(KEY_W, false);
	push_button(1, false);
	port_window_read_status(&status);
	unsigned long updates = status.title_updates;
	/* the frames the first rate within it should count: those handed
	   since the window opened, or since the one rate given before (at a
	   frame, when this host was slow); not known after two */
	unsigned long handed = status.frames + status.undrawn - (updates == 1 ? status.title_frames : 0);
	long first_rate = -1;
	answers = status.answers;
	/* how long the window went unanswered, as the window counts
	   it (the stretches between two takings of its events), beside this
	   test's own longest turn of the loop */
	unsigned long halves = status.unanswered_half_seconds;
	double longest_turn = 0;
	double began = host_seconds(HOST_CLOCK_STEADY), turn = began;
	while (host_seconds(HOST_CLOCK_STEADY) - began < 2.5)
	{
		port_window_answer();
		port_window_read_status(&status);
		if (first_rate < 0 && status.title_updates > updates)
			first_rate = (long)status.title_frames;
		host_usleep(20000);
		double now = host_seconds(HOST_CLOCK_STEADY);
		if (now - turn > longest_turn)
			longest_turn = now - turn;
		turn = now;
	}
	port_window_read_status(&status);
	printf("NOTE answer: unanswered: the longest stretch between two takings so far %lu us, %lu of half a second or "
		"more; the test's longest turn in the answered frame %.0f us\n", status.unanswered_longest_microseconds,
		status.unanswered_half_seconds, longest_turn * 1e6);
	TEST_CHECK("answer", "a frame of 2.5 s answered every 20 ms: the window counts no stretch of half a second "
		"unanswered in it (unless this host held the test itself up that long)",
		status.unanswered_half_seconds == halves || longest_turn > 0.4);
	printf("NOTE answer: the first rate within the frame counted %ld frames, of %lu handed before it%s\n", first_rate,
		handed, updates > 1 ? " (two rates given before it: not checked)" : "");
	TEST_CHECK("answer", "the first rate given within it counts the frames handed before it, no more (an answer "
		"hands no frame)", updates > 1 || first_rate == (long)handed);
	port_window_read_status(&status);
	printf("NOTE answer: a frame of 2.5 s: %lu answers, %lu us in them; the title \"%s\"\n", status.answers - answers,
		status.answer_microseconds, status.title);
	TEST_CHECK("answer", "a frame of 2.5 s, the answer called every 20 ms: the answers keep taking the events, "
		"every 50 ms at most (at least 25 of them, at most 50)", status.answers - answers >= 25 &&
		status.answers - answers <= 50);
	TEST_CHECK("answer", "and the title's rate given again within it; after two seconds it says that the game loads",
		status.title_updates > updates && test_same(status.title, "Halo 2 (native port): loading, please wait"));
	TEST_CHECK("answer", "the keys let go within it read as let go", read_pad(g_pad) && nothing_held());
	/* what is pressed and let go early in a frame of
	   1.2 s, whose answers take the events some twenty times and hand the
	   state over at each once the reads have been quiet for half a second */
	push_window(LIBRARY_FOCUS_GAINED);
	present_test_frame();
	read_pad(g_pad);
	push_key(KEY_W, true);
	push_key(KEY_W, false);
	push_key(KEY_Q, true);
	push_key(KEY_Q, false);
	push_button(1, true);
	push_button(1, false);
	push_wheel(1);
	push_wheel(1);
	push_motion(300, 0);
	began = host_seconds(HOST_CLOCK_STEADY);
	while (host_seconds(HOST_CLOCK_STEADY) - began < 1.2)
	{
		port_window_answer();
		host_usleep(20000);
	}
	bool wheel[6];
	bool tapped = read_pad(g_pad) && g_state.Gamepad.sThumbLY == 32767 && g_state.Gamepad.bAnalogButtons[1] == 255 &&
		g_state.Gamepad.bAnalogButtons[7] == 255;
	bool turned = g_state.Gamepad.sThumbRX > 9000;
	wheel[0] = g_state.Gamepad.bAnalogButtons[3] == 255;
	TEST_CHECK("answer", "a key of a stick, a key of a button and a mouse button tapped early in a frame of 1.2 s: all "
		"three at the game's next read", tapped);
	TEST_CHECK("answer", "and the mouse's motion of the whole frame", turned);
	bool gone = read_pad(g_pad) && g_state.Gamepad.sThumbLY == 0 && g_state.Gamepad.bAnalogButtons[1] == 0 &&
		g_state.Gamepad.bAnalogButtons[7] == 0;
	wheel[1] = g_state.Gamepad.bAnalogButtons[3] == 255;
	TEST_CHECK("answer", "the read after that has the three let go", gone);
	for (int i = 2; i < 6; i++)
		wheel[i] = read_pad(g_pad) && g_state.Gamepad.bAnalogButtons[3] == 255;
	TEST_CHECK("answer", "two notches of the wheel in the frame are two presses of two reads each",
		wheel[0] && wheel[1] && !wheel[2] && wheel[3] && wheel[4] && !wheel[5]);
	/* 0.7 s with no frame, read or answer: one stretch of half
	   a second or more, counted at the next taking */
	port_window_read_status(&status);
	halves = status.unanswered_half_seconds;
	host_usleep(700000);
	int late = port_window_answer();
	port_window_read_status(&status);
	TEST_CHECK("answer", "0.7 s with no frame, read or answer: the next taking counts one stretch of half a second "
		"or more, and the longest stretch is that long", late == 1 && status.unanswered_half_seconds == halves + 1 &&
		status.unanswered_longest_microseconds >= 700000 && status.unanswered_longest_microseconds < 5000000);
	/* the close, taken by an answer */
	push_window(LIBRARY_CLOSE);
	host_usleep(60000);
	int closing = port_window_answer();
	for (int i = 0; i < 200 && g_interrupts == 0; i++)
		host_usleep(10000);
	port_window_read_status(&status);
	TEST_CHECK("answer", "the close taken by an answer: the program's handler ran once, the window closed and "
		"hidden", closing == 1 && g_interrupts == 1 && status.state == PORT_WINDOW_CLOSED && status.hidden_at_close == 1);
	host_usleep(60000);
	TEST_CHECK("answer", "after the close an answer does nothing (0)", port_window_answer() == 0);
	TEST_CHECK("answer", "after the close 1000 answers read no clock and take no lock",
		answers_free(1000));
	host_signal(2, before);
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
	host_usleep(20000);
	TEST_CHECK("fallback", "with no window port_window_answer does nothing (0)", port_window_answer() == 0);
	TEST_CHECK("fallback", "the test counts this thread's clock reads and lock takings (a status read moves them)",
		calls_counted());
	TEST_CHECK("fallback", "with no window 1000 answers read no clock and take no lock",
		answers_free(1000));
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
	host_usleep(20000);
	TEST_CHECK("fallback", "without the switch port_window_answer does nothing (0), and loads nothing",
		port_window_answer() == 0 && port_window_wanted() == 0);
	TEST_CHECK("fallback", "without the switch 1000 answers read no clock and take no lock",
		calls_counted() && answers_free(1000));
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
	if (test_same(mode, "accelerates"))
	{
		/* whether the library makes an accelerated 2-D renderer on this
		   host's driver (SDL_VIDEODRIVER, test.py), for a hidden window of
		   its own (0x8: hidden), asked here without the window's code */
		void *(__cdecl *start)(unsigned int) = 0, *(__cdecl *create)(const char *, int, int, int, int, unsigned int) = 0;
		void *(__cdecl *renderer)(void *, int, unsigned int) = 0;
		void *made = 0;
		if (load_library())
		{
			*(void **)&start = host_dlsym(g_library, "SDL_Init");
			*(void **)&create = host_dlsym(g_library, "SDL_CreateWindow");
			*(void **)&renderer = host_dlsym(g_library, "SDL_CreateRenderer");
		}
		if (start && create && renderer && ((int (__cdecl *)(unsigned int))start)(0x20) == 0)
		{
			void *window = create("accelerates", 0, 0, 64, 48, 0x8);
			made = window ? renderer(window, -1, 0x2) : 0;
		}
		printf("ACCELERATES %s\n", made ? "yes" : "no");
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
		else if (test_same(mode, "late-input"))
			mode_late_input();
		else if (test_same(mode, "script"))
			mode_script(false);
		else if (test_same(mode, "script-first"))
			mode_script(true);
		else if (test_same(mode, "script-missing"))
			mode_script_missing();
		else if (test_same(mode, "keys"))
			mode_keys(argc > 2 ? argv[2] : "0");
		else if (test_same(mode, "walk") && argc > 3)
			mode_walk(argv[2], argv[3]);
		else if (test_same(mode, "changes"))
			mode_changes();
		else if (test_same(mode, "map"))
			mode_map();
		else if (test_same(mode, "aim") && argc > 2)
			mode_aim(test_same(argv[2], "1"));
		else if (test_same(mode, "aim-map"))
			mode_aim_map();
		else if (test_same(mode, "map-file"))
			mode_map_file();
		else if (test_same(mode, "beside-first"))
			mode_beside_first();
		else if (test_same(mode, "beside"))
			mode_beside();
		else if (test_same(mode, "cost"))
			mode_cost();
		else if (test_same(mode, "events"))
			mode_events();
		else if (test_same(mode, "identical"))
			mode_identical();
		else if (test_same(mode, "renderer"))
			mode_renderer();
		else if (test_same(mode, "lost"))
			mode_lost();
		else if (test_same(mode, "filter"))
			mode_filter();
		else if (test_same(mode, "vsync"))
			mode_vsync();
		else if (test_same(mode, "rate"))
			mode_rate();
		else if (test_same(mode, "title"))
			mode_title();
		else if (test_same(mode, "summary"))
			mode_summary();
		else if (test_same(mode, "resize"))
			mode_resize();
		else if (test_same(mode, "fullscreen"))
			mode_fullscreen();
		else if (test_same(mode, "fullscreen-start"))
			mode_fullscreen_start();
		else if (test_same(mode, "scale-auto") && argc > 3)
			mode_scale_auto(argv[2], argv[3]);
		else if (test_same(mode, "fullscreen-key"))
			mode_fullscreen_key();
		else if (test_same(mode, "close"))
			mode_close(false);
		else if (test_same(mode, "quit"))
			mode_close(true);
		else if (test_same(mode, "close-handler"))
			mode_close_handler(false);
		else if (test_same(mode, "answer"))
			mode_answer();
		else if (test_same(mode, "quit-handler"))
			mode_close_handler(true);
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
