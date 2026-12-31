/* While a level loads the window can answer events without a picture.
   A minimized window gets no picture. The next one must fit the display
   that remains and use fresh textures after a device reset.
   Run on 64-bit Linux from the root with
   clang -O2 -w -Iport/platform port/window/restore_test.c \
       port/window/window.c port/window/window_counts.c port/window/window_draw.c port/window/window_map.c \
       port/window/window_player.c port/window/window_room.c port/window/window_script.c port/window/window_title.c \
       port/window/window_library.c port/window/window_library_calls.c port/window/window_library_place.c \
       -Wl,--wrap=clock_gettime,--wrap=dlopen,--wrap=dlsym,--wrap=dlclose,--wrap=dlerror,--wrap=stat \
       -pthread -ldl -lm -o build/restore && build/restore */
#define main library_tests
#include "window_test_library.c"
#undef main
#include "window_library_draw.c"
#include "window_test_search.h"

enum action { minimize, restore, resize, unplug, lost, picture, fullscreen };
static const char *const names[] = {"minimize", "restore", "resize", "unplug", "reset", "frame", "F11"};

/* Give the desktop a second poll to finish a full-screen change. */
static int poll_loading(int polls)
{
	for (int i = 0; i < polls; i++)
	{
		advance_test_clock(1);
		if (!port_window_answer() || library.first != library.next_event)
			return 0;
	}
	return 1;
}

static void tell_new_size(int width, int height)
{
	uint32_t *event = push_window(SIZE_CHANGED);
	event[WINDOW_WIDTH] = library.width = width;
	event[WINDOW_HEIGHT] = library.height = height;
}

/* What the desktop has told the window so far. A reset needs fresh
   textures at the next visible frame. A missing full-screen display
   needs a move when the player leaves full screen. */
struct desktop
{
	int minimized, reset, large, full, lost_display;
};

static int reset_desktop(void)
{
	if (library.flags & FLAG_FULL)
	{
		tap(KEY_F11);
		if (!poll_loading(2))
			return 0;
	}
	library.displays = 2;
	tell_new_size(WIDTH, HEIGHT);
	return poll_loading(1) && present();
}

static const char *check_picture(struct desktop *d)
{
	unsigned long before = library.handed;
	int textures = library.textures;
	if (present() != !d->minimized || (library.handed != before) != !d->minimized)
		return "wrong handover";
	if (d->minimized)
		return NULL;
	if (d->reset && library.textures == textures)
		return "reused lost texture";
	d->reset = 0;
	struct port_window_status s;
	port_window_read_status(&s);
	if ((int)s.width != library.width || (int)s.height != library.height ||
		s.picture_x + s.picture_width > s.width || s.picture_y + s.picture_height > s.height)
		return "picture outside restored window";
	return NULL;
}

static const char *loading_event(struct desktop *d, enum action action)
{
	unsigned long before = library.handed;
	int shown = library.shown;
	switch (action)
	{
	case minimize:
		library.flags |= PORT_LIBRARY_MINIMIZED;
		push_window(MINIMIZED);
		d->minimized = 1;
		break;
	case restore:
		library.flags &= ~PORT_LIBRARY_MINIMIZED;
		push_window(RESTORED);
		d->minimized = 0;
		break;
	case resize:
		if (!d->full && !d->minimized)
		{
			d->large = !d->large;
			tell_new_size(d->large ? 137 : WIDTH, d->large ? 83 : HEIGHT);
		}
		break;
	case unplug:
		d->lost_display |= d->full && library.displays == 2;
		library.displays = 1;
		queue_event(DISPLAY_EVENT)[EVENT_SUBTYPE] = DISPLAY_DISCONNECTED;
		break;
	case lost:
		d->reset = 1;
		queue_event(DEVICE_LOST);
		break;
	case fullscreen:
		if (!d->minimized)
		{
			tap(KEY_F11);
			d->full = !d->full;
		}
		break;
	case picture:
		return check_picture(d);
	}
	int toggled = action == fullscreen && !d->minimized;
	if (!poll_loading(toggled ? 2 : 1))
		return "unanswered events during load";
	if (toggled)
	{
		if (!d->full && d->lost_display && library.shown == shown)
			return "window never moved to a remaining display";
		d->lost_display = 0;
	}
	if (library.handed != before || !!(library.flags & FLAG_FULL) != d->full)
		return "unexpected change during load";
	return NULL;
}

static const char *replay(struct path p, unsigned *key)
{
	struct desktop d = {0};
	if (!reset_desktop())
		return "could not restore the starting desktop";
	for (int i = 0; i < p.length; i++)
	{
		const char *fault = loading_event(&d, p.steps[i]);
		if (fault)
			return fault;
	}
	*key = d.minimized + 2 * d.reset + 4 * d.large + 8 * d.full + 16 * (library.displays == 1)
		+ 32 * port_library_drawing.lost + 64 * d.lost_display;

	/* Restore only after recording the state reached by the path. */
	if (d.minimized)
	{
		const char *fault = loading_event(&d, restore);
		if (fault)
			return fault;
	}
	return check_picture(&d);
}

int main(void)
{
	driver_name = "wayland";
	unsetenv("SDL_VIDEODRIVER");     /* it would go before the driver above */
	setenv("HALO2_PORT_WINDOW", "1", 1);
	setenv("HALO2_PORT_WINDOW_SCALE", "1", 1);
	if (!present() || !port_window_library_renderer())
		return 2;
	return search(names, sizeof names / sizeof *names, 10, replay);
}
