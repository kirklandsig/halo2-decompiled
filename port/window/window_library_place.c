/* port/window/window_library_place.c creates and positions the SDL 2 window on
   Linux and macOS. It also handles full screen and the loss of a display.
   SDL 2 is "the library" here (window_library.h).

   Start with port_library_make_window for the initial size and position.
   port_library_fullscreen starts a switch, and port_library_place_turn
   checks what remains to do before each batch of events.
   port_library_keep_displays and port_library_watch_displays guard against
   the library freeing a display's record twice.

   See docs/desktops.md, "A player's first hour", for what each desktop does. */

#ifndef _WIN32

#define _GNU_SOURCE
#include <pthread.h>
#include <stdlib.h>
#include <time.h>

#include "window_library.h"

/* a new window's place: the middle of the first display; and its state: shown, and
   its size the player's to change */
#define PORT_LIBRARY_CENTERED 0x2fff0000 /* SDL_WINDOWPOS_CENTERED */
#define PORT_LIBRARY_SHOWN 0x4u         /* SDL_WINDOW_SHOWN */
#define PORT_LIBRARY_RESIZABLE 0x20u    /* SDL_WINDOW_RESIZABLE */
/* drawn in the display's own pixels, where a Wayland desktop scales the display. The
   window's sizes are in the desktop's units all the same */
#define PORT_LIBRARY_OWN_PIXELS 0x2000u /* SDL_WINDOW_ALLOW_HIGHDPI */
/* full screen in the desktop's own mode, with no change of the display's */
#define PORT_LIBRARY_FULLSCREEN_DESKTOP 0x1001u /* SDL_WINDOW_FULLSCREEN_DESKTOP */
#define PORT_LIBRARY_FULLSCREEN 0x1u            /* SDL_WINDOW_FULLSCREEN, which is in every kind of it */
/* desktop units left for the title bar and the borders, whose size the library can tell
   only once the window is there */
#define PORT_LIBRARY_BORDER_WIDTH 16
#define PORT_LIBRARY_BORDER_HEIGHT 64
/* the smallest inside the player can give it */
#define PORT_LIBRARY_LEAST_WIDTH 64
#define PORT_LIBRARY_LEAST_HEIGHT 48

/* Opens a centered, resizable window. With automatic scaling it uses the first display's usable space
   when known, less the room for the window's title bar and borders. */
int port_library_make_window(int own_pixels)
{
	struct port_library_rect usable;
	unsigned width, height, free_width = 0, free_height = 0;
	if (port_library.usable && port_library.usable(0, &usable) == 0 && usable.width > PORT_LIBRARY_BORDER_WIDTH &&
		usable.height > PORT_LIBRARY_BORDER_HEIGHT)
	{
		free_width = (unsigned)(usable.width - PORT_LIBRARY_BORDER_WIDTH);
		free_height = (unsigned)(usable.height - PORT_LIBRARY_BORDER_HEIGHT);
	}
	port_window_first_size(free_width, free_height, &width, &height);
	port_library_window = port_library.create_window(PORT_WINDOW_TITLE, PORT_LIBRARY_CENTERED, PORT_LIBRARY_CENTERED,
		(int)width, (int)height, PORT_LIBRARY_SHOWN | PORT_LIBRARY_RESIZABLE | (own_pixels ? PORT_LIBRARY_OWN_PIXELS : 0));
	if (!port_library_window)
		return 0;
	port_library.minimum_size(port_library_window, PORT_LIBRARY_LEAST_WIDTH, PORT_LIBRARY_LEAST_HEIGHT);
	return 1;
}

int port_library_is_scaled(void)
{
	int units = 0, pixels = 0, height;
	if (!port_library.size_in_pixels)
		return 0;
	port_library.get_size(port_library_window, &units, &height);
	port_library.size_in_pixels(port_library_window, &pixels, &height);
	return pixels > units;
}

void port_library_resize(unsigned width, unsigned height)
{
	port_library.set_size(port_library_window, (int)width, (int)height);
}

void port_library_size(unsigned *width, unsigned *height)
{
	int w = 0, h = 0;
	port_library.get_size(port_library_window, &w, &h);
	*width = w > 0 ? (unsigned)w : 0;
	*height = h > 0 ? (unsigned)h : 0;
}

/* ---- the way back from full screen ---- */

#define PORT_LIBRARY_BACK_FROM 0.15 /* seconds: until then the window may still have its size from before the change */
#define PORT_LIBRARY_BACK_UNTIL 2.0 /* seconds to wait for the old window size to return */

/* An X window comes back lower by its title bar, since the library puts its inside
   where its frame had been. Once it has its old size, a shift of at most 100 pixels
   each way is undone. A larger one is another place, which the desktop chose. */
#define PORT_LIBRARY_SHIFT 100 /* pixels */
static struct
{
	int x, y, width, height; /* as full screen began */
	int position_valid;      /* only a window that was not maximized has a position to restore */
	double check_after;      /* first time to check the position, or 0 if no check is pending */
	double deadline;         /* stop waiting for the old size at this time */
} port_library_before;

static void port_library_place_back(void)
{
	int x = 0, y = 0, width = 0, height = 0;
	double now;
	if (!port_library_before.check_after)
		return;
	now = port_window_clock();
	if (now < port_library_before.check_after)
		return;
	port_library.get_size(port_library_window, &width, &height);
	if (width != port_library_before.width || height != port_library_before.height)
	{
		if (now >= port_library_before.deadline)
			port_library_before.check_after = 0;
		return;
	}
	port_library_before.check_after = 0;
	port_library.get_place(port_library_window, &x, &y);
	x -= port_library_before.x;
	y -= port_library_before.y;
	if ((x || y) && abs(x) <= PORT_LIBRARY_SHIFT && abs(y) <= PORT_LIBRARY_SHIFT)
		port_library.set_place(port_library_window, port_library_before.x, port_library_before.y);
}

/* A Wayland desktop keeps a full-screen window's old place to itself. Where the
   display it was on is unplugged meanwhile, the way back puts the window there all
   the same, and the game goes on unseen. A Wayland window cannot be moved and is not
   told where it is; but one that is hidden and shown is a new one to the desktop,
   which gives it a place on a display that is there. */
static struct
{
	int displays; /* how many there were as full screen began */
	int original, gone; /* the index of the display it began on (-1: not known), and whether that one went away */
	int wanted;   /* the window is to be shown again after a short wait */
	double at;
} port_library_anew = {.original = -1};

/* A different monitor can take the old one's place in the count. The displays
   behind one that goes away move up by one. */
void port_library_disconnected(unsigned display)
{
	if (port_library_anew.original < 0 || port_library_anew.gone)
		return;
	if (display == (unsigned)port_library_anew.original)
		port_library_anew.gone = 1;
	else if (display < (unsigned)port_library_anew.original)
		port_library_anew.original--;
}

static void port_library_show_anew(void)
{
	if (!port_library_anew.wanted || port_window_clock() < port_library_anew.at)
		return;
	/* The player may have minimized the window during the wait. */
	if (port_library.window_flags(port_library_window) & (PORT_LIBRARY_MINIMIZED | PORT_LIBRARY_HIDDEN))
		return;
	port_library_anew.wanted = 0;
	port_library.hide_window(port_library_window);
	port_library.show_window(port_library_window);
	port_window_on_resize();
}

/* Notes the small window's size and place, as full screen begins. */
static void port_library_keep_place(void)
{
	port_library.get_place(port_library_window, &port_library_before.x, &port_library_before.y);
	port_library.get_size(port_library_window, &port_library_before.width, &port_library_before.height);
	port_library_before.position_valid = !(port_library.window_flags(port_library_window) & PORT_LIBRARY_MAXIMIZED);
}

/* Lets the mouse go before the window changes to full screen or back, on a Wayland desktop's X server: 1 when it is to be
   taken again afterwards. GNOME moves the pointer that a window there holds as far as the window's corner moves, but the
   other way. The pointer can then be outside the window, and the game gets no motion and no click. One that is free stays
   where it is. It is put at the middle of the small window first, which the window covers in both sizes. */
#define PORT_LIBRARY_PUT 40 /* milliseconds for the desktop to put it there */
static int port_library_free_pointer(void)
{
	const struct timespec wait = {0, PORT_LIBRARY_PUT * 1000000};
	int x = 0, y = 0;
	if (!port_library_on_xwayland())
		return 0;
	port_library.get_place(port_library_window, &x, &y);
	if (!port_library_let_go_at(port_library_before.x + port_library_before.width / 2 - x,
		port_library_before.y + port_library_before.height / 2 - y))
		return 0;
	nanosleep(&wait, NULL);
	return 1;
}

int port_library_fullscreen(int on)
{
	const int places = port_library.get_place && port_library.set_place;
	int done, held;
	if (on && places && !port_library_before.check_after) /* else the place kept is still the one to come back to */
		port_library_keep_place();
	held = places && port_library_free_pointer();
	done = port_library.set_fullscreen(port_library_window, on ? PORT_LIBRARY_FULLSCREEN_DESKTOP : 0) == 0;
	if (held)
		port_library_hold_again();
	port_library_before.check_after = 0;
	if (!on && done && places && port_library_before.position_valid)
	{
		port_library_before.check_after = port_window_clock() + PORT_LIBRARY_BACK_FROM;
		port_library_before.deadline = port_window_clock() + PORT_LIBRARY_BACK_UNTIL;
	}
	if (done && port_library.displays && port_library.hide_window && port_library.show_window)
	{
		if (on)
		{
			port_library_anew.displays = port_library.displays();
			port_library_anew.original = port_library.window_display ? port_library.window_display(port_library_window) : -1;
			port_library_anew.gone = 0;
		}
		port_library_anew.wanted = !on && port_library_on_wayland() &&
			(port_library_anew.gone || port_library.displays() < port_library_anew.displays);
		port_library_anew.at = port_window_clock() + PORT_LIBRARY_BACK_FROM;
		if (!on)
			port_library_anew.original = -1;
	}
	return done;
}

int port_library_is_full(void)
{
	return (port_library.window_flags(port_library_window) & PORT_LIBRARY_FULLSCREEN) != 0;
}

/* ---- a display that goes away ---- */

/* On a Wayland desktop a display goes when it is unplugged, or when a monitor drops
   its line as it falls asleep. Version 2.30.0 of the library then gives the display's
   record back, reads it, and gives it back once more, unless it is the last display
   in its list. This can end the game and lose the level's progress. The library tells
   of the display before it does so, and lets a program put its own calls in the place
   of the ones that take and give back memory.

   From that event until the next batch of events starts, the thread that
   receives the event saves each block the library tries to free on that
   thread. It ignores a second request for a block still on the list.
   Other threads free memory as usual.
   The next batch stops this collection. The saved blocks stay in memory,
   a few hundred bytes per display. Once the list is full, each new block
   replaces and frees the oldest one. */
#define PORT_LIBRARY_BLOCKS 256
static struct
{
	void (*give_back)(void *block);    /* the library's own */
	void *blocks[PORT_LIBRARY_BLOCKS]; /* the list of saved blocks */
	unsigned next;                     /* where the next block goes: a free entry, or the oldest block's */
	int holding;                       /* 1 while blocks are saved: from the event to port_library_place_turn */
	pthread_t thread;                  /* the thread that received the event */
} port_library_gone;

static void port_library_keep_or_give_back(void *block)
{
	unsigned i;
	void *oldest;
	if (!block || !__atomic_load_n(&port_library_gone.holding, __ATOMIC_ACQUIRE) ||
		!pthread_equal(port_library_gone.thread, pthread_self()))
	{
		port_library_gone.give_back(block);
		return;
	}
	for (i = 0; i < PORT_LIBRARY_BLOCKS; i++)
		if (port_library_gone.blocks[i] == block)
			return;
	oldest = port_library_gone.blocks[port_library_gone.next];
	port_library_gone.blocks[port_library_gone.next] = block;
	port_library_gone.next = (port_library_gone.next + 1) % PORT_LIBRARY_BLOCKS;
	if (oldest)
		port_library_gone.give_back(oldest);
}

static int port_library_display_went(void *data, union port_library_event *event)
{
	(void)data;
	if (event->kind == PORT_LIBRARY_DISPLAY_EVENT && event->display.what == PORT_LIBRARY_DISPLAY_GONE)
	{
		port_library_gone.thread = pthread_self();
		__atomic_store_n(&port_library_gone.holding, 1, __ATOMIC_RELEASE);
	}
	return 1;
}

#ifdef PORT_APP
/* App builds skip both parts of the display guard. The library stays loaded
   after the game's image is gone, so it must keep no callbacks into that image. */
void port_library_keep_displays(void)
{
}

void port_library_watch_displays(void)
{
}
#else
/* Installs a guard against the library freeing a display's record twice when the display goes away. */
void port_library_keep_displays(void)
{
	void *(*make)(size_t) = NULL, *(*make_clear)(size_t, size_t) = NULL, *(*make_again)(void *, size_t) = NULL;
	if (!port_library.get_memory || !port_library.set_memory)
		return;
	port_library_gone.give_back = NULL;
	port_library.get_memory(&make, &make_clear, &make_again, &port_library_gone.give_back);
	if (make && make_clear && make_again && port_library_gone.give_back)
		port_library.set_memory(make, make_clear, make_again, port_library_keep_or_give_back);
}

void port_library_watch_displays(void)
{
	if (port_library.watch)
		port_library.watch(port_library_display_went, NULL);
}
#endif

void port_library_place_turn(void)
{
	/* the library is done with a display that went */
	__atomic_store_n(&port_library_gone.holding, 0, __ATOMIC_RELEASE);
	port_library_place_back();
	port_library_show_anew();
}

#endif
