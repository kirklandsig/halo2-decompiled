/* port/window/window_system_place.c: the size and the place of the window on
   Windows (window_system.h), its display and full screen.

   A size here is that of the window's inside, in the display's own pixels. The
   system may cut one that the window asks for, or read no display at all for a
   moment (both under Wine, while another program of the prefix starts), so a cut
   size is asked for again. Full screen is the window without its frame over the
   whole of the display it is on, whose mode stays as it is, and it is put over
   that display again when the display changes. On the way back the window gets
   its frame, size and place again, on a display that is still there. README.md,
   "Full screen and the display's size". */

#ifdef _WIN32

#include <string.h>

#include "window_system.h"

/* the window's style: with a title bar, the system menu and a border to size it by; with no frame at all, for full
   screen; and visible. Its number for set_long */
#define PORT_SYSTEM_STYLE 0x00cf0000u
#define PORT_SYSTEM_POPUP 0x80000000u
#define PORT_SYSTEM_VISIBLE 0x10000000u
#define PORT_SYSTEM_STYLE_INDEX (-16)
/* for place: the frame changed; the order of the windows kept; the window not made active; its size alone */
#define PORT_SYSTEM_FRAME_CHANGED 0x0220u
#define PORT_SYSTEM_KEEP_ORDER 0x0004u
#define PORT_SYSTEM_NO_ACTIVATE 0x0010u
#define PORT_SYSTEM_SIZE_ONLY 0x16u
#define PORT_SYSTEM_DEFAULT_PLACE ((int)0x80000000u) /* for create: where the system likes */
#define PORT_SYSTEM_SHOW 5                           /* for show_window */
#define PORT_SYSTEM_SHOWN_MAXIMISED 3u               /* in a placement */
#define PORT_SYSTEM_NEAREST_MONITOR 2u               /* for monitor_of: where the window is on none */
#define PORT_SYSTEM_WORK_AREA 0x30u                  /* for parameter: the main display less its task bar */
#define PORT_SYSTEM_SETTLE_MS 250u                   /* a display's size held this long is the display's */
#define PORT_SYSTEM_ASK_TRIES 3                      /* so often a size that the system cut is asked for again */

/* the size that the window should have */
static struct
{
	/* of its inside: what the window last asked for itself, or the player's last resizing */
	unsigned width, height;
	int asking; /* a placing of the window's own is under way: its messages are not the player's */
	/* the system gave less than that, and is to be asked again; how often it was for
	   this size, and in all */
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
	/* its display has another size than the window, since when, and which; changed: the
	   system told of a change of the display's settings */
	int waiting, changed;
	uint32_t waiting_since;
	struct port_system_rect waiting_for;
	/* the window before it: its outside, its inside, its placement and whether it was
	   maximised; the display it was on (all 0: none was named) and the density there */
	struct port_system_rect outside;
	unsigned inside[2];
	struct port_system_placement placement;
	int was_maximised;
	struct port_system_monitor monitor;
	uint32_t density;
} port_system_full;

/* ---- the displays ---- */

/* the main display's place on the desktop: the desktop window's
   rectangle, or the system's metrics when that is empty. (Under Wine's
   desktop without a display driver the width metric can read 0, at about
   half of all readings in a small program, the desktop window's
   rectangle never; README.md, "Full screen and the display's size".) */
static int port_system_main_display(struct port_system_rect *whole)
{
	whole->left = whole->top = whole->right = whole->bottom = 0;
	if (port_system.window_rect(port_system.desktop(), whole) && whole->right > whole->left &&
		whole->bottom > whole->top)
		return 1;
	whole->left = whole->top = 0;
	whole->right = port_system.metric(0);
	whole->bottom = port_system.metric(1);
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

/* the display the window is on, its place on the desktop; when the
   system names none, the main display; when no call gives a
   size at all (under Wine, for a moment while another program of the
   prefix starts, every one of them can fail at once), the last reading
   that gave one */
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

static int port_system_same(const struct port_system_rect *a, const struct port_system_rect *b)
{
	return a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom;
}

/* ---- a size ---- */

/* the density of the display the window is on, or, before it is there, of the main one; 0
   where the system does not tell */
static uint32_t port_system_density(void)
{
	if (port_system_window)
		return port_system.window_density ? port_system.window_density(port_system_window) : 0;
	return port_system.first_density ? port_system.first_density() : 0;
}

/* the window's outside for an inside of that size, its corner at 0, 0 or before it by the
   width of the frame, which is thicker on a denser display */
static struct port_system_rect port_system_outer(unsigned width, unsigned height)
{
	struct port_system_rect rect = {0, 0, (int32_t)width, (int32_t)height};
	const uint32_t density = port_system_density();
	if (!density || !port_system.adjust_for || !port_system.adjust_for(&rect, PORT_SYSTEM_STYLE, 0, 0, density))
		port_system.adjust(&rect, PORT_SYSTEM_STYLE, 0, 0);
	return rect;
}

/* after a placing that should leave the window's inside at the asked
   size: whether the system gave less (port_system_sizes.cut). That is asked
   again later only when the display read no size just now, or has room
   for the size, and only PORT_SYSTEM_ASK_TRIES times for one size. (The
   system cuts a window to the whole desktop, never to the one display it
   is on, so where the main display has the room nothing is cut) */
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

/* a size the window asks for itself: kept as the size it should have */
static void port_system_ask(unsigned width, unsigned height)
{
	port_system_sizes.width = width;
	port_system_sizes.height = height;
	port_system_sizes.tries = 0;
}

/* the window's size message: one of the window's own placings is checked
   after it (port_system_check_asked); one that is not, while the display
   reads a size, is the player's (dragging the frame, maximising,
   restoring), whose inside becomes the size to keep; one while the
   display reads none is the system's cut, checked as the window's own */
void port_system_size_came(uintptr_t kind)
{
	struct port_system_rect inside, display;
	if (port_system_sizes.asking || port_system_full.on || kind == PORT_SYSTEM_MINIMISED || !port_system_window)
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

/* the window put at the size it should have, its place kept */
static void port_system_give_size(void)
{
	const struct port_system_rect outer = port_system_outer(port_system_sizes.width, port_system_sizes.height);
	port_system_sizes.asking = 1;
	port_system.place(port_system_window, NULL, 0, 0, outer.right - outer.left, outer.bottom - outer.top,
		PORT_SYSTEM_SIZE_ONLY);
	port_system_sizes.asking = 0;
	port_system_check_asked();
}

/* the size that the system cut asked for again, once the display reads a size */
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
	/* at the area's top left when it does not fit, so the title bar can be reached; the
	   system's own place when the work area is not known */
	if (work.right > work.left && work.bottom > work.top)
	{
		x = work.left + ((work.right - work.left) - (outer.right - outer.left)) / 2;
		y = work.top + ((work.bottom - work.top) - (outer.bottom - outer.top)) / 2;
		x = x < work.left ? work.left : x;
		y = y < work.top ? work.top : y;
	}
	port_system_ask(width, height);
	port_system_sizes.asking = 1;
	port_system_window = port_system.create(0, PORT_SYSTEM_CLASS, PORT_WINDOW_TITLE,
		PORT_SYSTEM_STYLE | PORT_SYSTEM_VISIBLE, x, y, outer.right - outer.left, outer.bottom - outer.top, NULL, NULL,
		port_system.module(NULL), NULL);
	port_system_sizes.asking = 0;
	if (!port_system_window)
		return 0;
	/* a main display whose density is not the one the frame was worked out for (it was
	   changed since the player logged on): the size again */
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

/* full screen kept over its display (after each frame's events, while
   full screen and not minimised): when the display's place and size
   differ from the window's, the window is put over the display once the
   display has read the same for PORT_SYSTEM_SETTLE_MS, or at once after
   the system told of a change of the display's settings. Under Wine the
   display's size is shared by the programs of one prefix and can read as
   another program's for a moment (README.md); a moment is not followed, a
   size that holds is, so a switch made in such a moment ends over the
   display's own size all the same. */
static void port_system_keep_full(void)
{
	struct port_system_rect display, at;
	uint32_t now;
	int changed = port_system_full.changed;
	port_system_full.changed = 0;
	if (!port_system_full.on || port_system.iconic(port_system_window) || !port_system_display(&display) ||
		!port_system.window_rect(port_system_window, &at))
		return;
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

/* the inside the window has now, or, maximised, the one its restore button
   gives */
static void port_system_inside_kept(void)
{
	struct port_system_rect inside, frame, *normal = &port_system_full.placement.normal;
	port_system_full.inside[0] = port_system_full.inside[1] = 0;
	if (!port_system.client(port_system_window, &inside))
		return;
	if (port_system_full.was_maximised)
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

/* the window back from full screen on a display of another density than
   the one it had before (that one unplugged meanwhile, or another plugged
   in where it stood): the same size to the eye, as the system suggests it
   for a window that is moved there */
static void port_system_back_density(void)
{
	const uint32_t before = port_system_full.density, now = port_system_density();
	struct port_system_rect outer, *normal = &port_system_full.placement.normal;
	unsigned width, height;
	if (!now || !before || now == before || !port_system_full.inside[0] || !port_system_full.inside[1])
		return;
	width = (unsigned)((uint64_t)port_system_full.inside[0] * now / before);
	height = (unsigned)((uint64_t)port_system_full.inside[1] * now / before);
	if (!port_system_full.was_maximised)
	{
		port_system_resize_here(width, height);
		return;
	}
	/* a maximised one: the size its restore button gives */
	outer = port_system_outer(width, height);
	normal->right = normal->left + outer.right - outer.left;
	normal->bottom = normal->top + outer.bottom - outer.top;
	port_system.set_placement(port_system_window, &port_system_full.placement);
}

/* a place in the middle of a display's work area, its title bar in reach;
   0 when all of it is in there as it is */
static int port_system_bring_in(struct port_system_rect *at, const struct port_system_rect *work)
{
	const int32_t width = at->right - at->left, height = at->bottom - at->top;
	if (at->left >= work->left && at->top >= work->top && at->right <= work->right && at->bottom <= work->bottom)
		return 0;
	at->left = work->left + (work->right - work->left - width) / 2;
	at->top = work->top + (work->bottom - work->top - height) / 2;
	at->left = at->left < work->left ? work->left : at->left;
	at->top = at->top < work->top ? work->top : at->top;
	at->right = at->left + width;
	at->bottom = at->top + height;
	return 1;
}

/* the window back at the place it had before full screen, which no display
   shows any more (one unplugged meanwhile), or only a part of it where the
   display it was on is gone: put in the middle of the nearest that is
   there; and the place a maximised one's restore button gives */
static void port_system_find_place(void)
{
	struct port_system_monitor monitor;
	struct port_system_rect at, room;
	const int seen = port_system.monitor_of(port_system_window, 0) != NULL;
	if (!port_system.window_rect(port_system_window, &at) || !port_system_named_display(&monitor) ||
		monitor.work.right <= monitor.work.left || monitor.work.bottom <= monitor.work.top)
		return;
	if (seen && port_system_same(&monitor.whole, &port_system_full.monitor.whole))
		return; /* the display it had: the place is the player's */
	/* the restore button's place is counted from the corner of the work area, which a task
	   bar at the left or at the top moves, and not from the display's */
	room = monitor.work;
	room.left -= monitor.work.left - monitor.whole.left;
	room.right -= monitor.work.left - monitor.whole.left;
	room.top -= monitor.work.top - monitor.whole.top;
	room.bottom -= monitor.work.top - monitor.whole.top;
	if (port_system_full.was_maximised && port_system_bring_in(&port_system_full.placement.normal, &room))
		port_system.set_placement(port_system_window, &port_system_full.placement);
	if (!(seen && port_system_full.was_maximised) && port_system_bring_in(&at, &monitor.work))
		port_system.place(port_system_window, NULL, at.left, at.top, at.right - at.left, at.bottom - at.top,
			PORT_SYSTEM_KEEP_ORDER | PORT_SYSTEM_NO_ACTIVATE);
}

/* the window without its frame over the whole of the display it is on: 1, or 0 where that cannot be read */
static int port_system_full_on(void)
{
	struct port_system_rect whole;
	if (!port_system.window_rect(port_system_window, &port_system_full.outside) || !port_system_display(&whole))
		return 0;
	port_system_named_display(&port_system_full.monitor);
	port_system_full.density = port_system_density();
	memset(&port_system_full.placement, 0, sizeof(port_system_full.placement));
	port_system_full.placement.size = sizeof(port_system_full.placement);
	port_system_full.was_maximised = port_system.get_placement(port_system_window, &port_system_full.placement) &&
		port_system_full.placement.show == PORT_SYSTEM_SHOWN_MAXIMISED;
	port_system_inside_kept();
	port_system_full.on = 1;
	port_system_sizes.cut = 0;
	port_system_full.waiting = port_system_full.changed = 0;
	port_system_sizes.asking = 1;
	port_system.set_long(port_system_window, PORT_SYSTEM_STYLE_INDEX,
		(int32_t)(PORT_SYSTEM_POPUP | PORT_SYSTEM_VISIBLE));
	port_system.place(port_system_window, NULL, whole.left, whole.top, whole.right - whole.left,
		whole.bottom - whole.top, PORT_SYSTEM_FRAME_CHANGED);
	port_system_sizes.asking = 0;
	return 1;
}

/* and back: with its frame, at the size and place it had, maximised if it was */
static void port_system_full_off(void)
{
	const struct port_system_rect *outside = &port_system_full.outside;
	port_system_full.on = 0;
	port_system_sizes.tries = 0;
	port_system_sizes.asking = 1;
	port_system.set_long(port_system_window, PORT_SYSTEM_STYLE_INDEX,
		(int32_t)(PORT_SYSTEM_STYLE | PORT_SYSTEM_VISIBLE));
	port_system.place(port_system_window, NULL, outside->left, outside->top, outside->right - outside->left,
		outside->bottom - outside->top, PORT_SYSTEM_FRAME_CHANGED | PORT_SYSTEM_KEEP_ORDER);
	/* a maximised one is maximised again, and keeps the size and place
	   it had before that for its restore button; either way it must
	   be on a display that is still there */
	if (port_system_full.was_maximised)
		port_system.set_placement(port_system_window, &port_system_full.placement);
	port_system_back_density();
	port_system_find_place();
	port_system_sizes.asking = 0;
	port_system_check_asked();
}

int port_system_fullscreen_here(int on)
{
	if (on && !port_system_full.on && !port_system_full_on())
		return 0;
	if (!on && port_system_full.on)
		port_system_full_off();
	port_system_hold_follows();
	return 1;
}

void port_system_place_turn(void)
{
	if (port_system_full.on)
		port_system_keep_full();
	else
		port_system_ask_again();
}

#endif
