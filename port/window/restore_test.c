/* While a level loads the window can answer events without a picture.
   A minimized window gets no picture. The next one must fit the display
   that remains and use fresh textures after a device reset. A window
   restored during a frame shows that frame. Only focus and the capture
   setting decide who holds the mouse, even after a click or a move to another scale.
   Run on 64-bit Linux from the root with
   clang --target=x86_64-linux-gnu -O2 -w -Iport/platform port/window/restore_test.c \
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

enum action { minimize, restore, resize, unplug, lost, picture, fullscreen, during_frame,
	other_scale, replace_display, away, back, click, reset_in_frame, uncover_in_frame, minimize_on_return,
	unplug_first, twice, switch_in_frame };
static const char *const names[] = {"minimize", "restore", "resize", "unplug", "reset", "frame", "F11",
	"restore-in-frame", "scale", "replace-display", "away", "back", "click", "reset-in-frame",
	"uncover-in-frame", "F11-then-minimize", "unplug-first", "F11-twice", "F11-in-frame"};

/* The driver refuses one upload. The next poll reports a reset or an uncover. */
static __typeof__(port_library.update_texture) upload;
static int reset_on_upload;
static int refuse_once(void *texture, const struct port_library_rect *rect, const void *pixels, int pitch)
{
	port_library.update_texture = upload;
	if (reset_on_upload)
		queue_event(DEVICE_LOST);
	else
		push_window(EXPOSED);
	return -1;
}

/* Rare case left for a decision
   Steps                                  Why it remains
   F11 unplug replace-display F11         Without SDL's optional display index, the count
                                          cannot distinguish a replacement from no change. */

/* SDL can first learn of the restore when the game polls after drawing. */
static int next_event(union port_library_event *event)
{
	if (!my_event((uint32_t *)event))
		return 0;
	if (event->kind == WINDOW_EVENT && event->window.what == RESTORED)
		library.flags &= ~PORT_LIBRARY_MINIMIZED;
	return 1;
}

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
	int minimized, reset, small, full, lost_display, away;
	int second, both; /* the full-screen window is on the second display; there were two as it began */
};

static int capture, destroyed;

/* Count texture releases across a reset, including the scaling pass. */
static void release_texture(void *texture)
{
	destroyed++;
	my_texture_gone(texture);
}

/* Full screen starts on the second display if there is one. */
static int display_at_entry(void *window)
{
	return library.displays - 1;
}

/* Start each path with focus, both displays and a fresh picture. */
static int reset_desktop(void)
{
	library.density = 1;
	push_focus(1);
	if (!poll_loading(1))
		return 0;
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

/* Compare the actual destination of the texture with a centered 4:3 picture. */
static const char *check_picture(struct desktop *d)
{
	unsigned long before = library.handed;
	int textures = library.textures;
	if (present() != !d->minimized || (library.handed != before) != !d->minimized)
		return "wrong handover";
	if (d->minimized)
		return NULL;
	if (library.textures - destroyed != !!port_library_drawing.frame.texture + !!port_library_drawing.sharp.texture)
		return "kept a replaced texture";
	if (d->reset && library.textures == textures)
		return "reused lost texture";
	d->reset = 0;
	struct port_window_status s;
	port_window_read_status(&s);
	int w = library.width * density(), h = library.height * density();
	if ((int)s.width != w || (int)s.height != h ||
		s.picture_x + s.picture_width > s.width || s.picture_y + s.picture_height > s.height)
		return "picture outside restored window";
	int pw = 3 * w <= 4 * h ? w : (4 * h + 1) / 3;
	int ph = 3 * w <= 4 * h ? (3 * w + 2) / 4 : h;
	if (library.drawn.width != pw || library.drawn.height != ph ||
		library.drawn.x != (w - pw) / 2 || library.drawn.y != (h - ph) / 2)
		return "picture has the wrong size or place";
	return NULL;
}

/* After losing a display the window may need another poll to move. */
static const char *check_restore(struct desktop *d, int shown)
{
	if (!d->full && d->lost_display)
	{
		if (!poll_loading(1) || library.shown == shown)
			return "window did not move on restore";
		d->lost_display = 0;
	}
	return NULL;
}

/* A step with no drawing unless the game hands over a frame. */
static const char *loading_event(struct desktop *d, enum action action)
{
	unsigned long before = library.handed;
	int shown = library.shown;
	switch (action)
	{
	case twice:
		tap(KEY_F11);
		tap(KEY_F11);
		break;
	case click:
		push_button(1, 1);
		push_button(1, 0);
		break;
	case back: case away:
		if (!d->minimized)
		{
			d->away = action == away;
			push_focus(!d->away);
		}
		break;
	case other_scale:
		library.density = 3 - library.density;
		push_window(SIZE_CHANGED);
		break;
	case replace_display:
		if (library.displays == 1)
		{
			library.displays = 2;
			queue_event(DISPLAY_EVENT)[EVENT_SUBTYPE] = 2; /* connected */
		}
		break;
	case minimize_on_return:
		if (!d->full || d->away)
			break;
		tap(KEY_F11);
		if (!poll_loading(1))
			return "could not leave full screen";
		d->full = 0;
		/* The player minimizes before the desktop finishes the move. */
		/* fall through */
	case minimize:
		d->away = 1;
		push_focus(0);
		library.flags |= PORT_LIBRARY_MINIMIZED;
		push_window(MINIMIZED);
		d->minimized = 1;
		break;
	case during_frame:
	{
		if (d->minimized)
		{
			push_window(RESTORED);
			d->minimized = 0;
		}
		const char *fault = check_picture(d);
		return fault ? fault : check_restore(d, shown);
	}
	case restore:
		push_window(RESTORED);
		d->minimized = 0;
		break;
	case resize:
		if (!d->full && !d->minimized)
		{
			d->small = !d->small;
			tell_new_size(d->small ? 41 : WIDTH, d->small ? 27 : HEIGHT);
		}
		break;
	case unplug: case unplug_first:
	{
		int gone = action == unplug; /* the second display, or the first */
		if (library.displays == 1)
			break;
		if (d->full && d->second == gone && !d->lost_display)
			d->lost_display = gone ? 1 : 2; /* 2: as the first display */
		d->second = 0; /* the one that stays is the first now */
		library.displays = 1;
		uint32_t *event = queue_event(DISPLAY_EVENT);
		event[2] = gone;
		event[EVENT_SUBTYPE] = DISPLAY_DISCONNECTED;
		break;
	}
	case reset_in_frame: case uncover_in_frame:
		if (d->minimized)
			break;
		upload = port_library.update_texture;
		port_library.update_texture = refuse_once;
		reset_on_upload = action == reset_in_frame;
		d->reset |= reset_on_upload;
		return check_picture(d);
	case lost:
		d->reset = 1;
		queue_event(DEVICE_LOST);
		break;
	case fullscreen: case switch_in_frame:
		if (!d->away)
		{
			tap(KEY_F11);
			if (action == switch_in_frame)
			{
				if (!present() || library.handed != before + 2)
					return "missing redraw";
				before = library.handed;
				d->reset = 0;
			}
			d->full = !d->full;
			d->second = d->both = d->full && library.displays == 2;
		}
		break;
	case picture:
		return check_picture(d);
	}
	int toggled = (action == fullscreen || action == switch_in_frame) && !d->away;
	if (!poll_loading(toggled ? 2 : 1))
		return "unanswered events during load";
	if (d->minimized && library.shown != shown)
		return "window shown while minimized";
	if (toggled)
	{
		if (!d->full && d->lost_display && library.shown == shown)
			return "window never moved to a remaining display";
		d->lost_display = 0;
	}
	if (library.handed != before || !!(library.flags & FLAG_FULL) != d->full)
		return "unexpected change during load";
	return action == restore ? check_restore(d, shown) : NULL;
}

/* Replay one path. The search expands each new state below the depth limit. */
static const char *replay(struct path p, unsigned *key)
{
	struct desktop d = {0};
	if (!reset_desktop())
		return "could not restore the starting desktop";
	if (library.captured != capture)
		return "wrong initial mouse capture";
	for (int i = 0; i < p.length; i++)
	{
		const char *fault = loading_event(&d, p.steps[i]);
		if (fault)
			return fault;
		if (library.captured != (capture && !d.away))
			return "mouse capture disagrees with focus and setting";
		if (library.saver != d.away)
			return "Wayland display cannot rest without focus";
	}
	*key = d.minimized + 2 * d.reset + 4 * d.small + 8 * d.full + 16 * (library.displays == 1)
		+ 32 * port_library_drawing.lost + 64 * (d.lost_display == 1) + 128 * (library.density == 2)
		+ 256 * d.away + 512 * (d.full && d.second) + 1024 * (d.full && d.both)
		+ 2048 * (d.lost_display == 2);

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
	setenv("HALO2_PORT_WINDOW_CAPTURE", "0", 1);
	if (!present() || !port_window_library_renderer())
		return 2;
	struct port_window_status initial;
	port_window_read_status(&initial);
	if (!initial.focused)
	{
		puts("no focus at open");
		return 1;
	}
	port_library.destroy_texture = release_texture;
	port_library.next_event = next_event;
	/* A restore may be the only event between the skipped drawing
	   and a second chance to show this frame. */
	library.flags |= PORT_LIBRARY_MINIMIZED;
	push_window(RESTORED);
	if (!present())
	{
		puts("no redraw on restore");
		return 1;
	}
	port_library.window_display = display_at_entry;
	if (search(names, sizeof names / sizeof *names, 10, replay))
		return 1;
	setenv("HALO2_PORT_WINDOW_CAPTURE", "1", 1);
	port_window_player_ask();
	capture = 1;
	/* The same focus and click rules apply in the game's menus. */
	port_window_report_input_mode(0, 1);
	if (search(names, sizeof names / sizeof *names, 10, replay))
		return 1;
	if (!reset_desktop() || !library.captured)
		return 2;
	push_window(WINDOW_CLOSE);
	present();
	if (interrupts != 1 || library.captured)
	{
		puts("window still active or mouse held after close");
		return 1;
	}
	return 0;
}
