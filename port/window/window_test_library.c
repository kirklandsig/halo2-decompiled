/* port/window/window_test_library.c: checks of the window's common part
   (window.c) and of its library backend (window_library.c) on Linux with
   the window library made up here: this program is linked with the port's
   own objects of the two, and the linker hands it their calls of the
   loader and of the clock (test.py). So any call of the library can be
   missing or fail at the moment a check needs, the window can be without
   the focus, hours pass at once, and every run is the same, on a host with
   no window library too. The runtime's calls the window makes are answered
   here as well: the gamepad's state is only kept. Each part runs in a
   process of its own, as the window opens once in a program.

   With no word every check is made, as "PASS <part> <what>" or "FAIL
   <part> <what>". With the word threads (test.py builds the program a
   second time for that, with the compiler's race detector and the calls
   renamed by the compiler, as the linker would hand over the detector's
   own too) the window is opened, drawn, read and answered from three
   threads, and the detector says what it finds. */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "window.h"
#include "window_backend.h"
#include "../runtime/host_input.h"
#include "../runtime/host_faults.h"
#include "../runtime/host_player.h"

static int failures;

static void check(const char *part, const char *what, int passed)
{
	printf("%s %s %s\n", passed ? "PASS" : "FAIL", part, what);
	fflush(stdout);
	failures += !passed;
}

/* ---- the clock: a microsecond passes at each reading, and what a check
   says at once ---- */

static long long clock_now = 1000000000000ll;

static void pass(double seconds)
{
	__atomic_add_fetch(&clock_now, (long long)(seconds * 1e9), __ATOMIC_RELAXED);
}

int __wrap_clock_gettime(clockid_t clock, struct timespec *now);
int __wrap_clock_gettime(clockid_t clock, struct timespec *now)
{
	long long at = __atomic_add_fetch(&clock_now, 1000, __ATOMIC_RELAXED);
	now->tv_sec = at / 1000000000;
	now->tv_nsec = at % 1000000000;
	return 0;
}

/* ---- the runtime's side ---- */

static pthread_mutex_t pad_lock = PTHREAD_MUTEX_INITIALIZER;
static void (PORT_HOST_CALL *before_read)(int port);
static struct
{
	unsigned char analog[8];
	int left_x, left_y, right_x, right_y;
	unsigned buttons;
	int unread;
} pad;
static unsigned long interrupts;

int PORT_HOST_CALL port_gamepad_claim(void)
{
	return 0;
}
void PORT_HOST_CALL port_gamepad_connect(int port)
{
}
int PORT_HOST_CALL port_gamepad_script_port(void)
{
	return -1;
}
void PORT_HOST_CALL port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	pthread_mutex_lock(&pad_lock);
	memcpy(pad.analog, analog, sizeof(pad.analog));
	pad.buttons = buttons;
	pad.left_x = left_x;
	pad.left_y = left_y;
	pad.right_x = right_x;
	pad.right_y = right_y;
	pad.unread = 1;
	pthread_mutex_unlock(&pad_lock);
}
int PORT_HOST_CALL port_gamepad_state_read(int port)
{
	int read;
	pthread_mutex_lock(&pad_lock);
	read = !pad.unread;
	pthread_mutex_unlock(&pad_lock);
	return read;
}
void PORT_HOST_CALL port_gamepad_beside(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	port_gamepad_set_state(port, buttons, analog, left_x, left_y, right_x, right_y);
}
int PORT_HOST_CALL port_gamepad_beside_there(int port)
{
	return 1;
}
/* 1: a fourth gamepad has come into the keyboard's port */
static int pad_joined;
static int lent;
int PORT_HOST_CALL port_gamepad_lend(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	lent++;
	if (!pad_joined)
		port_gamepad_set_state(port, buttons, analog, left_x, left_y, right_x, right_y);
	return pad_joined;
}
void PORT_HOST_CALL port_gamepad_port_calls(int port, void (PORT_HOST_CALL *before)(int port))
{
	pthread_mutex_lock(&pad_lock);
	before_read = before;
	pthread_mutex_unlock(&pad_lock);
}
void PORT_HOST_CALL port_host_interrupt(void)
{
	interrupts++;
}
void PORT_HOST_CALL port_host_player_say(const char *prefix, const char *text)
{
	fprintf(stderr, "message: %s%s\n", prefix, text);
}

/* the ports whose gamepad the window says the player is away from */
static unsigned pads_away;
static int pads_told;
void PORT_HOST_CALL port_gamepad_away(unsigned ports);
void PORT_HOST_CALL port_gamepad_away(unsigned ports)
{
	pads_away = ports;
	pads_told++;
}

/* the game's read of the window's port */
static void read_pad(void)
{
	void (PORT_HOST_CALL *before)(int port);
	pthread_mutex_lock(&pad_lock);
	before = before_read;
	pthread_mutex_unlock(&pad_lock);
	if (before)
		before(0);
	pthread_mutex_lock(&pad_lock);
	pad.unread = 0;
	pthread_mutex_unlock(&pad_lock);
}

static int nothing_held(void)
{
	int i, held = pad.buttons || pad.left_x || pad.left_y || pad.right_x || pad.right_y;
	for (i = 0; i < 8; i++)
		held |= pad.analog[i];
	return !held;
}

/* ---- the made-up library: one window, its events a list, one renderer
   that says what it was last told ---- */

#define FLAG_SHOWN 0x4u
#define FLAG_FOCUS 0x200u
#define XRGB32 0x16161804u
#define THE_LIBRARY ((void *)(uintptr_t)0x10)
#define THE_WINDOW ((void *)(uintptr_t)0x20)
#define THE_RENDERER ((void *)(uintptr_t)0x30)
#define A_TEXTURE 0x40u /* and the ones after it */

struct place
{
	int x, y, width, height;
};
struct format
{
	uint32_t format;
	void *palette;
	uint8_t bits, bytes;
};
struct surface
{
	uint32_t flags;
	struct format *format;
	int width, height, pitch;
	void *pixels;
};
struct renderer_info
{
	const char *name;
	uint32_t flags, format_count, formats[16];
	int width, height;
};

static struct
{
	/* what a check sets */
	const char *lacks, *fails; /* a call the library has not; one that fails */
	long fails_after, fails_for; /* the uses before the first failure, and how many fail (-1: all) */
	const char *loader_says; /* the library cannot be loaded: the loader's words */
	int no_focus, no_renderer;
	double show_takes; /* the seconds the display takes for a frame */
	/* the state */
	uint32_t events[64][14], flags;
	unsigned first, last;
	int width, height, textures;
	struct { int width, height; } texture[256];
	unsigned target;    /* the texture drawn into, 0: the window */
	struct place drawn; /* the last copy into the window */
	unsigned long handed; /* frames the display got */
	/* the window's place; where the library puts the window on the way back
	   from full screen (from its old place), in how long its size is the
	   old one again; how often it was then placed */
	int x, y, back_x, back_y, old_width, old_height, placed;
	double back_takes;
	long long back_at;
	unsigned long let_go, taken; /* how often the mouse was */
	int captured;       /* the mouse is the window's now */
	int displays, hidden, shown; /* the displays; how often the window was hidden and shown */
	unsigned long given_back;    /* the pieces of memory that are free again */
	int saver;          /* the display may go to its rest now */
	char driver[32], drivers[64]; /* the driver asked for, and all that were started */
	char title[128];              /* the window's title as it was last set */
	unsigned long titles;         /* how often it was */
	const char *no_driver; /* one that does not start */
	long uses;
	void *real;
	intptr_t failure;
} library = {.fails_for = -1};
/* set by the random walk (window_test_library_walk.c): its own surface and
   its own way in and out of full screen */
static struct surface *(*other_surface)(void);
static void (*other_fullscreen)(int on);
static unsigned char surface_pixels[1024 * 768 * 4];

static int my_start(uint32_t parts)
{
	snprintf(library.drivers + strlen(library.drivers), sizeof(library.drivers) - strlen(library.drivers), "[%s]",
		library.driver);
	return library.no_driver && strcmp(library.no_driver, library.driver) == 0 ? -1 : 0;
}
static void my_stop(void)
{
}
static const char *my_error(void)
{
	return "the made-up library's reason";
}
static int my_set(const char *name, const char *value)
{
	if (strcmp(name, "SDL_VIDEODRIVER") == 0)
		snprintf(library.driver, sizeof(library.driver), "%s", value);
	return 1;
}
/* set: the library takes a while to open its window, so that the other
   threads are sure to ask something meanwhile */
static int slow_window;
static void *my_window(const char *title, int x, int y, int width, int height, uint32_t flags)
{
	if (slow_window)
		usleep(30000);
	library.width = width;
	library.height = height;
	library.flags = FLAG_SHOWN | (library.no_focus ? 0 : FLAG_FOCUS);
	return THE_WINDOW;
}
static void my_set_size(void *window, int width, int height)
{
	library.width = width;
	library.height = height;
}
static void my_get_size(void *window, int *width, int *height)
{
	if (library.back_at && clock_now >= library.back_at)
	{
		library.back_at = 0;
		library.width = library.old_width;
		library.height = library.old_height;
		library.x += library.back_x;
		library.y += library.back_y;
	}
	*width = library.width;
	*height = library.height;
}
static void my_minimum(void *window, int width, int height)
{
}
static int my_fullscreen(void *window, uint32_t flags)
{
	static int old_x, old_y;
	if (other_fullscreen)
	{
		other_fullscreen(flags != 0);
		return 0;
	}
	if (flags)
	{
		old_x = library.x;
		old_y = library.y;
		library.old_width = library.width;
		library.old_height = library.height;
		library.x = library.y = 0;
		library.width = 1024;
		library.height = 768;
	}
	else
	{
		library.x = old_x;
		library.y = old_y;
		library.back_at = clock_now + (long long)(library.back_takes * 1e9);
	}
	return 0;
}
static void my_get_place(void *window, int *x, int *y)
{
	*x = library.x;
	*y = library.y;
}
static void my_set_place(void *window, int x, int y)
{
	library.x = x;
	library.y = y;
	library.placed++;
}
static struct surface *my_surface(void *window)
{
	static struct format format = {XRGB32, NULL, 32, 4};
	static struct surface surface;
	if (other_surface)
		return other_surface();
	surface.format = &format;
	surface.width = library.width;
	surface.height = library.height;
	surface.pitch = library.width * 4;
	surface.pixels = surface_pixels;
	return &surface;
}
static int my_update_surface(void *window)
{
	pass(library.show_takes);
	library.handed++;
	return 0;
}
static int my_event(uint32_t *event)
{
	if (library.first == library.last)
		return 0;
	memcpy(event, library.events[library.first++ % 64], 56);
	return 1;
}
static int my_relative(int on)
{
	if (on)
		library.taken++;
	else
		library.let_go++;
	library.captured = on;
	return 0;
}
static int my_saver(void)
{
	return library.saver;
}
static void my_saver_on(void)
{
	library.saver = 1;
}
static void my_saver_off(void)
{
	library.saver = 0;
}
static uint32_t my_flags(void *window)
{
	return library.flags;
}
static uint32_t my_number(void *window)
{
	return 1;
}
static const char *driver_name = "made-up";
static const char *my_driver(void)
{
	return driver_name;
}
static int my_convert(int width, int height, uint32_t from, const void *pixels, int pitch, uint32_t to, void *out,
	int out_pitch)
{
	return 0;
}
static void my_version(uint8_t *version)
{
	version[0] = 2;
	version[1] = 30;
	version[2] = 0;
}
static int my_usable(int display, struct place *place)
{
	const struct place all = {0, 0, 1024, 768};
	*place = all;
	return 0;
}
static void my_title(void *window, const char *title)
{
	snprintf(library.title, sizeof(library.title), "%s", title);
	library.titles++;
}
static void my_hide(void *window)
{
	library.flags = (library.flags & ~FLAG_SHOWN) | 0x8u;
	library.hidden++;
}
static void my_show(void *window)
{
	library.flags = (library.flags & ~0x8u) | FLAG_SHOWN;
	library.shown++;
}
static int my_displays(void)
{
	return library.displays;
}
/* the library's pieces of memory: a program may put its own calls in the
   place of these, and the library then asks those */
static void my_give_back(void *piece)
{
	__atomic_add_fetch(&library.given_back, 1, __ATOMIC_RELAXED);
	free(piece);
}
static void (*give_back)(void *) = my_give_back;
static void my_memory(void *(**make)(size_t), void *(**make_clear)(size_t, size_t), void *(**again)(void *, size_t),
	void (**back)(void *))
{
	*make = malloc;
	*make_clear = calloc;
	*again = realloc;
	*back = give_back;
}
static int my_memory_set(void *(*make)(size_t), void *(*make_clear)(size_t, size_t), void *(*again)(void *, size_t),
	void (*back)(void *))
{
	(void)make, (void)make_clear, (void)again;
	give_back = back;
	return 0;
}
static int (*event_watch)(void *, uint32_t *);
static void my_watch(int (*call)(void *, uint32_t *), void *with)
{
	event_watch = call;
}
static void *my_renderer(void *window, int index, uint32_t kinds)
{
	return library.no_renderer ? NULL : THE_RENDERER;
}
static void my_let_go(void *renderer)
{
}
static int my_renderer_info(void *renderer, struct renderer_info *info)
{
	info->name = "made-up";
	info->flags = 0x2u | 0x8u; /* accelerated, and draws into textures */
	return 0;
}
/* as the library documents it: the size of what is drawn into now */
static int my_output_size(void *renderer, int *width, int *height)
{
	*width = library.target ? library.texture[library.target - A_TEXTURE].width : library.width;
	*height = library.target ? library.texture[library.target - A_TEXTURE].height : library.height;
	return 0;
}
static void *my_texture(void *renderer, uint32_t format, int access, int width, int height)
{
	int number = library.textures++ % 256;
	library.texture[number].width = width;
	library.texture[number].height = height;
	return (void *)(uintptr_t)(A_TEXTURE + number);
}
static void my_texture_gone(void *texture)
{
}
static int my_texture_set(void *texture, int value)
{
	return 0;
}
static int my_texture_update(void *texture, const void *place, const void *pixels, int pitch)
{
	return 0;
}
static int my_colour(void *renderer, int red, int green, int blue, int alpha)
{
	return 0;
}
static int my_viewport(void *renderer, const struct place *place)
{
	return 0;
}
static int my_clear(void *renderer)
{
	return 0;
}
static int my_copy(void *renderer, void *texture, const struct place *from, const struct place *to)
{
	if (!library.target && to)
		library.drawn = *to;
	return 0;
}
static int my_target(void *renderer, void *texture)
{
	library.target = (unsigned)(uintptr_t)texture;
	return 0;
}
static void my_present(void *renderer)
{
	pass(library.show_takes);
	/* what is drawn into a texture is on no display */
	library.handed += !library.target;
}
static int my_read(void *renderer, const void *place, uint32_t format, void *pixels, int pitch)
{
	return 0;
}
static int my_refresh(void *renderer, int on)
{
	return 0;
}
static int my_mode(void *window, void *mode)
{
	return -1;
}

/* the calls by name, and what each gives when it fails (void: it only did
   nothing) */
static const struct
{
	const char *name;
	void *call;
	intptr_t failure;
	int needed; /* 1: no window without it; 2: no renderer without it */
} calls[] = {
	{"SDL_Init", (void *)my_start, -1, 1}, {"SDL_Quit", (void *)my_stop, 0, 1},
	{"SDL_GetError", (void *)my_error, (intptr_t)"", 1}, {"SDL_SetHint", (void *)my_set, 0, 1},
	{"SDL_CreateWindow", (void *)my_window, 0, 1}, {"SDL_SetWindowSize", (void *)my_set_size, 0, 1},
	{"SDL_GetWindowSize", (void *)my_get_size, 0, 1}, {"SDL_SetWindowMinimumSize", (void *)my_minimum, 0, 1},
	{"SDL_SetWindowFullscreen", (void *)my_fullscreen, -1, 1}, {"SDL_GetWindowSurface", (void *)my_surface, 0, 1},
	{"SDL_UpdateWindowSurface", (void *)my_update_surface, -1, 1}, {"SDL_PollEvent", (void *)my_event, 0, 1},
	{"SDL_SetRelativeMouseMode", (void *)my_relative, -1, 1}, {"SDL_GetWindowFlags", (void *)my_flags, 0, 1},
	{"SDL_GetWindowID", (void *)my_number, 0, 1}, {"SDL_GetCurrentVideoDriver", (void *)my_driver, 0, 1},
	{"SDL_ConvertPixels", (void *)my_convert, -1, 1}, {"SDL_GetVersion", (void *)my_version, 0, 1},
	{"SDL_StopTextInput", (void *)my_stop, 0, 0}, {"SDL_GetDisplayUsableBounds", (void *)my_usable, -1, 0},
	{"SDL_SetWindowTitle", (void *)my_title, 0, 0}, {"SDL_HideWindow", (void *)my_hide, 0, 0},
	{"SDL_GetWindowPosition", (void *)my_get_place, 0, 0}, {"SDL_SetWindowPosition", (void *)my_set_place, 0, 0},
	{"SDL_CreateRenderer", (void *)my_renderer, 0, 2}, {"SDL_DestroyRenderer", (void *)my_let_go, 0, 2},
	{"SDL_GetRendererInfo", (void *)my_renderer_info, -1, 2},
	{"SDL_GetRendererOutputSize", (void *)my_output_size, -1, 2}, {"SDL_CreateTexture", (void *)my_texture, 0, 2},
	{"SDL_DestroyTexture", (void *)my_texture_gone, 0, 2}, {"SDL_UpdateTexture", (void *)my_texture_update, -1, 2},
	{"SDL_SetTextureBlendMode", (void *)my_texture_set, -1, 2}, {"SDL_SetRenderDrawColor", (void *)my_colour, -1, 2},
	{"SDL_RenderSetViewport", (void *)my_viewport, -1, 2}, {"SDL_RenderClear", (void *)my_clear, -1, 2},
	{"SDL_RenderCopy", (void *)my_copy, -1, 2}, {"SDL_RenderPresent", (void *)my_present, 0, 2},
	{"SDL_RenderReadPixels", (void *)my_read, -1, 2}, {"SDL_SetTextureScaleMode", (void *)my_texture_set, -1, 0},
	{"SDL_RenderSetVSync", (void *)my_refresh, -1, 0}, {"SDL_GetWindowDisplayMode", (void *)my_mode, -1, 0},
	{"SDL_SetRenderTarget", (void *)my_target, -1, 0}, {"SDL_IsScreenSaverEnabled", (void *)my_saver, 0, 0},
	{"SDL_EnableScreenSaver", (void *)my_saver_on, 0, 0}, {"SDL_DisableScreenSaver", (void *)my_saver_off, 0, 0},
	{"SDL_ShowWindow", (void *)my_show, 0, 0}, {"SDL_GetNumVideoDisplays", (void *)my_displays, -1, 0},
	{"SDL_GetMemoryFunctions", (void *)my_memory, 0, 0}, {"SDL_SetMemoryFunctions", (void *)my_memory_set, -1, 0},
	{"SDL_AddEventWatch", (void *)my_watch, 0, 0}};
#define CALLS (sizeof(calls) / sizeof(calls[0]))

/* the call that fails: through to the made-up one but for its failures
   (none takes more words than eight) */
typedef intptr_t (*any_call)(intptr_t, intptr_t, intptr_t, intptr_t, intptr_t, intptr_t, intptr_t, intptr_t);
static intptr_t failing_call(intptr_t a, intptr_t b, intptr_t c, intptr_t d, intptr_t e, intptr_t f, intptr_t g,
	intptr_t h)
{
	long use = library.uses++ - library.fails_after;
	if (use >= 0 && (library.fails_for < 0 || use < library.fails_for))
		return library.failure;
	return ((any_call)library.real)(a, b, c, d, e, f, g, h);
}

void *__wrap_dlopen(const char *name, int flags);
void *__wrap_dlsym(void *from, const char *name);
int __wrap_dlclose(void *from);
char *__wrap_dlerror(void);
void *__wrap_dlopen(const char *name, int flags)
{
	return library.loader_says ? NULL : THE_LIBRARY;
}
void *__wrap_dlsym(void *from, const char *name)
{
	unsigned i;
	for (i = 0; i < CALLS && strcmp(calls[i].name, name) != 0; i++)
		;
	if (i == CALLS || (library.lacks && strcmp(library.lacks, name) == 0))
		return NULL;
	if (library.fails && strcmp(library.fails, name) == 0)
	{
		library.real = calls[i].call;
		library.failure = calls[i].failure;
		return (void *)failing_call;
	}
	return calls[i].call;
}
int __wrap_dlclose(void *from)
{
	return 0;
}
char *__wrap_dlerror(void)
{
	return (char *)library.loader_says;
}

/* ---- events and frames ---- */

static uint32_t *event_of(uint32_t kind)
{
	uint32_t *event = library.events[library.last++ % 64];
	memset(event, 0, 56);
	event[0] = kind;
	return event;
}
static void push_window(int what)
{
	event_of(0x200)[3] = (uint32_t)what;
}
/* the title bar's cross */
static void push_cross(void)
{
	push_window(14);
	event_of(0x100);
}
static void push_focus(int gained)
{
	library.flags = gained ? library.flags | FLAG_FOCUS : library.flags & ~FLAG_FOCUS;
	push_window(gained ? 12 : 13);
}
static void push_key(unsigned position, int down)
{
	event_of(down ? 0x300 : 0x301)[4] = position;
}
static void push_button(int button, int down)
{
	event_of(down ? 0x401 : 0x402)[4] = (uint32_t)button;
}
static void push_motion(int x, int y)
{
	uint32_t *event = event_of(0x400);
	event[7] = (uint32_t)x;
	event[8] = (uint32_t)y;
}
static void push_wheel(int y)
{
	event_of(0x403)[5] = (uint32_t)y;
}

#define KEY_A 4
#define KEY_D 7
#define KEY_K 14
#define KEY_SPACE 44

/* a small frame, so the hundreds of runs below take seconds */
#define WIDTH 64
#define HEIGHT 48
static unsigned char frame[WIDTH * HEIGHT * 4];

/* a frame, a sixtieth of a second after the last */
static int present(void)
{
	pass(1.0 / 60);
	return port_window_present(frame, WIDTH, HEIGHT, WIDTH * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

/* ---- a part in its own process, its lines on the standard error kept ---- */

static int said_file = -1;

/* how many of the lines said so far have these words in them */
static int said(const char *words)
{
	static char text[65536];
	ssize_t length = pread(said_file, text, sizeof(text) - 1, 0);
	int count = 0;
	char *line, *rest = text;
	text[length > 0 ? length : 0] = 0;
	while ((line = strsep(&rest, "\n")) != NULL)
		count += *line && strstr(line, words) != NULL;
	return count;
}

static void run_part(void (*part)(void))
{
	int status = 0;
	pid_t child;
	fflush(stdout);
	child = fork();
	if (child == 0)
	{
		char name[] = "/tmp/window-test-XXXXXX", text[4096];
		int own = dup(2);
		ssize_t length;
		off_t at = 0;
		said_file = mkstemp(name);
		unlink(name);
		dup2(said_file, 2);
		failures = 0;
		setenv("HALO2_PORT_WINDOW", "1", 1);
		frame[0] = 1; /* a picture with something in it */
		part();
		fflush(stdout);
		while ((length = pread(said_file, text, sizeof(text), at)) > 0)
		{
			if (write(own, text, (size_t)length) != length)
				break;
			at += length;
		}
		_exit(failures > 100 ? 100 : failures);
	}
	if (child < 0 || waitpid(child, &status, 0) != child || !WIFEXITED(status))
		check("run", "a part's process ends by itself", 0);
	else
		failures += WEXITSTATUS(status);
}

/* ---- a player's first hour ---- */

static void frames(double seconds)
{
	long long until = clock_now + (long long)(seconds * 1e9);
	while (clock_now < until)
		present();
}

#define KEY_F11 68
static void full_screen_and_back(void)
{
	int width, height;
	push_key(KEY_F11, 1);
	push_key(KEY_F11, 0);
	frames(1);
	push_key(KEY_F11, 1);
	push_key(KEY_F11, 0);
	frames(3);
	my_get_size(NULL, &width, &height); /* the desktop's change made by now, looked at or not */
}

/* ---- taps, as the game takes them in a level ---- */

/* The game's time: a level is there, it stands still, and at +8 its updates.
   The game's name for it, as window_room.c looks for it */
static unsigned char time_record[16];
unsigned char *volatile level_time __asm__("?g_game_time_globals@@3PAUs_game_time_globals@@A") = NULL;

static void updates_pass(int count)
{
	unsigned ticks;
	memcpy(&ticks, time_record + 8, sizeof(ticks));
	ticks += (unsigned)count;
	memcpy(time_record + 8, &ticks, sizeof(ticks));
}

/* a picture of the game's: the gamepad read, and then the updates that are
   due, 30 a second. An update takes an analog button's press at the read
   after the one that brought it, and a button of two states at once. What
   the updates saw of an analog button (0) and of the other (1): the
   presses, and the updates they were down in */
static struct
{
	double owed;
	int analog_before, down[2], presses[2], updates[2];
} hands;

static void read_picture(double seconds)
{
	pass(seconds);
	read_pad();
	port_window_present(frame, WIDTH, HEIGHT, WIDTH * 4, PORT_WINDOW_FORMAT_LINEAR_A);
}

static void updated_picture(double seconds, int analog, unsigned button)
{
	int updates, now[2], i;
	read_picture(seconds);
	now[0] = hands.analog_before > 30;
	hands.analog_before = pad.analog[analog];
	now[1] = (pad.buttons & button) != 0;
	hands.owed += seconds * 30;
	updates = (int)hands.owed;
	hands.owed -= updates;
	updates_pass(updates);
	for (i = 0; i < 2 && updates; i++)
	{
		hands.presses[i] += now[i] && !hands.down[i];
		hands.updates[i] += now[i] ? updates : 0;
		hands.down[i] = now[i];
	}
}

#define KEY_LCTRL 224
#define LEFT_STICK_IN 0x40u

static void tap(unsigned key)
{
	push_key(key, 1);
	push_key(key, 0);
}

static void part_tap(void)
{
	static const double tap_rates[] = {20, 30, 45, 60, 75, 144, 240};
	unsigned r;
	level_time = time_record;
	time_record[0] = 1;
	read_picture(1.0 / 60);
	read_picture(1.0 / 60);
	for (r = 0; r < sizeof(tap_rates) / sizeof(tap_rates[0]); r++)
	{
		const double rate = tap_rates[r];
		char line[200];
		int i, k;
		memset(&hands, 0, sizeof(hands));
		for (i = 0; i < 100; i++)
		{
			/* down and up within one picture, at another moment between two
			   updates each time */
			tap(KEY_SPACE);
			tap(KEY_LCTRL);
			for (k = 0; k < (int)(rate / 4) + i % 7; k++)
				updated_picture(1.0 / rate, 0, LEFT_STICK_IN);
		}
		snprintf(line, sizeof(line), "100 taps shorter than a picture at %.0f pictures a second: an update sees each "
			"of them, once (%d jumps, %d crouches)", rate, hands.presses[0], hands.presses[1]);
		check("tap", line, hands.presses[0] == 100 && hands.presses[1] == 100);
		snprintf(line, sizeof(line), "none is made long by it (%.1f updates a tap)", hands.updates[0] / 100.0);
		check("tap", line, hands.updates[0] <= 100 * (rate < 30 ? 4 : 3));
	}
	memset(&hands, 0, sizeof(hands));
	for (r = 0; r < 50; r++)
	{
		int k;
		tap(KEY_SPACE);
		for (k = 0; k < 8; k++)
			updated_picture(1.0 / 144, 0, LEFT_STICK_IN);
		tap(KEY_SPACE);
		for (k = 0; k < 50 + (int)r % 5; k++)
			updated_picture(1.0 / 144, 0, LEFT_STICK_IN);
	}
	check("tap", "50 times two taps 56 ms apart: 100 presses, the up between them seen too", hands.presses[0] == 100);
	memset(&hands, 0, sizeof(hands));
	for (r = 0; r < 20; r++)
	{
		int k;
		push_wheel(1);
		push_wheel(1);
		push_wheel(-1);
		push_wheel(1);
		for (k = 0; k < 80 + (int)r % 5; k++)
			updated_picture(1.0 / 144, 3, LEFT_STICK_IN);
	}
	check("tap", "the wheel's notches (two that count of four, there and back again) are a press each", hands.presses[0] == 40);
	memset(&hands, 0, sizeof(hands));
	{
		int k;
		push_key(KEY_SPACE, 1);
		for (k = 0; k < 144; k++)
			updated_picture(1.0 / 144, 0, LEFT_STICK_IN);
		push_key(KEY_SPACE, 0);
		for (k = 0; k < 30; k++)
			updated_picture(1.0 / 144, 0, LEFT_STICK_IN);
		check("tap", "a key held for a second is one press of a second", hands.presses[0] == 1 && hands.updates[0] >= 29 &&
			hands.updates[0] <= 32);
	}
	{
		/* no update comes: the tap ends all the same */
		int k, shown = 0;
		tap(KEY_SPACE);
		for (k = 0; k < 144; k++)
		{
			read_picture(1.0 / 144);
			shown += pad.analog[0] != 0;
		}
		check("tap", "in a game whose time goes on without an update a tap lasts a tenth of a second", shown >= 13 && shown <= 16);
		time_record[1] = 1;
		shown = 0;
		tap(KEY_SPACE);
		for (k = 0; k < 20; k++)
		{
			read_picture(1.0 / 144);
			shown += pad.analog[0] != 0;
		}
		check("tap", "in a pause, where the menus take each picture's read, it lasts one", shown == 1);
	}
}

/* answers and no frame, as while the game loads */
static void answers(double seconds)
{
	long long until = clock_now + (long long)(seconds * 1e9);
	while (clock_now < until)
	{
		pass(0.1);
		port_window_answer();
	}
}

static int title_says(const char *words)
{
	return strcmp(library.title, words) == 0;
}

#define LOADS "Halo 2 (native port): loading, please wait"

static void part_loads(void)
{
	unsigned long set;
	int i;
	present();
	answers(1.5);
	check("loads", "a second and a half without a frame is no load", !title_says(LOADS));
	answers(1);
	check("loads", "over two seconds: the title says that the game loads", title_says(LOADS));
	set = library.titles;
	for (i = 0; i < 5; i++)
	{
		answers(0.9);
		present();
	}
	check("loads", "a frame a second is still the load, with one title for all of it", title_says(LOADS) &&
		library.titles == set);
	present();
	present();
	check("loads", "with the game's pictures the title is the window's own again", title_says("Halo 2 (native port)"));
	level_time = time_record;
	time_record[0] = 1;
	updates_pass(1000);
	answers(5);
	check("loads", "in a level that is played a PC that draws slowly does not load", title_says("Halo 2 (native port)"));
	time_record[0] = 0;
	answers(5);
	check("loads", "and between two levels it does", title_says(LOADS));
	present();
	present();
	memset(time_record, 0, sizeof(time_record));
	time_record[0] = 1;
	updates_pass(2);
	answers(5);
	check("loads", "and in the first moments of a map, whose time runs already", title_says(LOADS));
	updates_pass(200);
	present();
	check("loads", "until it is played", title_says("Halo 2 (native port)"));
	time_record[0] = 0;
	answers(5);
	push_cross();
	present();
	check("loads", "the close is taken meanwhile", interrupts == 1);
}

static void dark_frame(void)
{
	int i;
	memset(frame, 0, sizeof(frame));
	for (i = 3; i < (int)sizeof(frame); i += 4)
		frame[i] = 255;
}

static void part_dark(void)
{
	unsigned long set;
	int i;
	frames(2);
	dark_frame();
	frames(30);
	check("loads", "black frames at the game's own pace are the game's own", library.titles == 0);
	frame[0] = 1;
	present();
	/* the menus' map after the loading screen, on a slow PC: its time runs,
	   and the picture stays black for some hundred updates */
	dark_frame();
	level_time = time_record;
	time_record[0] = 1;
	pass(1);
	present();
	pass(1);
	present();
	check("loads", "a second of black is no load", library.titles == 0);
	for (i = 0; i < 14; i++)
	{
		pass(1);
		updates_pass(9);
		present();
		if (i == 1)
			set = library.titles;
	}
	check("loads", "black at a frame a second is a slow PC's load, though the map's time runs",
		title_says(LOADS) && library.titles == set);
	frame[(24 * WIDTH + 11) * 4 + 1] = 1;
	present();
	present();
	check("loads", "until the game's picture comes, were it one pixel", title_says("Halo 2 (native port)"));
	dark_frame();
	updates_pass(1000);
	for (i = 0; i < 10; i++)
	{
		pass(1);
		updates_pass(9);
		present();
	}
	check("loads", "nor does a level load that is dark while it is played", title_says("Halo 2 (native port)"));
}

static void part_loads_rate(void)
{
	int i;
	setenv("HALO2_PORT_WINDOW_TITLE_RATE", "1", 1);
	present();
	for (i = 0; i < 90; i++)
		present();
	check("loads", "with the frame rate in the title: the rate", strstr(library.title, " frames a second") != NULL);
	answers(5);
	check("loads", "then the load, with no rate of 0.0 over it", title_says(LOADS));
	for (i = 0; i < 90; i++)
		present();
	check("loads", "then the rate of the new frames alone", strstr(library.title, ", 59.") || strstr(library.title, ", 60."));
}

static void part_loads_without(void)
{
	library.lacks = "SDL_SetWindowTitle";
	present();
	answers(30);
	check("loads", "a library that cannot set a title is asked once", said("no call to set the window's title") == 1 &&
		present() == 1);
}

/* a desktop on which the way back puts the window lower by its title bar */
static void part_place(void)
{
	int i, kept = 1, sizes = 1;
	library.x = 300;
	library.y = 200;
	library.back_y = 36;
	library.back_takes = 0.4;
	present();
	for (i = 0; i < 3; i++)
	{
		int width = library.width, height = library.height;
		full_screen_and_back();
		kept &= library.x == 300 && library.y == 200;
		sizes &= library.width == width && library.height == height;
	}
	check("place", "three times full screen and back, on a desktop that puts the window 36 pixels lower each time: it "
		"stays where the player put it", kept && sizes);
	library.placed = 0;
	library.back_y = 0;
	full_screen_and_back();
	check("place", "on a desktop that puts it back right, it is not moved", library.placed == 0 && library.y == 200);
	library.back_x = 500;
	full_screen_and_back();
	check("place", "a window put 500 pixels away, as where its display is gone, is left there",
		library.placed == 0 && library.x == 800);
}

static void part_place_without(void)
{
	library.lacks = "SDL_GetWindowPosition";
	library.back_y = 36;
	present();
	full_screen_and_back();
	check("place", "a library with no call for the place: full screen and back all the same",
		library.placed == 0 && library.y == 36);
}

/* full screen, a display unplugged or not, and back: how often the window
   was shown anew */
static int back_from_full(const char *driver, int before, int after)
{
	const int hidden = library.hidden, shown = library.shown;
	driver_name = driver;
	library.displays = before;
	present();
	push_key(KEY_F11, 1);
	push_key(KEY_F11, 0);
	frames(1);
	library.displays = after;
	push_key(KEY_F11, 1);
	push_key(KEY_F11, 0);
	frames(3);
	return library.hidden - hidden == library.shown - shown ? library.shown - shown : -1;
}

static void part_unplugged(void)
{
	check("unplugged", "Wayland, the window's display unplugged in full screen: on the way back the window is shown "
		"anew, once", back_from_full("wayland", 2, 1) == 1 && library.flags & FLAG_SHOWN);
	check("unplugged", "with both displays there it is left alone", back_from_full("wayland", 2, 2) == 0);
	check("unplugged", "and so on X11, which puts it back itself", back_from_full("x11", 2, 1) == 0);
}

static void part_unplugged_without(void)
{
	library.lacks = "SDL_ShowWindow";
	check("unplugged", "a library that cannot show a window: it is not hidden either",
		back_from_full("wayland", 2, 1) == 0 && library.hidden == 0);
}

/* what version 2.30.0 of the library does with a display that goes away and
   was not the last of its list */
static int display_goes(int pieces)
{
	uint32_t event[14] = {0x150u, 0, 0, 3};
	int i, whole = 1;
	if (event_watch)
		event_watch(NULL, event);
	for (i = 0; i < pieces; i++)
	{
		unsigned char *piece = malloc(64);
		memset(piece, 0x5A, 64);
		give_back(piece);
		whole &= piece[0] == 0x5A && piece[63] == 0x5A; /* read after it was given back */
		give_back(piece);
	}
	return whole;
}

static void *give_one_back(void *piece)
{
	give_back(piece);
	return NULL;
}

static void part_display_gone(void)
{
	unsigned long before;
	pthread_t other;
	int whole;
	present();
	before = library.given_back;
	whole = give_back != my_give_back && display_goes(5);
	check("display-gone", "the record of a display that went is still whole when the library reads it again, and is "
		"given back once at most", whole && library.given_back == before);
	pthread_create(&other, NULL, give_one_back, malloc(8));
	pthread_join(other, NULL);
	check("display-gone", "another thread's memory is free at once meanwhile", library.given_back == before + 1);
	present();
	give_back(malloc(8));
	check("display-gone", "from the next frame on all memory is", library.given_back == before + 2);
	whole = display_goes(300);
	check("display-gone", "of many pieces the last 256 are kept", whole && library.given_back == before + 2 + 49);
	present();
	check("display-gone", "the game draws on", present() == 1);
}

static void part_display_gone_without(void)
{
	library.lacks = "SDL_SetMemoryFunctions";
	present();
	check("display-gone", "a library that lets nobody have a say in its memory is left as it is",
		give_back == my_give_back);
}

/* a Wayland desktop holds the pointer only for a mouse that is there when
   the capture is made */
static void part_late_mouse(void)
{
	unsigned long taken, again;
	int i;
	present();
	frames(5);
	taken = library.taken;
	push_motion(3, 0);
	present();
	check("late-mouse", "the first motion after a while without one takes the captured mouse again, once",
		library.taken == taken + 1 && library.let_go >= 1);
	again = library.taken;
	for (i = 0; i < 200; i++)
	{
		push_motion(1, 0);
		present();
	}
	check("late-mouse", "a mouse that goes on moving is left alone", library.taken == again);
	push_focus(0);
	present();
	frames(3);
	taken = library.taken;
	push_motion(3, 0);
	present();
	check("late-mouse", "a motion without the focus takes nothing", library.taken == taken);
}

/* the mouse taken again fails once (the third use of the call:
   the opening's capture, then this one's letting go and taking) */
static void part_capture_fails_once(void)
{
	library.fails = "SDL_SetRelativeMouseMode";
	library.fails_after = 2;
	library.fails_for = 1;
	present();
	check("late-mouse", "the window opens with the mouse captured", library.captured);
	frames(5);
	push_motion(3, 0);
	present();
	push_motion(3, 0);
	present();
	push_button(1, 1);
	push_button(1, 0);
	present();
	frames(5);
	push_motion(3, 0);
	present();
	check("late-mouse", "the mouse could not be taken again after a rest, once: a motion or a click after that takes it",
		library.captured);
}

/* a player who puts the window away and leaves */
static void part_minimised_rest(void)
{
	present();
	frames(1);
	check("rest", "the window open: the display is kept from its screen saver", !library.saver);
	push_focus(0);
	push_window(7);
	present();
	check("rest", "minimised: the display may go to its rest", library.saver);
	push_window(9);
	push_focus(1);
	present();
	check("rest", "shown again: kept from it again", !library.saver);
}
static void part_minimised_rest_asked(void)
{
	library.saver = 1; /* SDL_VIDEO_ALLOW_SCREENSAVER=1 */
	present();
	push_window(7);
	present();
	push_window(9);
	present();
	check("rest", "a player who lets the screen saver come keeps it", library.saver);
}

/* the game's frames of another size from while the window has
   no inside on (Windows gives a minimised one none) */
static void part_size_while_minimised(void)
{
	static unsigned char large[2 * WIDTH * 2 * HEIGHT * 4];
	int width, height, i;
	port_window_present(large, 2 * WIDTH, 2 * HEIGHT, 2 * WIDTH * 4, PORT_WINDOW_FORMAT_LINEAR_A);
	width = library.width;
	height = library.height;
	library.width = library.height = 0;
	for (i = 0; i < 3; i++)
		present();
	if (!library.width)
	{
		library.width = width;
		library.height = height;
	}
	for (i = 0; i < 3; i++)
		present();
	check("size", "the game's frames changed their size while the window was minimised: shown again, the window follows "
		"them", library.width == width / 2 && library.height == height / 2);
}

/* the click that brings the player back to the window */
static void part_return_click(void)
{
	present();
	push_focus(1);
	push_focus(0);
	push_focus(1);
	library.events[(library.last - 1) % 64][1] = 60000;
	push_button(1, 1);
	library.events[(library.last - 1) % 64][1] = 60002;
	present();
	read_pad();
	check("return-click", "a press with the window's first focus is the player's own, though the library made the window twice", pad.analog[7] == 255);
	push_button(1, 0);
	present();
	push_focus(0);
	present();
	push_focus(1);
	library.events[(library.last - 1) % 64][1] = 70000;
	push_button(1, 1);
	library.events[(library.last - 1) % 64][1] = 70004;
	present();
	read_pad();
	check("return-click", "the click that brings the player back to the window fires no shot", nothing_held());
	push_button(1, 0);
	library.events[(library.last - 1) % 64][1] = 70090;
	push_button(1, 1);
	library.events[(library.last - 1) % 64][1] = 70300;
	present();
	read_pad();
	check("return-click", "the next one does", pad.analog[7] == 255);
}

/* the desktop's own window system, asked for first */
static void wayland(const char *name, const char *value, const char *none, const char *want, const char *what)
{
	setenv("WAYLAND_DISPLAY", "wayland-0", 1);
	unsetenv("SDL_VIDEODRIVER");
	unsetenv("HALO2_PORT_WINDOW_DRIVER");
	if (name)
		setenv(name, value, 1);
	library.no_driver = none;
	check("wayland", what, present() && strcmp(library.drivers, want) == 0);
}
static void part_wayland(void)
{
	wayland(NULL, NULL, NULL, "[wayland]", "on a Wayland desktop the library opens the window by Wayland");
}
static void part_wayland_not_there(void)
{
	wayland(NULL, NULL, "wayland", "[wayland][]", "where that does not start, by the library's own choice");
}
static void part_wayland_other(void)
{
	wayland("SDL_VIDEODRIVER", "x11", NULL, "[]", "the player's own SDL_VIDEODRIVER is left to the library");
}
static void part_wayland_driver(void)
{
	wayland("HALO2_PORT_WINDOW_DRIVER", "x11", NULL, "[x11]", "and so is HALO2_PORT_WINDOW_DRIVER");
}
static void part_no_wayland(void)
{
	unsetenv("WAYLAND_DISPLAY");
	unsetenv("SDL_VIDEODRIVER");
	check("wayland", "on another desktop nothing is asked for", present() && strcmp(library.drivers, "[]") == 0);
}

/* a window nobody can see, and none at all: the runtime's call for the
   player is told (in the runtime it ends a player's program) */
static char told[300];
static int times_told;
void PORT_HOST_CALL port_host_player_no_window(const char *why)
{
	snprintf(told, sizeof(told), "%s", why);
	times_told++;
}

static void unseen(const char *driver, const char *setting, int want, const char *what)
{
	unsetenv("WAYLAND_DISPLAY");
	unsetenv("SDL_VIDEODRIVER");
	unsetenv("SDL_VIDEO_DRIVER");
	unsetenv("HALO2_PORT_WINDOW_DRIVER");
	if (setting)
		setenv(setting, driver, 1);
	driver_name = driver;
	/* a script reads the state from a file: a window nobody sees is none there too */
	{
		char name[] = "/tmp/port-window-state-XXXXXX", state[400] = "";
		int shown, file = mkstemp(name);
		ssize_t got;
		setenv("HALO2_PORT_WINDOW_STATE_FILE", name, 1);
		shown = present();
		got = read(file, state, sizeof(state) - 1);
		close(file);
		unlink(name);
		unsetenv("HALO2_PORT_WINDOW_STATE_FILE");
		check("unseen", what, shown && times_told == want && (!want || (strstr(told, "no display: ") == told &&
			strstr(told, driver))) && got > 0 && strstr(state, want ? "none: no display: " : "open: ") == state);
	}
}
static void part_unseen(void)
{
	unseen("offscreen", NULL, 1, "with no display the library takes a driver that shows nothing: the player is told");
}
static void part_unseen_asked(void)
{
	unseen("offscreen", "SDL_VIDEODRIVER", 0, "one that a setting asks for is a window like any other");
}
static void part_unseen_asked_here(void)
{
	unseen("dummy", "HALO2_PORT_WINDOW_DRIVER", 0, "by the port's own setting too");
}
static void part_unseen_not(void)
{
	unseen("x11", NULL, 0, "and so is one on a display");
}
static void part_unseen_none(void)
{
	library.loader_says = "libSDL2-2.0.so.0: cannot open shared object file: No such file or directory";
	present();
	check("unseen", "no window at all: the player is told the reason", times_told == 1 &&
		strcmp(told, "the window library libSDL2-2.0.so.0 is not there") == 0);
}

/* ---- the mouse and the focus ---- */

static void part_focus(void)
{
	struct port_window_status status;
	present();
	port_window_read_status(&status);
	check("focus", "the window opens with the focus", status.state == PORT_WINDOW_OPEN && status.focused);
	push_motion(40, 0);
	present();
	read_pad();
	check("focus", "with the focus the mouse's motion turns the right stick", pad.right_x > 0);
	push_wheel(1);
	push_button(1, 1);
	read_pad();
	check("focus", "and a notch of the wheel and the left button are held (Y and the right trigger)",
		pad.analog[3] == 255 && pad.analog[7] == 255);
	push_button(1, 0);
	push_focus(0);
	present();
	read_pad();
	read_pad();
	read_pad();
	present();
	check("focus", "the focus lost: nothing held", nothing_held());
	push_motion(40, 25);
	present();
	read_pad();
	check("focus", "without the focus the motion of a pointer that crosses the window turns nothing", nothing_held());
	push_wheel(1);
	read_pad();
	check("focus", "nor does the wheel press anything", nothing_held());
	push_button(1, 1);
	push_button(3, 1);
	read_pad();
	check("focus", "nor a button pressed there", nothing_held());
	push_focus(1);
	present();
	read_pad();
	check("focus", "the focus back: none of it was kept", nothing_held());
	push_button(3, 0);
	push_button(1, 0);
	push_button(1, 1);
	push_motion(-40, 0);
	present();
	read_pad();
	check("focus", "and the mouse counts again", pad.right_x < 0 && pad.analog[7] == 255);
}

/* a file for a part, gone once it is read (the window reads it at its
   opening) */
static const char *file_of(const char *text)
{
	static char name[64];
	int file;
	snprintf(name, sizeof(name), "/tmp/window-test-file-XXXXXX");
	file = mkstemp(name);
	if (file < 0 || write(file, text, strlen(text)) != (ssize_t)strlen(text))
		check("run", "a file for the part is written", 0);
	close(file);
	return name;
}

/* the gamepads, which no window takes for itself: the runtime is told when
   the player is away */
static void part_pads(void)
{
	present();
	check("pads", "in front: every gamepad is the game's", pads_away == 0);
	push_focus(0);
	present();
	check("pads", "another program in front: the player is away from every gamepad but the window's own port, whose keys "
		"are let go", pads_away == 14 && nothing_held());
	push_focus(1);
	present();
	check("pads", "in front again: they are the game's again", pads_away == 0);
	port_window_end();
	check("pads", "closed: none is, until the run has ended", pads_away == 14);
}

static void part_pads_beside(void)
{
	setenv("HALO2_PORT_WINDOW_PLAYER", "first", 1);
	present();
	push_focus(0);
	present();
	check("pads", "the keyboard beside the first gamepad: the player is away from that one too", pads_away == 15);
}

static void part_pads_fourth(void)
{
	int before;
	present();
	pad_joined = 1;
	before = said("the keyboard are one player's");
	present();
	check("pads", "a fourth gamepad comes into the keyboard's port: said once, and the keyboard's state goes beside it",
		before == 0 && said("the keyboard are one player's") == 1);
	before = lent;
	present();
	push_focus(0);
	present();
	check("pads", "from then on the player is away from that gamepad too", pads_away == 15 && lent == before);
}

static void part_pads_no_focus(void)
{
	library.no_focus = 1;
	present();
	push_focus(0);
	present();
	check("pads", "where no window ever got the focus, as on a desktop with no keyboard, the gamepads play", pads_away == 0);
	push_focus(1);
	present();
	push_focus(0);
	present();
	check("pads", "and from its first focus on it counts", pads_away == 14);
}

static void part_script(void)
{
	const char *name = file_of("0.1 mouse 600 0\n0.3 mouse 0 0\n0.5 down mouseleft\n0.6 up mouseleft\n0.8 wheel up\n");
	int i, turned = 0, pressed = 0, notch = 0;
	setenv("HALO2_PORT_WINDOW_KEY_SCRIPT", name, 1);
	library.no_focus = 1;
	for (i = 0; i < 90; i++)
	{
		present();
		read_pad();
		turned += pad.right_x > 0;
		pressed += pad.analog[7] == 255;
		notch += pad.analog[3] == 255;
	}
	unlink(name);
	check("focus", "a scripted mouse still turns, presses and gives a notch in a window without the focus",
		turned >= 8 && pressed >= 4 && notch >= 1);
}

/* ---- a script that is followed, and the close ---- */

static void add_line(const char *name, const char *text)
{
	FILE *file = fopen(name, "ab");
	if (file)
	{
		fputs(text, file);
		fclose(file);
	}
}

/* frames and reads for so many seconds; how many reads had A held */
static int play_on(double seconds)
{
	int i, held = 0;
	for (i = 0; i < seconds * 60; i++)
	{
		present();
		read_pad();
		held += pad.analog[0] == 255;
	}
	return held;
}

static void part_follow(void)
{
	const char *name = file_of("+0 tap space\n+0 ta");
	char lines[2200 * 13 + 1];
	int i;
	struct port_window_status status;
	setenv("HALO2_PORT_WINDOW_KEY_SCRIPT", name, 1);
	setenv("HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW", "1", 1);
	check("follow", "a followed script's first step is made", play_on(1) == 1);
	check("follow", "a line without its end is left until it is whole", play_on(1) == 0 && !said("line 2 left out"));
	add_line(name, "p space\n");
	check("follow", "and then made", play_on(1) == 1);
	play_on(3600);
	add_line(name, "+0 press space 3r\n+0 jump\n+6r tap enter\n");
	check("follow", "lines written an hour later are made at once, one that cannot be read said by its number",
		play_on(1) == 4 && said("line 4 left out") == 1);
	/* more steps than there are places */
	for (i = 0; i < 2200; i++)
		strcpy(lines + i * 13, "+0 tap space\n");
	for (i = 0; i < 2200; i += 200)
	{
		char end = lines[(i + 200) * 13];
		lines[(i + 200) * 13] = 0;
		add_line(name, lines + i * 13);
		lines[(i + 200) * 13] = end;
		play_on(15);
	}
	port_window_read_status(&status);
	check("follow", "a script followed for an evening has no last place", status.key_script_steps == 2204 &&
		status.key_script_made == 2204 && status.key_script_refused == 1);
	add_line(name, "+0 close\n+0 tap space\n");
	check("follow", "its close is the window's", play_on(1) == 0 && interrupts == 1);
	unlink(name);
}

/* the game's own words, which the window's part reads and sets: what is
   played (1 a campaign level, 2 a split screen game, 3 the menus) and the
   main loop's request to leave it */
static unsigned char options[0x200];
unsigned char *volatile test_options __asm__("?g_current_game_options@@3PAUs_game_options_view@@A") = options;
unsigned char test_requests[0x54] __asm__("?main_globals@@3Us_main_globals@@A");
#define QUIT test_requests[0x49]

static void play(int state)
{
	memcpy(options + 8, &state, sizeof(state));
}

/* the title bar's cross, as the library tells it: the window's, and at once
   the program's */
static void part_close_level(void)
{
	struct port_window_status status;
	setenv("HALO2_PORT_WINDOW_TITLE_RATE", "1", 1);
	play(1);
	play_on(2);
	push_cross();
	present();
	port_window_read_status(&status);
	check("close", "the cross in a campaign level: the window stays, and the game is asked to leave the level, which "
		"saves it", QUIT == 1 && !interrupts && status.state == PORT_WINDOW_OPEN);
	play_on(3);
	check("close", "the title says what is going on, not the frame rate", strstr(library.title, "saving your campaign") != NULL);
	play(3);
	play_on(4);
	check("close", "the menus stand while the save is written", !interrupts);
	play_on(4);
	port_window_read_status(&status);
	check("close", "then the program ends, once", interrupts == 1 && status.state == PORT_WINDOW_CLOSED);
}

static void part_close_twice(void)
{
	play(1);
	play_on(1);
	push_cross();
	play_on(1);
	check("close", "the cross in a campaign level waits", !interrupts);
	push_cross();
	play_on(0.1);
	check("close", "pressed again it ends the program at once", interrupts == 1);
}

static void part_close_elsewhere(void)
{
	/* the menus, a split screen game, and the time before any of them; each
	   in a program of its own would say no more: a close happens once */
	play(3);
	play_on(1);
	push_cross();
	present();
	check("close", "in the menus the cross ends the program at that frame", interrupts == 1 && !QUIT);
}

static void part_close_shared(void)
{
	play(2);
	play_on(1);
	push_cross();
	present();
	check("close", "in a split screen game too: there is nothing to save", interrupts == 1 && !QUIT);
}

/* a level being loaded: no frame for seconds, only the answers the game's
   long waits give */
static void part_close_loading(void)
{
	play(3);
	play_on(1);
	push_cross();
	pass(0.1);
	check("close", "in a loading screen that shows no new frame the cross is taken by the answer within it",
		port_window_answer() == 1 && interrupts == 1);
}

static void part_close_opening(void)
{
	/* (the window's first frame is the title's: the cross in its first moment) */
	present();
	push_cross();
	present();
	check("close", "at the first frames the cross ends the program", interrupts == 1);
}

/* ---- a PC that sleeps ---- */

static void part_sleep(void)
{
	struct port_window_status before, after;
	const char *name = file_of("0.5 down w\n0.6 mouse 600 0\n");
	int i, turned = 0;
	setenv("HALO2_PORT_WINDOW_TITLE_RATE", "1", 1);
	setenv("HALO2_PORT_WINDOW_KEY_SCRIPT", name, 1);
	play(1);
	play_on(3);
	port_window_read_status(&before);
	pass(8 * 3600.0); /* (the clock of Windows goes on while the PC sleeps) */
	present();
	read_pad();
	port_window_read_status(&after);
	check("sleep", "after a night's sleep the window is open and nothing ends the game", after.state == PORT_WINDOW_OPEN &&
		!interrupts && !QUIT);
	check("sleep", "a key held before it is held after it", pad.left_y == 32767);
	for (i = 0; i < 30; i++)
	{
		present();
		read_pad();
		turned += pad.right_x > 9000 && pad.right_x < 32767;
	}
	check("sleep", "the mouse turns at its speed again, not at a night's motion at once", turned >= 28);
	play_on(2);
	port_window_read_status(&after);
	check("sleep", "the title gives the rate of the frames since, not of the night's",
		strstr(library.title, ", 0.0 frames") == NULL && after.title_updates > before.title_updates);
	push_cross();
	present();
	pass(8 * 3600.0);
	play_on(3);
	check("sleep", "asleep while a closed level is left: it goes on being left", !interrupts && QUIT == 1);
	play(3);
	play_on(1);
	pass(8 * 3600.0);
	play_on(3);
	check("sleep", "and asleep while its save is written: that is waited for", !interrupts);
	play_on(4);
	check("sleep", "before the end", interrupts == 1);
	unlink(name);
}

/* ---- the map ---- */

static int key_gives_a(unsigned key)
{
	int held;
	push_key(key, 1);
	read_pad();
	held = pad.analog[0] == 255;
	push_key(key, 0);
	read_pad();
	return held;
}

static void part_map_mark(void)
{
	const char *name = file_of("\xef\xbb\xbfkeyboard,Mine,a:k,platform:Linux,\n");
	setenv("HALO2_PORT_WINDOW_MAP_FILE", name, 1);
	present();
	unlink(name);
	check("map", "a map file saved with the mark some editors put first (UTF-8's) is read: K is A",
		key_gives_a(KEY_K) && !key_gives_a(KEY_SPACE));
	check("map", "and nothing is said against it", said("map: ") == 0);
}

static void part_map_none(void)
{
	const char *name = file_of("# my keys\nkeybord,Mine,a:k,\n");
	setenv("HALO2_PORT_WINDOW_MAP_FILE", name, 1);
	present();
	unlink(name);
	check("map", "a map file with no keyboard line: one line says so", said("has no keyboard line") == 1 &&
		said("map: the file /tmp/") == 1);
	check("map", "and the default map stands (space is A)", key_gives_a(KEY_SPACE));
}

static void part_map_lines_none(void)
{
	setenv("HALO2_PORT_WINDOW_MAP", "keybord,Mine,a:k,", 1);
	present();
	check("map", "the setting's own lines with no keyboard line: one line says so",
		said("map: HALO2_PORT_WINDOW_MAP has no keyboard line") == 1);
	check("map", "and the default map stands (space is A)", key_gives_a(KEY_SPACE));
}

/* ---- the lines, and hours of play ---- */

static void part_notes(void)
{
	static char texts[40][24];
	int i;
	for (i = 0; i < 40; i++)
	{
		snprintf(texts[i], sizeof(texts[i]), "word %02d is unknown", i);
		port_window_note(texts[i]);
	}
	for (i = 0; i < 100; i++)
		port_window_note("said for each frame");
	check("notes", "40 different lines are all said", said("is unknown") == 40);
	check("notes", "and a line said for each of 100 frames after them is said once", said("said for each frame") == 1);
}

static void part_hours(void)
{
	struct port_window_status status;
	unsigned expected, before;
	library.no_renderer = 1;
	present();
	port_window_read_status(&status);
	before = (unsigned)status.show_microseconds;
	library.show_takes = 2000;
	present();
	port_window_read_status(&status);
	check("hours", "2000 seconds of showing are counted in microseconds",
		(unsigned)status.show_microseconds - before - 2000000000u < 1000u);
	present();
	present();
	library.show_takes = 1;
	port_window_read_status(&status);
	expected = (unsigned)(6000000000ull & 0xffffffffu);
	check("hours", "6000 seconds go round 2 to the 32nd as whole numbers do, and do not stand still at one number",
		(unsigned)status.show_microseconds - before - expected < 1000u);
	before = (unsigned)status.show_microseconds;
	present();
	port_window_read_status(&status);
	check("hours", "so a second more is a second more", (unsigned)status.show_microseconds - before - 1000000u < 1000u);
}

/* ---- the picture ---- */

static int shown_of(int frames)
{
	unsigned long before = library.handed;
	while (frames-- > 0)
		present();
	return (int)(library.handed - before);
}

static void part_no_size(void)
{
	library.fails = "SDL_GetRendererOutputSize";
	check("picture", "a renderer that never tells its size: the window's surface shows every frame",
		shown_of(30) == 30 && port_window_library_renderer() == NULL);
	check("picture", "and one line says so", said("could not tell the window's size") == 1);
}

static void part_no_size_later(void)
{
	library.fails = "SDL_GetRendererOutputSize";
	library.fails_after = 20;
	check("picture", "a renderer that stops telling its size is given up after some seconds, and the surface shows "
		"every frame then", shown_of(20) == 20 && shown_of(60) == 0 && shown_of(300) > 100 && shown_of(30) == 30 &&
		said("could not tell the window's size") == 1);
}

static void part_no_surface(void)
{
	library.no_renderer = 1;
	library.fails = "SDL_UpdateWindowSurface";
	library.fails_after = 5;
	library.fails_for = 300;
	check("picture", "a surface that takes no frame for half a second: nothing said yet",
		shown_of(5) == 5 && shown_of(30) == 0 && said("has taken no frame") == 0);
	check("picture", "for five seconds: one line says that the window shows none, and why",
		shown_of(270) == 0 && said("has taken no frame for a second (the made-up library's reason)") == 1);
	check("picture", "and it shows again when it can", shown_of(30) == 30 && said("has taken no frame") == 1);
}

static void part_sharp_half(void)
{
	struct place whole;
	setenv("HALO2_PORT_WINDOW_FILTER", "sharp", 1);
	setenv("HALO2_PORT_WINDOW_SCALE", "1", 1);
	/* one copy in the first frame, at the frame's own size, then two a
	   frame, the pass's and the picture's: the 42nd is a pass's */
	library.fails = "SDL_RenderCopy";
	library.fails_after = 41;
	library.fails_for = 1;
	present();
	library.width = 160; /* the player's size: 2.5 times the frame */
	library.height = 120;
	push_window(6);
	shown_of(10);
	whole = library.drawn;
	check("picture", "the sharp filter draws the frame over the window's 160 x 120", whole.width == 160 &&
		whole.height == 120);
	while (library.uses <= 41)
		present();
	memset(&library.drawn, 0, sizeof(library.drawn));
	present();
	check("picture", "its first pass failed once, half way: the next frame is drawn at its place in the window",
		memcmp(&library.drawn, &whole, sizeof(whole)) == 0 && !library.target);
	check("picture", "and every frame after it reaches the display", shown_of(30) == 30);
}

/* ---- the library's file ---- */

static void part_needs_another(void)
{
	struct port_window_status status;
	library.loader_says = "libmade-up-codec.so.4: cannot open shared object file: No such file or directory";
	present();
	port_window_read_status(&status);
	check("loading", "a library whose own needed library is missing: the line names that one, and not that the "
		"window library is not there", status.state == PORT_WINDOW_FAILED && said("no window (") == 1 &&
		said("libmade-up-codec.so.4") == 1 && said("is not there)") == 0);
}

static void part_wrong_kind(void)
{
	library.loader_says = "libSDL2-2.0.so.0: wrong ELF class: ELFCLASS64";
	present();
	check("loading", "a library of another kind of program: the line gives the loader's reason",
		said("no window (the window library cannot be loaded (") == 1 && said("wrong ELF class") == 1);
}

static void part_missing(void)
{
	library.loader_says = "libSDL2-2.0.so.0: cannot open shared object file: No such file or directory";
	present();
	check("loading", "no library at all: the line says it is not there",
		said("no window (the window library libSDL2-2.0.so.0 is not there)") == 1);
}

static void part_system(void)
{
	setenv("HALO2_PORT_WINDOW_LIBRARY", "system", 1);
	present();
	check("loading", "the setting for Windows's own calls on this host: the line says it is for Windows",
		said("no window (HALO2_PORT_WINDOW_LIBRARY=system is for Windows alone)") == 1);
}

/* ---- every call of the library missing, or failing ---- */

static int every_call, every_way, every_surface;
static const char *const every_ways[] = {"missing", "failing from the start", "failing from its 12th use",
	"failing 40 times from its 12th use"};
enum
{
	EVERY_NO_WINDOW = 1, EVERY_SILENT = 2, EVERY_KEY = 4, EVERY_CLOSE = 8
};

static int every_run(void)
{
	const int needed = calls[every_call].needed, no_events = strcmp(calls[every_call].name, "SDL_PollEvent") == 0;
	struct port_window_status status;
	int wrong = 0, late;
	if (every_way == 0)
		library.lacks = calls[every_call].name;
	else
	{
		library.fails = calls[every_call].name;
		library.fails_after = every_way == 1 ? 0 : 12;
		library.fails_for = every_way == 3 ? 40 : -1;
	}
	if (every_surface)
		setenv("HALO2_PORT_WINDOW_RENDERER", "surface", 1);
	else
		setenv("HALO2_PORT_WINDOW_FILTER", "sharp", 1);
	setenv("HALO2_PORT_WINDOW_SCALE", "1", 1);
	present();
	library.width = 160;
	library.height = 120;
	push_window(6);
	shown_of(400);
	late = shown_of(30);
	port_window_read_status(&status);
	if (status.state != PORT_WINDOW_OPEN)
		return (every_way == 0 && needed == 1) || every_way == 1 ?
			(said("no window (") == 1 && said("no reason given") == 0 ? 0 : EVERY_NO_WINDOW) : EVERY_NO_WINDOW;
	if (every_way == 0 && needed == 1)
		return EVERY_NO_WINDOW;
	/* the picture stays away: a line must have said so (the renderer's
	   hand-over gives no answer, so its failure cannot be known) */
	if (late != 30 && said("shows none until it does") == 0 && strcmp(calls[every_call].name, "SDL_RenderPresent") != 0)
		wrong |= EVERY_SILENT;
	push_key(KEY_D, 1);
	read_pad();
	if (pad.left_x != 32767 && !(no_events && every_way))
		wrong |= EVERY_KEY;
	push_window(14);
	present();
	port_window_read_status(&status);
	if ((status.state != PORT_WINDOW_CLOSED || interrupts != 1) && !(no_events && every_way))
		wrong |= EVERY_CLOSE;
	return wrong;
}

static void part_every(void)
{
	_exit(every_run());
}

static void every(void)
{
	char list[1200] = "";
	int runs = 0, wrong_runs = 0;
	for (every_surface = 0; every_surface < 2; every_surface++)
		for (every_way = 0; every_way < 4; every_way++)
			for (every_call = 0; every_call < (int)CALLS; every_call++)
			{
				int status = 0;
				pid_t child = fork();
				if (child == 0)
				{
					char name[] = "/tmp/window-test-XXXXXX";
					said_file = mkstemp(name);
					unlink(name);
					dup2(said_file, 2);
					setenv("HALO2_PORT_WINDOW", "1", 1);
					part_every();
				}
				runs++;
				if (child > 0)
					waitpid(child, &status, 0);
				if (child < 0 || !WIFEXITED(status) || WEXITSTATUS(status))
				{
					size_t at = strlen(list);
					int how = child < 0 || !WIFEXITED(status) ? 128 : WEXITSTATUS(status);
					wrong_runs++;
					snprintf(list + at, sizeof(list) - at, "; %s %s (%s)%s%s%s%s%s", calls[every_call].name,
						every_ways[every_way], every_surface ? "surface" : "renderer", how & 128 ? ", died" : "",
						how < 128 && how & EVERY_NO_WINDOW ? ", window or reason wrong" : "",
						how < 128 && how & EVERY_SILENT ? ", no picture and nothing said" : "",
						how < 128 && how & EVERY_KEY ? ", key lost" : "",
						how < 128 && how & EVERY_CLOSE ? ", close lost" : "");
				}
			}
	{
		char line[1600];
		snprintf(line, sizeof(line), "each of the library's %u calls missing or failing, drawn by the renderer and by "
			"the surface (%d runs): the program lives, a window that does not open gives its reason, a picture that "
			"stays away is said, a key arrives and the close ends the run (%d wrong%s)", (unsigned)CALLS, runs,
			wrong_runs, list);
		check("every-call", line, runs == (int)CALLS * 8 && wrong_runs == 0);
	}
}

/* ---- three threads ---- */

static int stop;

static void *reader(void *unused)
{
	while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE))
	{
		read_pad();
		usleep(50);
	}
	return NULL;
}

static void *asker(void *unused)
{
	struct port_window_status status;
	while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE))
	{
		port_window_answer();
		port_window_read_status(&status);
		port_window_wanted();
		usleep(30);
	}
	return NULL;
}

static int threads(void)
{
	struct port_window_status status;
	pthread_t first, second;
	unsigned seed = 1;
	int i, k;
	setenv("HALO2_PORT_WINDOW", "1", 1);
	setenv("HALO2_PORT_WINDOW_TITLE_RATE", "1", 1);
	slow_window = 1;
	pthread_create(&first, NULL, reader, NULL);
	pthread_create(&second, NULL, asker, NULL);
	usleep(20000);
	for (i = 0; i < 1500; i++)
	{
		present();
		usleep(200);
		for (k = 0; k < 6; k++)
			switch (rand_r(&seed) % 6)
			{
			case 0:
				push_key(rand_r(&seed) % 600, rand_r(&seed) & 1);
				break;
			case 1:
				push_motion((int)(rand_r(&seed) % 100) - 50, (int)(rand_r(&seed) % 100) - 50);
				break;
			case 2:
				push_button((int)(rand_r(&seed) % 10), rand_r(&seed) & 1);
				break;
			case 3:
				push_wheel((int)(rand_r(&seed) % 9) - 4);
				break;
			case 4:
				push_focus(rand_r(&seed) & 1);
				break;
			default:
				push_window((int)(rand_r(&seed) % 14));
				break;
			}
	}
	__atomic_store_n(&stop, 1, __ATOMIC_RELEASE);
	pthread_join(first, NULL);
	pthread_join(second, NULL);
	port_window_read_status(&status);
	check("threads", "1500 frames drawn while another thread reads the gamepad and a third asks for answers and the "
		"status", status.frames + status.undrawn == 1500 && status.reads > 500);
	printf("done %d\n", failures);
	return failures != 0;
}

int main(int argc, char **argv)
{
	static void (*const parts[])(void) = {part_focus, part_pads, part_pads_beside, part_pads_fourth,
		part_pads_no_focus, part_script, part_map_mark, part_map_none, part_map_lines_none,
		part_notes, part_hours, part_no_size, part_no_size_later, part_no_surface, part_sharp_half, part_needs_another,
		part_wrong_kind, part_missing, part_system,
		part_tap, part_loads, part_dark, part_loads_rate, part_loads_without,
		part_place, part_place_without, part_unplugged, part_unplugged_without,
		part_display_gone, part_display_gone_without,
		part_late_mouse, part_capture_fails_once, part_minimised_rest, part_minimised_rest_asked, part_size_while_minimised,
		part_return_click,
		part_follow, part_close_level, part_close_twice, part_close_elsewhere, part_close_shared, part_close_loading,
		part_close_opening, part_sleep,
		part_unseen, part_unseen_asked, part_unseen_asked_here, part_unseen_not, part_unseen_none,
		part_wayland, part_wayland_not_there, part_wayland_other, part_wayland_driver, part_no_wayland};
	unsigned i;
	if (argc > 1 && strcmp(argv[1], "threads") == 0)
		return threads();
	for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
		run_part(parts[i]);
	every();
	printf("done %d\n", failures);
	return failures != 0;
}
