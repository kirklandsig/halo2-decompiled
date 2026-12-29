/* port/window/window_test_library_made_up.h simulates SDL 2 for
   window_test_library.c. It supplies one window, an event queue, a
   renderer and a window surface.

   Start with library for what a test can set and observe. Find an SDL
   name in calls[] to see its implementation and failure result.
   __wrap_dlsym() can hide a call or substitute failing_call(), which
   makes the call fail for the range of uses the test selects. */

#define FLAG_FULL 0x1u
#define FLAG_SHOWN 0x4u
#define FLAG_HIDDEN 0x8u
#define FLAG_FOCUS 0x200u
#define FLAG_OWN_PIXELS 0x2000u
#define XRGB32 0x16161804u
#define THE_LIBRARY ((void *)(uintptr_t)0x10)
#define THE_WINDOW ((void *)(uintptr_t)0x20)
#define THE_RENDERER ((void *)(uintptr_t)0x30)
#define A_TEXTURE 0x40u /* and the ones after it */

enum { DISPLAY_WIDTH = 1024, DISPLAY_HEIGHT = 768 };
enum { MODE_REFRESH_RATE = 3 }; /* word offset in an SDL display mode */
enum { EVENT_CAPACITY = 64, EVENT_WORDS = 14, TEXTURE_CAPACITY = 256 };

/* SDL 2 event kinds and the subtypes of window and display events. */
enum
{
	QUIT_EVENT = 0x100, DISPLAY_EVENT = 0x150, WINDOW_EVENT = 0x200,
	KEY_DOWN = 0x300, KEY_UP = 0x301, MOUSE_MOTION = 0x400,
	BUTTON_DOWN = 0x401, BUTTON_UP = 0x402, MOUSE_WHEEL = 0x403,
	TARGETS_LOST = 0x2000, DEVICE_LOST = 0x2001
};
enum
{
	EXPOSED = 3, RESIZED = 5, SIZE_CHANGED = 6, MINIMISED = 7, RESTORED = 9,
	FOCUS_GAINED = 12, FOCUS_TAKEN_AWAY = 13, WINDOW_CLOSE = 14
};
enum { DISPLAY_DISCONNECTED = 3 };

/* Word offsets in SDL's event record. The fields after the time depend on the kind. */
enum
{
	EVENT_KIND = 0, EVENT_TIME = 1, EVENT_SUBTYPE = 3, WINDOW_WIDTH = 4, WINDOW_HEIGHT = 5,
	KEY_POSITION = 4, MOUSE_BUTTON = 4, MOTION_X = 7, MOTION_Y = 8, WHEEL_Y = 5
};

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
	const char *lacks, *fails; /* names of the missing call and the failing call */
	long fails_after, fails_for; /* calls to pass through before failing, then failures (-1 for all remaining calls) */
	const char *loader_says; /* the library cannot be loaded: the loader's words */
	const char *error;       /* the library's reason for a failure; NULL: a short one */
	int no_focus, no_renderer;
	double show_takes; /* the seconds the display takes for a frame */
	/* The state. Checks set these fields of it too: flags, width, height, density,
	   opengl_driver, software, misses_size, no_opengl, x, y, back_x, back_y,
	   back_takes, mouse_x, patch, displays, saver, failing_driver and rate.
	   They also reset some of the counts. */
	uint32_t events[EVENT_CAPACITY][EVENT_WORDS], flags;
	unsigned first, next_event;
	int width, height, textures;
	int density; /* a scaled display's: its own pixels for each of the window's units, each way */
	const char *opengl_driver; /* the name glGetString(GL_RENDERER) returns, or NULL without OpenGL */
	int software;          /* the only renderer draws on the processor */
	int misses_size;       /* the renderer keeps giving the window's size from when it was made (kept_width, kept_height) */
	int kept_width, kept_height;
	int no_opengl; /* OpenGL cannot be loaded */
	int opengl;    /* how many times it is loaded and not let go again */
	int made;              /* how many windows were */
	struct { int width, height; } texture[TEXTURE_CAPACITY];
	unsigned target;    /* the texture drawn into, 0: the window */
	struct place drawn; /* the last copy into the window */
	unsigned long handed; /* frames the display got */
	/* On leaving full screen, the first my_get_size after the delay
	   restores the old size and adds back_x and back_y to the position. */
	int x, y, back_x, back_y, old_width, old_height, placed; /* placed counts calls to my_set_place */
	double back_takes; /* delay in seconds */
	long long back_at; /* time to restore the size, in nanoseconds on the test clock */
	unsigned long let_go, taken; /* mouse releases and captures */
	int captured;       /* whether the window holds the mouse */
	int mouse_x;        /* the pointer's place across */
	int put_x, put_y;   /* where in the window the pointer was last put */
	int held_changes, loose_changes; /* changes to full screen and back, with the mouse held and without */
	int patch;          /* the third number of the library's version: 0 gives 2.30.0, any other 2.32.patch.
	                       The window takes 50 or more for an SDL 2 made on SDL 3 */
	int displays, hidden, shown; /* display count, window hides and window shows */
	unsigned long given_back;    /* calls to my_give_back */
	int saver;          /* whether the screen saver is enabled */
	char driver[32], drivers[64]; /* current driver hint and the hints tried, including failed attempts */
	char title[128];              /* last title set */
	unsigned long titles;         /* calls to my_title */
	const char *failing_driver; /* video driver that fails to start */
	int no_handlers;       /* the setting that keeps its signal handlers off */
	int handlers;          /* whether the last start put them in place */
	int named;             /* the setting that gives it the game's name */
	int rate;              /* the refresh rate of the window's display, in hertz */
	int waits;             /* the renderer waits for that display's refresh */
	long uses;
	void *real;
	intptr_t failure;
} library = {.fails_for = -1, .density = 1};
/* set by the random walk (window_test_library_walk.c): its own surface and
   its own way in and out of full screen */
static struct surface *(*other_surface)(void);
static void (*other_fullscreen)(int on);
static unsigned char surface_pixels[2 * DISPLAY_WIDTH * 2 * DISPLAY_HEIGHT * 4]; /* a full screen of twice the scale */

static int my_start(uint32_t parts)
{
	snprintf(library.drivers + strlen(library.drivers), sizeof(library.drivers) - strlen(library.drivers), "[%s]",
		library.driver);
	if (library.failing_driver && strcmp(library.failing_driver, library.driver) == 0)
		return -1;
	library.handlers = !library.no_handlers;
	return 0;
}
/* A stop forgets every setting. */
static void my_stop(void)
{
	library.driver[0] = 0;
	library.no_handlers = 0;
	library.named = 0;
}
static void my_stop_text(void)
{
}
static const char *my_error(void)
{
	return library.error ? library.error : "the made-up library's reason";
}
static int my_set(const char *name, const char *value)
{
	if (strcmp(name, "SDL_VIDEODRIVER") == 0)
		snprintf(library.driver, sizeof(library.driver), "%s", value);
	if (strcmp(name, "SDL_APP_NAME") == 0)
		library.named = strcmp(value, PORT_WINDOW_TITLE) == 0;
	if (strcmp(name, "SDL_NO_SIGNAL_HANDLERS") == 0)
		library.no_handlers = strcmp(value, "1") == 0;
	return 1;
}
/* Delay window creation to give the other threads time to read the gamepad
   and query the window while it opens. */
static int slow_window;
static void *my_window(const char *title, int x, int y, int width, int height, uint32_t flags)
{
	if (slow_window)
		usleep(30000);
	library.width = width;
	library.height = height;
	library.made++;
	library.flags = FLAG_SHOWN | (flags & FLAG_OWN_PIXELS) | (library.no_focus ? 0 : FLAG_FOCUS);
	return THE_WINDOW;
}
/* Return the number of display pixels per window unit in each direction.
   Without FLAG_OWN_PIXELS, one window unit is one pixel. */
static int density(void)
{
	return library.flags & FLAG_OWN_PIXELS ? library.density : 1;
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
static void my_size_in_pixels(void *window, int *width, int *height)
{
	*width = library.width * density();
	*height = library.height * density();
}
static void my_minimum(void *window, int width, int height)
{
}
static int my_fullscreen(void *window, uint32_t flags)
{
	static int old_x, old_y;
	library.held_changes += library.captured;
	library.loose_changes += !library.captured;
	library.flags = flags ? library.flags | FLAG_FULL : library.flags & ~FLAG_FULL;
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
		library.width = DISPLAY_WIDTH;
		library.height = DISPLAY_HEIGHT;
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
	surface.width = library.width * density();
	surface.height = library.height * density();
	surface.pitch = surface.width * 4;
	surface.pixels = surface_pixels;
	return &surface;
}
static int my_update_surface(void *window)
{
	advance_test_clock(library.show_takes);
	library.handed++;
	return 0;
}

/* Queue an event of this kind and return its record. All other fields are
   zero, for the caller to fill in. */
static uint32_t *queue_event(uint32_t kind)
{
	uint32_t *event = library.events[library.next_event++ % EVENT_CAPACITY];
	memset(event, 0, sizeof(library.events[0]));
	event[EVENT_KIND] = kind;
	return event;
}

/* Queue relative mouse motion in pixels. */
static void push_motion(int x, int y)
{
	uint32_t *event = queue_event(MOUSE_MOTION);
	event[MOTION_X] = (uint32_t)x;
	event[MOTION_Y] = (uint32_t)y;
}

static int my_event(uint32_t *event)
{
	if (library.first == library.next_event)
		return 0;
	memcpy(event, library.events[library.first++ % EVENT_CAPACITY], sizeof(library.events[0]));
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
static uint32_t my_mouse_place(int *x, int *y)
{
	*x = library.mouse_x;
	*y = 0;
	return 0;
}
/* Records the requested pointer position and queues a fixed motion of 376 pixels across and 209 down.
   The position returned by my_mouse_place stays the same. */
static void my_put_pointer(void *window, int x, int y)
{
	push_motion(376, 209);
	library.put_x = x;
	library.put_y = y;
}
/* Drops the waiting events of one kind. */
static void my_forget(uint32_t kind)
{
	unsigned from, to = library.first;
	for (from = library.first; from != library.next_event; from++)
	{
		uint32_t *event = library.events[from % EVENT_CAPACITY];
		if (event[EVENT_KIND] != kind)
			memmove(library.events[to++ % EVENT_CAPACITY], event, sizeof(library.events[0]));
	}
	library.next_event = to;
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
/* Return the video driver name. As in the real library, a nonempty
   SDL_VIDEODRIVER takes precedence over the driver hint. If neither
   gives a name, return the test's driver_name. */
static const char *my_driver(void)
{
	const char *asked = getenv("SDL_VIDEODRIVER");
	return asked && *asked ? asked : library.driver[0] ? library.driver : driver_name;
}
static int my_opengl(const char *file)
{
	if (library.no_opengl)
		return -1;
	library.opengl++;
	return 0;
}
static void my_opengl_let_go(void)
{
	library.opengl--;
}
static int my_convert(int width, int height, uint32_t from, const void *pixels, int pitch, uint32_t to, void *out,
	int out_pitch)
{
	return 0;
}
static void my_version(uint8_t *version)
{
	version[0] = 2;
	version[1] = library.patch ? 32 : 30;
	version[2] = (uint8_t)library.patch;
}
static int my_usable(int display, struct place *place)
{
	const struct place all = {0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT};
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
	library.flags = (library.flags & ~FLAG_SHOWN) | FLAG_HIDDEN;
	library.hidden++;
}
static void my_show(void *window)
{
	library.flags = (library.flags & ~FLAG_HIDDEN) | FLAG_SHOWN;
	library.shown++;
}
static int my_displays(void)
{
	return library.displays;
}
/* Frees a block of the test library's memory and counts the free for the
   display removal tests. Of the four memory functions, my_memory_set
   replaces only give_back. */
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
	library.kept_width = library.width;
	library.kept_height = library.height;
	return library.no_renderer ? NULL : THE_RENDERER;
}
static void my_let_go(void *renderer)
{
}
static int my_renderer_info(void *renderer, struct renderer_info *info)
{
	enum { RENDER_SOFTWARE = 0x1, RENDER_ACCELERATED = 0x2, RENDER_TARGET_TEXTURE = 0x8 };
	info->name = library.opengl_driver ? "opengl" : library.software ? "software" : "made-up";
	info->flags = (library.software ? RENDER_SOFTWARE : RENDER_ACCELERATED) | RENDER_TARGET_TEXTURE;
	return 0;
}
static const char *my_driver_text(unsigned what)
{
	enum { GL_RENDERER = 0x1f01 };
	return what == GL_RENDERER ? library.opengl_driver : NULL;
}
static void *my_driver_call(const char *name)
{
	return library.opengl_driver && strcmp(name, "glGetString") == 0 ? (void *)my_driver_text : NULL;
}
/* Reports the size of the current render target, either a texture or the window.
   With misses_size set, it reports the window's size at renderer creation for the window target. */
static int my_output_size(void *renderer, int *width, int *height)
{
	*width = library.target ? library.texture[library.target - A_TEXTURE].width : library.width * density();
	*height = library.target ? library.texture[library.target - A_TEXTURE].height : library.height * density();
	if (library.misses_size && !library.target)
	{
		*width = library.kept_width;
		*height = library.kept_height;
	}
	return 0;
}
static void *my_texture(void *renderer, uint32_t format, int access, int width, int height)
{
	int number = library.textures++ % TEXTURE_CAPACITY;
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
	advance_test_clock(library.show_takes);
	/* what is drawn into a texture is on no display */
	library.handed += !library.target;
}
static int my_read(void *renderer, const void *place, uint32_t format, void *pixels, int pitch)
{
	return 0;
}
static int my_refresh(void *renderer, int on)
{
	library.waits = on;
	return 0;
}
/* The window is on the second display. The first one's rate is another. */
static int my_display_of(void *window)
{
	return 1;
}
static int my_display_mode(int display, int *mode)
{
	if (display < 0)
		return -1;
	mode[MODE_REFRESH_RATE] = display == 1 ? library.rate : 60;
	return 0;
}

/* Map each SDL name to its fake implementation and failure result.
   A failed void call does nothing. */
static const struct
{
	const char *name;
	void *call;
	intptr_t failure;
	_Bool required_to_open;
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
	{"SDL_StopTextInput", (void *)my_stop_text, 0, 0}, {"SDL_GetDisplayUsableBounds", (void *)my_usable, -1, 0},
	{"SDL_SetWindowTitle", (void *)my_title, 0, 0}, {"SDL_HideWindow", (void *)my_hide, 0, 0},
	{"SDL_GetWindowPosition", (void *)my_get_place, 0, 0}, {"SDL_SetWindowPosition", (void *)my_set_place, 0, 0},
	/* The renderer requires the following calls. The surface works without them. */
	{"SDL_CreateRenderer", (void *)my_renderer, 0, 0}, {"SDL_DestroyRenderer", (void *)my_let_go, 0, 0},
	{"SDL_GetRendererInfo", (void *)my_renderer_info, -1, 0},
	{"SDL_GetRendererOutputSize", (void *)my_output_size, -1, 0}, {"SDL_CreateTexture", (void *)my_texture, 0, 0},
	{"SDL_DestroyTexture", (void *)my_texture_gone, 0, 0}, {"SDL_UpdateTexture", (void *)my_texture_update, -1, 0},
	{"SDL_SetTextureBlendMode", (void *)my_texture_set, -1, 0}, {"SDL_SetRenderDrawColor", (void *)my_colour, -1, 0},
	{"SDL_RenderSetViewport", (void *)my_viewport, -1, 0}, {"SDL_RenderClear", (void *)my_clear, -1, 0},
	{"SDL_RenderCopy", (void *)my_copy, -1, 0}, {"SDL_RenderPresent", (void *)my_present, 0, 0},
	{"SDL_RenderReadPixels", (void *)my_read, -1, 0},
	/* Optional calls. */
	{"SDL_SetTextureScaleMode", (void *)my_texture_set, -1, 0},
	{"SDL_RenderSetVSync", (void *)my_refresh, -1, 0}, {"SDL_GetWindowDisplayIndex", (void *)my_display_of, -1, 0},
	{"SDL_GetCurrentDisplayMode", (void *)my_display_mode, -1, 0},
	{"SDL_SetRenderTarget", (void *)my_target, -1, 0}, {"SDL_IsScreenSaverEnabled", (void *)my_saver, 0, 0},
	{"SDL_EnableScreenSaver", (void *)my_saver_on, 0, 0}, {"SDL_DisableScreenSaver", (void *)my_saver_off, 0, 0},
	{"SDL_ShowWindow", (void *)my_show, 0, 0}, {"SDL_GetNumVideoDisplays", (void *)my_displays, -1, 0},
	{"SDL_GetMemoryFunctions", (void *)my_memory, 0, 0}, {"SDL_SetMemoryFunctions", (void *)my_memory_set, -1, 0},
	{"SDL_AddEventWatch", (void *)my_watch, 0, 0}, {"SDL_DestroyWindow", (void *)my_let_go, 0, 0},
	{"SDL_GetWindowSizeInPixels", (void *)my_size_in_pixels, 0, 0}, {"SDL_GL_GetProcAddress", (void *)my_driver_call, 0, 0},
	{"SDL_GetMouseState", (void *)my_mouse_place, 0, 0}, {"SDL_WarpMouseInWindow", (void *)my_put_pointer, 0, 0},
	{"SDL_FlushEvent", (void *)my_forget, 0, 0},
	{"SDL_GL_LoadLibrary", (void *)my_opengl, -1, 0}, {"SDL_GL_UnloadLibrary", (void *)my_opengl_let_go, 0, 0}};
#define CALLS (sizeof(calls) / sizeof(calls[0]))

/* Return the call's failure result within the range of uses that the test
   selects. Outside that range, forward the arguments to the fake
   implementation. __wrap_dlsym gives this function in place of the call
   named in library.fails. Eight words cover every call in the table. */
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
