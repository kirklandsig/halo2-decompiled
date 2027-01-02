/* port/window/window_system_place.c: sizes and positions the Windows window.
   Start at port_system_make_window for the initial size and position.
   port_system_resize_here requests a new inside size in display pixels.
   Under Wine, display readings can briefly fail and the window can come
   out too small. We keep the requested size for a retry.

   port_system_fullscreen_here switches between the two window styles.
   Full screen removes the frame and covers the current display without
   changing its mode. On leaving full screen, restore the window's frame,
   size and position on an available display. Under Wine restore the size
   and wait before putting the frame back. If the game had keyboard
   focus, show the one-pixel focus keeper if available.

   After the messages, port_system_place_turn retries a size request or
   fits the full-screen window to a change in its display. */

#ifdef _WIN32

#include <string.h>

#include "window_system.h"

/* the window's style: with a title bar, the system menu and a border to size it by; with no frame at all; that, marked
   as a window that can be minimized, for full screen (without the mark a desktop does not put it away); and visible.
   Its number for set_long */
#define PORT_SYSTEM_STYLE 0x00cf0000u
#define PORT_SYSTEM_POPUP 0x80000000u
#define PORT_SYSTEM_FULL_STYLE (PORT_SYSTEM_POPUP | 0x00020000u)
#define PORT_SYSTEM_VISIBLE 0x10000000u
#define PORT_SYSTEM_STYLE_INDEX (-16)
/* for place: the frame changed; the order of the windows kept; the window not made active; its size alone */
#define PORT_SYSTEM_FRAME_CHANGED 0x0220u
#define PORT_SYSTEM_KEEP_ORDER 0x0004u
#define PORT_SYSTEM_NO_ACTIVATE 0x0010u
#define PORT_SYSTEM_SIZE_ONLY 0x16u
#define PORT_SYSTEM_DEFAULT_PLACE ((int)0x80000000u) /* for create: where the system likes */
#define PORT_SYSTEM_NO_BUTTON 0x80u                  /* for create: no button in the desktop's bar */
#define PORT_SYSTEM_SHOWN_MAXIMIZED 3u               /* in a placement */
#define PORT_SYSTEM_NO_MONITOR 0u                    /* for monitor_of, where the window is on none: none, */
#define PORT_SYSTEM_NEAREST_MONITOR 2u               /* or the nearest */
#define PORT_SYSTEM_WORK_AREA 0x30u                  /* for parameter: the main display less its task bar */
#define PORT_SYSTEM_SETTLE_MS 250u                   /* wait for stable display bounds before refitting full screen */
#define PORT_SYSTEM_DESKTOP_MS 250u                  /* under Wine: for the desktop to do one thing that it was asked for */
#define PORT_SYSTEM_ASK_TRIES 3                      /* maximum retries for one requested window size */

/* the size that the window should have */
static struct
{
	/* of its inside: what the window last asked for itself, or the player's last resizing */
	unsigned width, height;
	int asking; /* a placing of the window's own is under way: its messages are not the player's */
	/* a retry is due: the system gave less than that, and the limit is not reached; the
	   retries made for this size; those made in all (asked_again) */
	int cut, tries;
	unsigned long asked_again;
	/* the last reading of the display that gave a size, for a moment when none does */
	int display_known;
	struct port_system_rect display;
} port_system_sizes;

/* full screen */
static struct
{
	int on;
	/* its display has other bounds than the window, since when, and which; changed: the
	   system told of a change of the display's settings */
	int waiting, changed;
	uint32_t waiting_since;
	struct port_system_rect waiting_for;
	/* the window before it: its outside, its inside size when restored, its placement and whether it was
	   maximized, the display it was on (zero bounds if none was named) and the density there */
	struct port_system_rect outside;
	unsigned inside[2];
	struct port_system_placement placement;
	int was_maximized;
	struct port_system_monitor monitor;
	uint32_t density;
} port_system_full;

/* ---- the displays ---- */

/* Gets the main display's place on the desktop: the desktop window's
   rectangle, or the system's metrics when that is empty. Returns 0 if
   neither gives a size. (Under Wine's
   desktop without a display driver the width metric can read 0, at about
   half of all readings in a small program, the desktop window's
   rectangle never; docs/desktops.md, "Full screen and the display's size".) */
static int port_system_main_display(struct port_system_rect *whole)
{
	whole->left = whole->top = whole->right = whole->bottom = 0;
	if (port_system.window_rect(port_system.desktop(), whole) && whole->right > whole->left &&
		whole->bottom > whole->top)
		return 1;
	whole->left = whole->top = 0;
	whole->right = port_system.metric(PORT_SYSTEM_DISPLAY_WIDTH);
	whole->bottom = port_system.metric(PORT_SYSTEM_DISPLAY_HEIGHT);
	return whole->right > 0 && whole->bottom > 0;
}

/* the display that the system names for the window, the one it is on or
   the nearest: 0 when it names none (Wine's desktop without a display
   driver) */
static int port_system_named_display(struct port_system_monitor *monitor)
{
	void *display = port_system.monitor_of(port_system_window, PORT_SYSTEM_NEAREST_MONITOR);
	memset(monitor, 0, sizeof(*monitor));
	monitor->size = sizeof(*monitor);
	return display && port_system.monitor_info(display, monitor) && monitor->whole.right > monitor->whole.left &&
		monitor->whole.bottom > monitor->whole.top;
}

/* Gets the bounds of the window's display, falling back to the main display,
   then to the last valid reading. Under Wine all readings can fail briefly while
   another program starts in the same prefix. Returns 0 if no bounds are available. */
static int port_system_display(struct port_system_rect *whole)
{
	struct port_system_monitor monitor;
	if (port_system_named_display(&monitor))
		*whole = monitor.whole;
	else if (!port_system_main_display(whole))
	{
		*whole = port_system_sizes.display;
		return port_system_sizes.display_known;
	}
	port_system_sizes.display = *whole;
	port_system_sizes.display_known = 1;
	return 1;
}

int port_system_same(const struct port_system_rect *a, const struct port_system_rect *b)
{
	return a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom;
}

/* ---- a size ---- */

/* Gives the window's density in dots per inch, or the system density before the window
   is there. Returns 0 where the system does not tell. */
static uint32_t port_system_density(void)
{
	if (port_system_window)
		return port_system.window_density ? port_system.window_density(port_system_window) : 0;
	return port_system.first_density ? port_system.first_density() : 0;
}

/* Gives the window's outer rectangle, frame included, for an inside of this size with its
   corner at 0, 0. The frame reaches past the inside, so left and top can be negative.
   Use the density when the system can adjust the frame for it. */
static struct port_system_rect port_system_outer(unsigned width, unsigned height)
{
	struct port_system_rect rect = {0, 0, (int32_t)width, (int32_t)height};
	const uint32_t density = port_system_density();
	if (!density || !port_system.adjust_for || !port_system.adjust_for(&rect, PORT_SYSTEM_STYLE, 0, 0, density))
		port_system.adjust(&rect, PORT_SYSTEM_STYLE, 0, 0);
	return rect;
}

/* Schedules another attempt if the window's inside is smaller than requested.
   Skips the retry if the main display is known to be too small for the window
   including its frame, or if the retry limit has been reached. */
static void port_system_check_asked(void)
{
	struct port_system_rect inside, display, outer;
	port_system_sizes.cut = 0;
	if (port_system_full.on || !port_system_sizes.width || !port_system_sizes.height ||
		port_system.iconic(port_system_window) || !port_system.client(port_system_window, &inside))
		return;
	if (inside.right - inside.left >= (int32_t)port_system_sizes.width &&
		inside.bottom - inside.top >= (int32_t)port_system_sizes.height)
		return;
	outer = port_system_outer(port_system_sizes.width, port_system_sizes.height);
	if (port_system_main_display(&display) && (display.right - display.left < outer.right - outer.left ||
			display.bottom - display.top < outer.bottom - outer.top))
		return;
	port_system_sizes.cut = port_system_sizes.tries < PORT_SYSTEM_ASK_TRIES;
}

/* Remembers the requested or player-chosen inside size and resets its retry count. */
static void port_system_ask(unsigned width, unsigned height)
{
	port_system_sizes.width = width;
	port_system_sizes.height = height;
	port_system_sizes.tries = 0;
}

/* Center one dimension, keeping the left or top edge in reach if the window is too large. */
static int32_t port_system_centered(int32_t start, int32_t end, int32_t size)
{
	const int32_t spare = end - start - size;
	return spare > 0 ? start + spare / 2 : start;
}

/* ---- the focus after full screen, under Wine ---- */

/* Under Wine the desktop draws the window's frame. GNOME hides a window that asks for one until the frame is made, and
   gives the keyboard's focus to the window that was used last before it, which is another program's. So the focus
   keeper, centered on the game when first made, is shown just before the frame change. As it goes, GNOME gives
   the focus to the game's window for the same reason. That has to be after the frame is made, and a busy desktop can take
   more than a second to come to it. So the keeper stays for some milliseconds after a sign. */
#define PORT_SYSTEM_MINIMIZED_MS 300u /* the game's window is minimized: so Wine tells that GNOME has hidden it */
#define PORT_SYSTEM_IN_FRONT_MS 1200u /* the keeper is in front: GNOME has come to it, but perhaps not to the frame */
#define PORT_SYSTEM_KEEPER_MS 5000u   /* no sign yet: after the keeper was shown */
static struct
{
	void *window;
	int at_work;
	uint32_t goes_in, since; /* it goes GOES_IN milliseconds after SINCE */
} port_system_keeper;

/* Makes the keeper, hidden, in the middle of WINDOW. */
static void port_system_make_keeper(const struct port_system_rect *window)
{
	if (!port_system_keeper.window)
		port_system_keeper.window = port_system.create(PORT_SYSTEM_NO_BUTTON, "STATIC", "", PORT_SYSTEM_POPUP,
			port_system_centered(window->left, window->right, 1),
			port_system_centered(window->top, window->bottom, 1), 1, 1,
			NULL, NULL, port_system.module(NULL), NULL);
}

/* Shows the keeper before the window with the focus gets its frame. */
static void port_system_begin_keeping(void)
{
	if (!port_system_keeper.window)
		return;
	port_system.show_window(port_system_keeper.window, PORT_SYSTEM_SHOW);
	port_system.to_front(port_system_window); /* for Wine: when the keeper is in front again, it is the desktop's doing */
	port_system_keeper.at_work = 1;
	port_system_keeper.goes_in = PORT_SYSTEM_KEEPER_MS;
	port_system_keeper.since = port_system_now();
}

/* A sign was seen, after which the keeper goes in GOES_IN milliseconds. A weaker one than the last does not count. */
static void port_system_keeper_sign(uint32_t goes_in)
{
	if (goes_in >= port_system_keeper.goes_in)
		return;
	port_system_keeper.goes_in = goes_in;
	port_system_keeper.since = port_system_now();
}

/* Lets the keeper go when its time has come. If the game's window is minimized, it waits until the window returns.
   If the keeper comes to the front, ask Wine to bring the game's window back
   to the front so it receives the keys even while the keeper has the desktop's focus. */
static void port_system_keep_focus(void)
{
	if (!port_system_keeper.at_work || port_system.iconic(port_system_window))
		return;
	if (port_system.front() == port_system_keeper.window)
	{
		port_system_keeper_sign(PORT_SYSTEM_IN_FRONT_MS);
		port_system.to_front(port_system_window);
	}
	if (port_system_now() - port_system_keeper.since < port_system_keeper.goes_in)
		return;
	port_system_keeper.at_work = 0;
	port_system.show_window(port_system_keeper.window, PORT_SYSTEM_HIDE);
	if (port_system_keeper.goes_in != PORT_SYSTEM_MINIMIZED_MS)
		port_system_doubt_hold(); /* the frame may have been made meanwhile, without a word */
}

/* Ask to maximize a window again if it was maximized before full screen. GNOME can forget that when it makes the
   frame later, so under Wine retry while the keeper works and for a short time afterward. */
#define PORT_SYSTEM_MAXIMIZE_MS 700u /* restarted while the keeper is at work */
#define PORT_SYSTEM_MAXIMIZE_AGAIN_MS 250u
static struct
{
	int wanted;
	uint32_t since, asked_at;
} port_system_maximize;

static void port_system_maximize_again(void)
{
	port_system.set_placement(port_system_window, &port_system_full.placement);
	port_system_maximize.asked_at = port_system_now();
}

static void port_system_keep_maximized(void)
{
	const uint32_t now = port_system_now();
	struct port_system_placement placement;
	if (!port_system_maximize.wanted || port_system_hidden) /* to ask would show a hidden window again */
		return;
	if (port_system_keeper.at_work)
		port_system_maximize.since = now;
	if (port_system_full.on || now - port_system_maximize.since >= PORT_SYSTEM_MAXIMIZE_MS)
	{
		port_system_maximize.wanted = 0;
		return;
	}
	if (now - port_system_maximize.asked_at < PORT_SYSTEM_MAXIMIZE_AGAIN_MS || port_system.iconic(port_system_window))
		return;
	memset(&placement, 0, sizeof(placement));
	placement.size = sizeof(placement);
	if (port_system.get_placement(port_system_window, &placement) && placement.show != PORT_SYSTEM_SHOWN_MAXIMIZED)
		port_system_maximize_again();
}

/* ---- the player's size ---- */

/* Remember a change in the window's inside size as the player's choice
   when we can measure the main display. Otherwise keep the previous size
   and check for a retry. Ignore changes while minimized or in full screen.
   The functions that place the window check their own size requests afterward. */
void port_system_size_came(uintptr_t kind)
{
	struct port_system_rect inside, display;
	if (kind == PORT_SYSTEM_MINIMIZED)
		port_system_keeper_sign(PORT_SYSTEM_MINIMIZED_MS);
	if (port_system_sizes.asking || port_system_full.on || kind == PORT_SYSTEM_MINIMIZED || !port_system_window)
		return;
	if (!port_system_main_display(&display))
	{
		port_system_check_asked();
		return;
	}
	if (port_system.client(port_system_window, &inside) && inside.right > inside.left && inside.bottom > inside.top)
	{
		port_system_ask((unsigned)(inside.right - inside.left), (unsigned)(inside.bottom - inside.top));
		port_system_sizes.cut = 0;
	}
}

/* Gives the window the remembered inside size without moving it, then checks whether
   the system cut that size. */
static void port_system_give_size(void)
{
	const struct port_system_rect outer = port_system_outer(port_system_sizes.width, port_system_sizes.height);
	port_system_sizes.asking = 1;
	port_system.place(port_system_window, NULL, 0, 0, outer.right - outer.left, outer.bottom - outer.top,
		PORT_SYSTEM_SIZE_ONLY);
	port_system_sizes.asking = 0;
	port_system_check_asked();
}

/* Asks once more for a size that the system cut, once the main display can be measured.
   Does nothing if no retry is due, in full screen or while minimized. */
static void port_system_ask_again(void)
{
	struct port_system_rect display;
	if (!port_system_sizes.cut || port_system_full.on || port_system.iconic(port_system_window) ||
		!port_system_main_display(&display))
		return;
	port_system_sizes.tries++;
	port_system_sizes.asked_again++;
	port_window_note("the system cut the window's size while the display read no size (under Wine: another "
		"program of the prefix starting); the window asks for it again once the display reads a size");
	port_system_give_size();
}

unsigned long port_window_system_asked_again(void)
{
	return port_system_sizes.asked_again;
}

/* Requests a new inside size without moving the window and remembers it for retries. */
void port_system_resize_here(unsigned width, unsigned height)
{
	port_system_ask(width, height);
	port_system_give_size();
}

void port_system_size(unsigned *width, unsigned *height)
{
	struct port_system_rect inside;
	*width = *height = 0;
	if (port_system.client(port_system_window, &inside) && inside.right > inside.left && inside.bottom > inside.top)
	{
		*width = (unsigned)(inside.right - inside.left);
		*height = (unsigned)(inside.bottom - inside.top);
	}
}

/* Creates and shows the window at its initial size, centered in the main display's work area when it fits. */
int port_system_make_window(void)
{
	struct port_system_rect outer, work, display;
	int32_t free_width, free_height, x = PORT_SYSTEM_DEFAULT_PLACE, y = PORT_SYSTEM_DEFAULT_PLACE;
	unsigned width, height;
	/* the free room: the work area (or, when the system does not give it, the main
	   display's place) less the window's frame */
	if ((!port_system.parameter(PORT_SYSTEM_WORK_AREA, 0, &work, 0) || work.right <= work.left ||
			work.bottom <= work.top) && !port_system_main_display(&work))
		work.left = work.top = work.right = work.bottom = 0;
	outer = port_system_outer(0, 0);
	free_width = (work.right - work.left) - (outer.right - outer.left);
	free_height = (work.bottom - work.top) - (outer.bottom - outer.top);
	port_window_first_size(free_width > 0 ? (unsigned)free_width : 0, free_height > 0 ? (unsigned)free_height : 0,
		&width, &height);
	outer = port_system_outer(width, height);
	/* Center each dimension that fits. Clamp the others to the left or top
	   so the title bar stays in reach. Let Windows choose if the area is unknown. */
	if (work.right > work.left && work.bottom > work.top)
	{
		x = port_system_centered(work.left, work.right, outer.right - outer.left);
		y = port_system_centered(work.top, work.bottom, outer.bottom - outer.top);
	}
	port_system_ask(width, height);
	port_system_sizes.asking = 1;
	port_system_window = port_system.create(0, PORT_SYSTEM_CLASS, PORT_WINDOW_TITLE,
		PORT_SYSTEM_STYLE | PORT_SYSTEM_VISIBLE, x, y, outer.right - outer.left, outer.bottom - outer.top, NULL, NULL,
		port_system.module(NULL), NULL);
	port_system_sizes.asking = 0;
	if (!port_system_window)
		return 0;
	/* Recalculate the frame if the window opens at a different density
	   from the one used before creation. */
	if (port_system.window_density && port_system.first_density &&
		port_system.window_density(port_system_window) != port_system.first_density())
		port_system_resize_here(width, height);
	port_system_sizes.asking = 1;
	port_system.show_window(port_system_window, PORT_SYSTEM_SHOW);
	port_system_sizes.asking = 0;
	port_system_check_asked();
	port_system_display(&display); /* a first reading, kept for a moment when none can be had */
	return 1;
}

void port_system_density_came(const struct port_system_rect *to)
{
	/* (full screen has its own place, and so does a size the window is just asking for) */
	if (!port_system_full.on && !port_system_sizes.asking)
		port_system.place(port_system_window, NULL, to->left, to->top, to->right - to->left, to->bottom - to->top,
			PORT_SYSTEM_KEEP_ORDER | PORT_SYSTEM_NO_ACTIVATE);
}

/* ---- full screen ---- */

void port_system_display_changed(void)
{
	port_system_full.changed = 1;
}

/* Keeps the full-screen window fitted to its display. After a display change message
   it refits at once. Otherwise it waits for stable bounds because Wine can briefly
   report the display size of another program in the same prefix. */
static void port_system_keep_full(void)
{
	struct port_system_rect display, at;
	uint32_t now;
	int changed = port_system_full.changed;
	if (!port_system_full.on || port_system.iconic(port_system_window) || !port_system_display(&display) ||
		!port_system.window_rect(port_system_window, &at))
		return;
	port_system_full.changed = 0;
	if (port_system_same(&display, &at))
	{
		port_system_full.waiting = 0;
		return;
	}
	now = port_system_now();
	if (!changed)
	{
		if (!port_system_full.waiting || !port_system_same(&display, &port_system_full.waiting_for))
		{
			port_system_full.waiting = 1;
			port_system_full.waiting_for = display;
			port_system_full.waiting_since = now;
			return;
		}
		if (now - port_system_full.waiting_since < PORT_SYSTEM_SETTLE_MS)
			return;
	}
	port_system_full.waiting = 0;
	port_system_sizes.asking = 1;
	port_system.place(port_system_window, NULL, display.left, display.top, display.right - display.left,
		display.bottom - display.top, PORT_SYSTEM_KEEP_ORDER | PORT_SYSTEM_NO_ACTIVATE);
	port_system_sizes.asking = 0;
	port_system_hold_follows();
	port_window_on_refit();
}

/* Save the inside size to use when leaving full screen.
   For a maximized window, subtract the frame from the rectangle that
   the restore button gives. Otherwise use the current inside size.
   Leave both dimensions zero if we cannot get a usable size. */
static void port_system_inside_kept(void)
{
	struct port_system_rect inside, frame, *normal = &port_system_full.placement.normal;
	port_system_full.inside[0] = port_system_full.inside[1] = 0;
	if (!port_system.client(port_system_window, &inside))
		return;
	if (port_system_full.was_maximized)
	{
		frame = port_system_outer(0, 0);
		inside.left = inside.top = 0;
		inside.right = normal->right - normal->left - (frame.right - frame.left);
		inside.bottom = normal->bottom - normal->top - (frame.bottom - frame.top);
	}
	if (inside.right <= inside.left || inside.bottom <= inside.top)
		return;
	port_system_full.inside[0] = (unsigned)(inside.right - inside.left);
	port_system_full.inside[1] = (unsigned)(inside.bottom - inside.top);
}

/* Scale the saved inside size by the change in display density when
   leaving full screen. For a maximized window, change the size the
   restore button gives. Otherwise resize the window itself.
   The original display may be unplugged or replaced. The aim is to
   keep the same apparent size, as Windows suggests when a window
   moves between displays. */
static void port_system_back_density(void)
{
	const uint32_t before = port_system_full.density, now = port_system_density();
	struct port_system_rect outer, *normal = &port_system_full.placement.normal;
	unsigned width, height;
	if (!now || !before || now == before || !port_system_full.inside[0] || !port_system_full.inside[1])
		return;
	width = (unsigned)((uint64_t)port_system_full.inside[0] * now / before);
	height = (unsigned)((uint64_t)port_system_full.inside[1] * now / before);
	if (!port_system_full.was_maximized)
	{
		port_system_resize_here(width, height);
		return;
	}
	/* a maximized one: the size its restore button gives */
	outer = port_system_outer(width, height);
	normal->right = normal->left + outer.right - outer.left;
	normal->bottom = normal->top + outer.bottom - outer.top;
	port_system.set_placement(port_system_window, &port_system_full.placement);
}

/* Center the window in the display's work area if any part lies outside.
   Keep its size. Align an oversized dimension with the left or top edge
   so the title bar stays in reach. Return 0 if the window already fits
   entirely inside the work area. Otherwise return 1, even if an oversized
   window is already in the resulting position. */
static int port_system_bring_in(struct port_system_rect *at, const struct port_system_rect *work)
{
	const int32_t width = at->right - at->left, height = at->bottom - at->top;
	if (at->left >= work->left && at->top >= work->top && at->right <= work->right && at->bottom <= work->bottom)
		return 0;
	at->left = port_system_centered(work->left, work->right, width);
	at->top = port_system_centered(work->top, work->bottom, height);
	at->right = at->left + width;
	at->bottom = at->top + height;
	return 1;
}

/* On leaving full screen, moves a window that reaches outside the nearest work area into its middle.
   Keeps the player's position if the window is visible and its display has the saved bounds.
   For a maximized window it checks the position the restore button will give it, and the window's own
   only if no display shows it. */
static void port_system_find_place(void)
{
	struct port_system_monitor monitor;
	struct port_system_rect at, room;
	const int seen = port_system.monitor_of(port_system_window, PORT_SYSTEM_NO_MONITOR) != NULL;
	if (!port_system.window_rect(port_system_window, &at) || !port_system_named_display(&monitor) ||
		monitor.work.right <= monitor.work.left || monitor.work.bottom <= monitor.work.top)
		return;
	if (seen && port_system_same(&monitor.whole, &port_system_full.monitor.whole))
		return; /* same bounds, keep the player's place */
	/* the restore button's place is counted from the corner of the work area, which a task
	   bar at the left or at the top moves, and not from the display's */
	room.left = monitor.whole.left;
	room.top = monitor.whole.top;
	room.right = room.left + (monitor.work.right - monitor.work.left);
	room.bottom = room.top + (monitor.work.bottom - monitor.work.top);
	if (port_system_full.was_maximized && port_system_bring_in(&port_system_full.placement.normal, &room))
		port_system.set_placement(port_system_window, &port_system_full.placement);
	if (!(seen && port_system_full.was_maximized) && port_system_bring_in(&at, &monitor.work))
		port_system.place(port_system_window, NULL, at.left, at.top, at.right - at.left, at.bottom - at.top,
			PORT_SYSTEM_KEEP_ORDER | PORT_SYSTEM_NO_ACTIVATE);
}

/* Save the window's position and size and ask Windows to cover the
   display without a frame. Return 0 if we cannot get the window's
   outer bounds or the display's bounds. Otherwise return 1 without
   checking whether Windows accepts the changes. */
static int port_system_full_on(void)
{
	struct port_system_rect whole;
	if (!port_system.window_rect(port_system_window, &port_system_full.outside) || !port_system_display(&whole))
		return 0;
	port_system_named_display(&port_system_full.monitor);
	port_system_full.density = port_system_density();
	memset(&port_system_full.placement, 0, sizeof(port_system_full.placement));
	port_system_full.placement.size = sizeof(port_system_full.placement);
	port_system_full.was_maximized = port_system.get_placement(port_system_window, &port_system_full.placement) &&
		port_system_full.placement.show == PORT_SYSTEM_SHOWN_MAXIMIZED;
	port_system_inside_kept();
	if (port_system.wine_version)
		port_system_make_keeper(&port_system_full.outside);
	port_system_full.on = 1;
	port_system_sizes.cut = 0;
	port_system_full.waiting = port_system_full.changed = 0;
	port_system_sizes.asking = 1;
	port_system.set_long(port_system_window, PORT_SYSTEM_STYLE_INDEX,
		(int32_t)(PORT_SYSTEM_FULL_STYLE | PORT_SYSTEM_VISIBLE));
	port_system.place(port_system_window, NULL, whole.left, whole.top, whole.right - whole.left,
		whole.bottom - whole.top, PORT_SYSTEM_FRAME_CHANGED);
	port_system_sizes.asking = 0;
	return 1;
}

/* Leaves full screen, restoring size and place before the frame. Asks to restore
   maximization if needed. Then fits the size to a changed display density, brings the window onto
   a display that is still there and checks whether the system cut the size. */
static void port_system_full_off(void)
{
	const struct port_system_rect *outside = &port_system_full.outside;
	const int width = outside->right - outside->left, height = outside->bottom - outside->top;
	/* asked before the first change, since the desktop may move the focus at each */
	const int had_focus = port_system.wine_version && port_system.focus() == port_system_window;
	port_system_full.on = 0;
	port_system_sizes.tries = 0;
	port_system_sizes.asking = 1;
	/* its size before its frame, and under Wine some time between the two: GNOME maximizes a window that gets a frame
	   while it covers the display, and the window stays that large */
	port_system.place(port_system_window, NULL, outside->left, outside->top, width, height, PORT_SYSTEM_KEEP_ORDER);
	if (port_system.wine_version)
	{
		port_system_wait(PORT_SYSTEM_DESKTOP_MS);
		if (port_system_hidden)
			return;
		if (had_focus)
			port_system_begin_keeping();
	}
	port_system.set_long(port_system_window, PORT_SYSTEM_STYLE_INDEX,
		(int32_t)(PORT_SYSTEM_STYLE | PORT_SYSTEM_VISIBLE));
	port_system.place(port_system_window, NULL, outside->left, outside->top, width, height,
		PORT_SYSTEM_FRAME_CHANGED | PORT_SYSTEM_KEEP_ORDER);
	/* ask to maximize again with the size and place
	   it had before that for its restore button; either way it must
	   be on a display that is still there */
	if (port_system_full.was_maximized)
	{
		port_system_maximize_again();
		port_system_maximize.wanted = port_system.wine_version != NULL;
		port_system_maximize.since = port_system_maximize.asked_at;
	}
	port_system_back_density();
	port_system_find_place();
	port_system_sizes.asking = 0;
	if (!port_system_full.was_maximized) /* the system gives a maximized one its size, and the display may be smaller now */
		port_system_check_asked();
}

int port_system_fullscreen_here(int on)
{
	struct port_system_rect small = port_system_full.outside;
	int done = 1;
	if (!on == !port_system_full.on)
		return 1;
	if (on)
		port_system.window_rect(port_system_window, &small);
	port_system_change_begins(&small);
	if (port_system_hidden) /* perhaps only since the wait in there. Either switch would show the window again */
		return 1;
	if (on)
		done = port_system_full_on();
	else
		port_system_full_off();
	port_system_change_ends();
	port_system_hold_follows();
	return done;
}

void port_system_place_turn(void)
{
	port_system_keep_maximized(); /* refresh the retry time before the keeper can go */
	port_system_keep_focus();
	if (port_system_full.on)
		port_system_keep_full();
	else
		port_system_ask_again();
}

#endif
