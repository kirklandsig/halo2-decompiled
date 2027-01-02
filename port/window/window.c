/* port/window/window.c: the port's window on every system, from the first frame to
   the close. Each other subject has a file of its own (README.md names them),
   and README.md says what a player sees of all of it.

   The graphics device hands frames in memory to port_window_present (window.h)
   or, with a color curve on Android, to port_android_present.
   If enabled, the first valid one starts the system's backend (window_backend.h).
   Linux and macOS use window_library.c, Windows uses window_system.c and Android
   supplies its own window. If opening fails, the run goes on or ends, as
   port_host_player_no_window decides. By default Windows continues. Linux ends the run
   if the program keeps its own log or holds its output in memory.
   HALO2_PORT_WINDOW_NEEDED overrides these defaults.

   Threads. The presenting thread takes the events at frames and before the game's
   reads on that thread. A read on another thread uses the events taken so far.
   On Windows the window normally has a thread of its own (window_system.c,
   HALO2_PORT_WINDOW_THREAD), and its events come from there as they happen. */

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <pthread.h> /* on Windows the runtime's host layer (port/runtime/windows) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "window_parts.h"
#include "../runtime/host_faults.h"
#include "../runtime/host_player.h"

/* player.c's; null in a program that supplies no such call */
extern __typeof__(port_host_player_no_window) port_host_player_no_window __attribute__((weak));

/* port_window_answer takes the events at most this often (seconds) */
#define PORT_WINDOW_ANSWER_EVERY 0.050
/* the limit on each window dimension when reducing the scale, in window units.
   The scale stops at 1 even if the window is still larger. */
#define PORT_WINDOW_LARGEST 8192
/* the largest scale that can be asked for or chosen */
#define PORT_WINDOW_SCALE_MOST 16
/* so many of the last notes are known again */
#define PORT_WINDOW_NOTES 32

/* ---- settings ---- */

const char *port_window_setting(const char *name)
{
	const char *value = getenv(name);
	return value && *value ? value : NULL;
}

int port_window_setting_is_on(const char *name, const char *otherwise)
{
	const char *value = port_window_setting(name);
	char note[160];
	if (value && strcmp(value, "0") != 0 && strcmp(value, "1") != 0)
	{
		snprintf(note, sizeof(note), "%s is not 0 or 1; %s", name, otherwise);
		port_window_note(note);
	}
	return value && strcmp(value, "1") == 0;
}

/* ---- notes ---- */

static pthread_mutex_t port_window_note_lock = PTHREAD_MUTEX_INITIALIZER;

/* Prints a note unless its text matches one of the last PORT_WINDOW_NOTES notes
   printed. A map can produce any number of notes. Keeping the most recent ones
   lets the window suppress a warning that comes up every frame after that. */
void port_window_note(const char *text)
{
	static char *said[PORT_WINDOW_NOTES];
	static unsigned count;
	unsigned i;
	int again = 0;
	pthread_mutex_lock(&port_window_note_lock);
	for (i = 0; i < PORT_WINDOW_NOTES && said[i]; i++)
		again |= strcmp(said[i], text) == 0;
	if (!again)
	{
		free(said[count % PORT_WINDOW_NOTES]);
		said[count++ % PORT_WINDOW_NOTES] = strdup(text);
	}
	pthread_mutex_unlock(&port_window_note_lock);
	if (!again)
	{
		fprintf(stderr, "port window: %s\n", text);
		fflush(stderr);
	}
}

/* ---- the state ---- */

#ifdef _WIN32
typedef unsigned long port_window_thread;
static port_window_thread port_window_this_thread(void)
{
	return port_host_thread_id();
}
static int port_window_same_thread(port_window_thread a, port_window_thread b)
{
	return a == b;
}
#else
typedef pthread_t port_window_thread;
static port_window_thread port_window_this_thread(void)
{
	return pthread_self();
}
static int port_window_same_thread(port_window_thread a, port_window_thread b)
{
	return pthread_equal(a, b);
}
#endif

static pthread_mutex_t port_window_lock = PTHREAD_MUTEX_INITIALIZER;

static struct
{
	/* the settings are read; a window is wanted; what became of it (PORT_WINDOW_OFF and
	   its neighbors, window.h) */
	int asked, wanted, state;
	const struct port_window_backend *backend;
	port_window_thread thread; /* the one that presents */
	char describe[96];         /* the backend's words for the way it draws */
	double opened_at;
	/* the window's size in frames, and whether it is to be the largest that fits (auto).
	   For the opening: the first frame's size, and the free room the backend told (0: not
	   known) */
	unsigned scale;
	int scale_auto;
	unsigned opening_width, opening_height, free_width, free_height;
	/* the frame size used to track window resizing, and the last picture's place */
	unsigned frame_width, frame_height;
	struct port_window_picture picture;
	/* what this program last switched to (the desktop may have switched the window since: is_full in
	   window_backend.h), and whether the settings ask for full screen from the first frame */
	int fullscreen, fullscreen_at_start;
	/* the window changed or was uncovered: the frame is to be shown again */
	int redraw;
	/* HALO2_PORT_WINDOW_VSYNC: the wait for the display's refresh asked for; whether the
	   renderer accepts the wait, and the rate in hertz it told (0: not known) */
	int refresh_wanted, refresh_wait, refresh_hertz;
	/* Whether a gamepad read handled events since the last frame, and the time of
	   the last pass through port_window_events, even if it skipped the backend's pump. */
	int read_took;
	double pumped_at;
	/* the close hid the window (the backend said so) */
	int hidden_at_close;
} port_window;

/* 1 while the window is open: set and cleared with the state, under the lock, and read by
   port_window_answer without it. So with no window (off, failed, closed) an answer costs one
   load, no clock read and no lock */
static int port_window_answerable;

double port_window_clock(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (double)now.tv_sec + (double)now.tv_nsec * 1e-9;
}

#ifdef __APPLE__
int port_window_devices_changed(const char *folder)
{
	return 0; /* a Mac has no such folder, and names a file's time otherwise */
}
#else
int port_window_devices_changed(const char *folder)
{
	static struct timespec seen;
	struct stat now;
	int changed;
	if (stat(folder, &now) != 0)
		return 0;
	changed = now.st_mtim.tv_sec != seen.tv_sec || now.st_mtim.tv_nsec != seen.tv_nsec;
	seen = now.st_mtim;
	return changed;
}
#endif

const struct port_window_backend *port_window_backend_used(void)
{
	return port_window.backend;
}

static int port_window_state(void)
{
	int state;
	pthread_mutex_lock(&port_window_lock);
	state = port_window.state;
	pthread_mutex_unlock(&port_window_lock);
	return state;
}

/* ---- full screen ---- */

static void port_window_fullscreen(int on)
{
	const int done = port_window.backend->fullscreen(on);
	if (!done)
	{
		port_window_note(on ? "full screen cannot be had here; the window stays as it is. Maximize it instead" :
			"full screen cannot be left here");
		return;
	}
	port_window_count_switch();
	pthread_mutex_lock(&port_window_lock);
	port_window.fullscreen = on;
	port_window.redraw = 1;
	pthread_mutex_unlock(&port_window_lock);
}

/* Switches to full screen or back if the last keys asked for it, once each time. An even
   number of presses in one turn of the events leaves the window as it was. The desktop may
   have switched the window itself since the last time, so the backend is asked how it is
   (is_full). Where it has no such call, what this program last switched to counts.

   On Windows the presenting thread and the window's own both come here. One of them
   switches. It also takes a press that comes meanwhile, since only it knows how its own
   switch ended. */
void port_window_on_switch(void)
{
	static int switching;
	int goes;
	pthread_mutex_lock(&port_window_lock);
	goes = port_window.state == PORT_WINDOW_OPEN && !switching;
	switching |= goes;
	pthread_mutex_unlock(&port_window_lock);
	if (!goes)
		return;
	while (port_window_player_switches() % 2 != 0)
		port_window_fullscreen(!(port_window.backend->is_full ? port_window.backend->is_full() : port_window.fullscreen));
	pthread_mutex_lock(&port_window_lock);
	switching = 0;
	pthread_mutex_unlock(&port_window_lock);
}

/* ---- the events ---- */

/* Handles system events and script steps at SOURCE (PORT_WINDOW_AT_..., window.h),
   then updates the player's controls.

   If a gamepad read handles events since the last frame, the next frame can skip
   the backend's pump when the backend says it would take no messages. The queue
   may be empty, or the window's own thread may handle the messages. The next
   read can check again within the next frame (docs/scripts_and_counts.md,
   "Where the events' time goes"). The frame still samples mouse speed
   if enough time has passed since the last sample. */
static void port_window_events(int source)
{
	int pump = 1;
	double now, state_from;
	port_window_count_source(source);
	if (source == PORT_WINDOW_AT_FRAME && port_window.read_took && port_window.backend->waiting)
	{
		const double asked = port_window_clock();
		pump = port_window.backend->waiting();
		port_window_count_part(source, PORT_WINDOW_EVENT_EMPTY, port_window_clock() - asked);
	}
	if (source != PORT_WINDOW_AT_ANSWER)
		port_window.read_took = source == PORT_WINDOW_AT_READ;
	if (pump)
		port_window.backend->pump();
	now = state_from = port_window_clock();
	if (pump)
		port_window_count_taking(source, now);
	else
		port_window_count_left_to_read();
	/* the script's steps come after the system's own events, through the same calls. When
	   speed is sampled, it uses the script's timestamp so a delay between the two
	   does not change the speed */
	if (port_window_state() != PORT_WINDOW_CLOSED && port_window_script_run(now - port_window.opened_at, port_window_reads()))
		state_from = port_window_clock();
	port_window_player_taken(source, now);
	port_window_count_part(source, PORT_WINDOW_EVENT_STATE, port_window_clock() - state_from);
	pthread_mutex_lock(&port_window_lock);
	port_window.pumped_at = now;
	pthread_mutex_unlock(&port_window_lock);
	port_window_on_switch();
}

/* whether this thread is the one that presents, and its window is open */
static int port_window_presents_here(void)
{
	int here;
	pthread_mutex_lock(&port_window_lock);
	here = port_window.state == PORT_WINDOW_OPEN && port_window_same_thread(port_window.thread, port_window_this_thread());
	pthread_mutex_unlock(&port_window_lock);
	return here;
}

void PORT_HOST_CALL port_window_before_read(int port)
{
	const double began = port_window_clock();
	double giving, ended;
	(void)port; /* the window's: the call is kept for that one alone */
	if (port_window_presents_here())
		port_window_events(PORT_WINDOW_AT_READ);
	giving = port_window_clock();
	port_window_player_read();
	ended = port_window_clock();
	port_window_count_part(PORT_WINDOW_AT_READ, PORT_WINDOW_EVENT_STATE, ended - giving);
	port_window_count_read(ended - began);
}

void port_window_on_resize(void)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.redraw = 1;
	pthread_mutex_unlock(&port_window_lock);
}

void port_window_on_refit(void)
{
	port_window_count_refit();
	port_window_on_resize();
}

void port_window_on_loop(int begins)
{
	port_window_all_up();
	port_window_count_loop(begins);
}

/* ---- the close ---- */

#ifdef _WIN32
static const char port_window_closed_line[] = "port window: the window was closed; the program ends through exit, as at Ctrl+C\n";
#else
static const char port_window_closed_line[] = "port window: the window was closed; the program ends as at Ctrl+C (the interrupt signal)\n";
#endif

/* Closes the window and asks the runtime to end the run through port_host_interrupt
   (host_faults.h). On Linux the handler in port/link/time_limit.c
   normally asks a separate thread to call exit. With the default signal action,
   the interrupt ends the program without running exit handlers.
   On Windows a separate thread normally calls exit while the game's threads continue.
   If that thread cannot start, the calling thread calls exit.

   The program may therefore keep running for a while. First release the mouse,
   ask the backend to hide the window and leave its gamepad plugged in with nothing
   held for the game's remaining reads. An event batch already in progress can
   continue. Later calls to present a frame or answer events return immediately. */
void port_window_end(void)
{
	int hidden, closed;
	pthread_mutex_lock(&port_window_lock);
	closed = port_window.state == PORT_WINDOW_CLOSED;
	port_window.state = PORT_WINDOW_CLOSED;
	__atomic_store_n(&port_window_answerable, 0, __ATOMIC_RELEASE);
	pthread_mutex_unlock(&port_window_lock);
	if (closed)
		return;
	port_window_player_end();
	hidden = port_window.backend->hide();
	pthread_mutex_lock(&port_window_lock);
	port_window.hidden_at_close = hidden;
	pthread_mutex_unlock(&port_window_lock);
	fputs(port_window_closed_line, stderr);
	fflush(stderr);
	port_host_interrupt();
}

/* Handles the player's request to close the window. It ends the run unless window_room.c
   asks it to wait while the game leaves a solo campaign level to save it or leaves a
   session to tell the other machines (docs/closing.md, "Closed in a campaign level"). */
void port_window_on_close(void)
{
	if (!port_window_close_waits(port_window_clock()))
		port_window_end();
}

/* ---- the wait for the display's refresh (HALO2_PORT_WINDOW_VSYNC) ---- */

int port_window_refresh_wanted(void)
{
	return port_window.refresh_wanted;
}

void port_window_on_refresh_wait(int waits, int hertz)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.refresh_wait = waits ? 1 : 0;
	port_window.refresh_hertz = waits && hertz > 0 ? hertz : 0;
	pthread_mutex_unlock(&port_window_lock);
}

/* ---- opening ---- */

/* Reads the initial scale setting. A value of auto leaves the choice of scale
   to port_window_first_size, when the backend knows the available space. */
static void port_window_ask_scale(void)
{
	const char *value = port_window_setting("HALO2_PORT_WINDOW_SCALE");
	char *end;
	port_window.scale = 1;
	port_window.scale_auto = value && strcmp(value, "auto") == 0;
	if (value && !port_window.scale_auto)
	{
		const long scale = strtol(value, &end, 10);
		if (*end || scale < 1 || scale > PORT_WINDOW_SCALE_MOST)
			port_window_note("HALO2_PORT_WINDOW_SCALE is not auto or a whole number from 1 to 16; the scale is 1");
		else
			port_window.scale = (unsigned)scale;
	}
}

#ifdef __ANDROID__ /* On unless turned off (README.md). */
static int port_window_enabled(const char *value) { return !value || strcmp(value, "0") != 0; }
#else
static int port_window_enabled(const char *value) { return value && strcmp(value, "1") == 0; }
#endif

/* the settings, read once */
static void port_window_ask(void)
{
	const char *wanted, *fullscreen;
	if (port_window.asked)
		return;
	wanted = port_window_setting("HALO2_PORT_WINDOW");
	port_window.asked = 1;
	port_window.wanted = port_window_enabled(wanted);
	port_window_ask_scale();
	fullscreen = port_window_setting("HALO2_PORT_WINDOW_FULLSCREEN");
	port_window.fullscreen_at_start = fullscreen && strcmp(fullscreen, "1") == 0;
	port_window_draw_ask();
	port_window_player_ask();
	port_window.refresh_wanted = port_window_setting_is_on("HALO2_PORT_WINDOW_VSYNC", "no wait for the display's refresh");
	port_window_title_ask();
	port_window_counts_ask();
}

int PORT_WINDOW_CALL port_window_wanted(void)
{
	int wanted;
	pthread_mutex_lock(&port_window_lock);
	port_window_ask();
	wanted = port_window.wanted && (port_window.state == PORT_WINDOW_OFF || port_window.state == PORT_WINDOW_OPEN);
	pthread_mutex_unlock(&port_window_lock);
	return wanted;
}

/* Reduce the scale until the window fits both limits or reaches scale 1, and give the resulting inside size. */
static void port_window_limit_scale(unsigned frame_width, unsigned frame_height, unsigned max_width, unsigned max_height,
	unsigned *width, unsigned *height)
{
	for (;;)
	{
		port_window_natural_size(frame_width, frame_height, port_window.scale, width, height);
		if (port_window.scale <= 1 || (*width <= max_width && *height <= max_height))
			return;
		port_window.scale--;
	}
}

/* Computes the window's first inside size from the frame height, the scale and
   the picture's shape. With auto, choose the largest scale up to PORT_WINDOW_SCALE_MOST
   that fits the available display space. Use 1 if none fits or the space is unknown.
   For either setting, reduce the scale until both dimensions fit within
   PORT_WINDOW_LARGEST window units or the scale reaches 1. */
void port_window_first_size(unsigned free_width, unsigned free_height, unsigned *width, unsigned *height)
{
	unsigned max_width = PORT_WINDOW_LARGEST, max_height = PORT_WINDOW_LARGEST;
	pthread_mutex_lock(&port_window_lock);
	port_window.free_width = free_width;
	port_window.free_height = free_height;
	if (port_window.scale_auto)
	{
		port_window.scale = free_width && free_height ? PORT_WINDOW_SCALE_MOST : 1;
		if (free_width < max_width)
			max_width = free_width;
		if (free_height < max_height)
			max_height = free_height;
	}
	port_window_limit_scale(port_window.opening_width, port_window.opening_height, max_width, max_height, width, height);
	pthread_mutex_unlock(&port_window_lock);
}

/* The window's state at the first frame, for a script that runs the game and cannot read
   its standard error meanwhile: the file that HALO2_PORT_WINDOW_STATE_FILE names, which
   demo.py sets (docs/demo.md, "Whether the window opened"). It gets one line, "open: " and
   the opening line's words, or "none: " and why there is no window */
static void port_window_state_write(const char *kind, const char *text)
{
	const char *name = port_window_setting("HALO2_PORT_WINDOW_STATE_FILE");
	FILE *file;
	int written;
	if (!name)
		return;
	file = fopen(name, "w");
	written = file != NULL && fprintf(file, "%s: %s\n", kind, text) > 0;
	if (file && fclose(file) != 0)
		written = 0;
	if (!written)
		port_window_note("the file HALO2_PORT_WINDOW_STATE_FILE names could not be written; the window's state is "
			"on the standard error alone");
}

/* Windows uses its own calls regardless of the setting. Elsewhere, reject
   "system" with 0 and a reason in WHY. Use SDL or the Android app otherwise. */
#ifdef _WIN32
static int port_window_choose_backend(const char *library, int system, char *why, size_t room)
{
	(void)why;
	(void)room;
	if (library && !system)
		port_window_note("HALO2_PORT_WINDOW_LIBRARY is for Linux; here Windows's own calls open the window");
	port_window.backend = &port_window_system_backend;
	return 1;
}
#else
static int port_window_choose_backend(const char *library, int system, char *why, size_t room)
{
	(void)library;
	if (system)
	{
		snprintf(why, room, "HALO2_PORT_WINDOW_LIBRARY=system is for Windows alone");
		return 0;
	}
	port_window.backend = &port_window_library_backend;
	return 1;
}
#endif

/* the system's backend opens the window; 0 with WHY it cannot */
static int port_window_open_backend(char *why, size_t room)
{
	const char *library = port_window_setting("HALO2_PORT_WINDOW_LIBRARY");
	const int system = library && strcmp(library, "system") == 0;
	why[0] = 0;
	if (!port_window_choose_backend(library, system, why, room))
		return 0;
	if (port_window.backend->open(why, room))
		return 1;
	if (!why[0])
		snprintf(why, room, "no reason given");
	return 0;
}

/* there is no window, or none that anybody sees: the script that reads the state is told so,
   and the player. The runtime decides whether to end the game here (host_player.h) */
static void port_window_no_window(const char *why)
{
	port_window_state_write("none", why);
	if (port_host_player_no_window)
		port_host_player_no_window(why);
}

/* the opening line: size and what draws it, with the map and port on desktops */
#ifdef __ANDROID__
static void port_window_opening_line(char *text, size_t size)
{
	snprintf(text, size, "%u x %u, %s", port_window.frame_width, port_window.frame_height, port_window.describe);
}
#else
static void port_window_opening_line(char *text, size_t size)
{
	const struct port_window_picture *picture = &port_window.picture;
	char room[120] = "", filter[32] = "", refresh[64] = "", player[240];
	if (port_window.scale_auto && port_window.free_width && port_window.free_height)
		snprintf(room, sizeof(room), ", the largest that fits the display's free %u x %u", port_window.free_width,
			port_window.free_height);
	else if (port_window.scale_auto)
		snprintf(room, sizeof(room), ", as the display's free room is not known");
	if (strcmp(port_window_filter_name(), "nearest") != 0)
		snprintf(filter, sizeof(filter), ", filter %s", port_window_filter_name());
	/* (asked for and not had: the backend said why) */
	if (port_window.refresh_wait && port_window.refresh_hertz)
		snprintf(refresh, sizeof(refresh), ", waiting for the display's refresh (%d Hz)", port_window.refresh_hertz);
	else if (port_window.refresh_wait)
		snprintf(refresh, sizeof(refresh), ", waiting for the display's refresh");
	port_window_player_words(player, sizeof(player));
	snprintf(text, size, "%u x %u (scale %u%s%s), %s%s%s%s; %s", picture->area_width, picture->area_height,
		port_window.scale, room, port_window.fullscreen_at_start ? ", full screen next" : "", port_window.describe, filter,
		refresh, port_window_title_has_rate() ? ", the game's frame rate in its title" : "", player);
}
#endif

/* Opens the backend for the first frame, sets up the picture and player controls,
   and reports the result. Returns 1 if the backend opens, even if its window is
   off screen. Returns 0 if the backend fails to open. */
static int port_window_open(unsigned width, unsigned height)
{
	char why[400], text[480];
	const char *unseen = NULL;
	unsigned window_width, window_height;
	port_window.opening_width = width;
	port_window.opening_height = height;
	if (!port_window_open_backend(why, sizeof(why)))
	{
		snprintf(text, sizeof(text), "no window (%s)", why);
		port_window_note(text);
		port_window_no_window(why);
		return 0;
	}
#ifndef _WIN32
	/* a window nobody can see is none to a player; a test's run goes on */
	unseen = port_host_player_no_window ? port_window_library_unseen() : NULL;
	if (unseen)
	{
		snprintf(why, sizeof(why), "no display: the window library can only draw unseen here (its driver \"%s\")", unseen);
		port_window_no_window(why);
	}
#endif
	/* with the lock, as another thread may read the status */
	pthread_mutex_lock(&port_window_lock);
	port_window.frame_width = width;
	port_window.frame_height = height;
	port_window_natural_size(width, height, port_window.scale, &window_width, &window_height);
	port_window_fit(width, height, window_width, window_height, &port_window.picture);
	port_window.thread = port_window_this_thread();
	port_window.backend->describe(port_window.describe, sizeof(port_window.describe));
	pthread_mutex_unlock(&port_window_lock);
	port_window_player_open();
	port_window_opening_line(text, sizeof(text));
	port_window_note(text);
	if (!unseen)
		port_window_state_write("open", text);
	return 1;
}

/* ---- the frame ---- */

/* Starts the window on the first frame and records whether it opens.
   Returns 0 if opening fails or the window closes during startup.
   On success, sets the initial focus and full-screen state, starts the
   timing and title updates, and returns 1. */
static int port_window_begin(unsigned width, unsigned height)
{
	const double began = port_window_clock();
	int opened = port_window_open(width, height), focused = 0;
	pthread_mutex_lock(&port_window_lock);
	if (port_window.state == PORT_WINDOW_CLOSED)
		opened = 0; /* closed while it opened */
	else
		port_window.state = opened ? PORT_WINDOW_OPEN : PORT_WINDOW_FAILED;
	__atomic_store_n(&port_window_answerable, opened, __ATOMIC_RELEASE);
	pthread_mutex_unlock(&port_window_lock);
	if (!opened)
		return 0;
	/* asked again after each answer is passed on: on the window's own thread the focus
	   may have gone or come meanwhile */
	while (!port_window.backend->query_focus() != !focused)
		port_window_on_focus(focused = !focused);
	if (port_window.fullscreen_at_start)
		port_window_fullscreen(1);
	port_window.opened_at = port_window_clock();
	port_window_count_opened(port_window.opened_at - began, port_window.opened_at);
	port_window_title_opened(port_window.opened_at);
	return 1;
}

/* a frame of another size than the last: the window follows while it still has the size the
   frames gave it, unless the program's full-screen flag is set (the picture
   is fitted there instead) */
static void port_window_follow(unsigned width, unsigned height)
{
	unsigned old_width, old_height, new_width, new_height, now_width = 0, now_height = 0;
	port_window_natural_size(port_window.frame_width, port_window.frame_height, port_window.scale, &old_width, &old_height);
	port_window.backend->size(&now_width, &now_height);
	if (!port_window.fullscreen && now_width == old_width && now_height == old_height)
	{
		pthread_mutex_lock(&port_window_lock);
		port_window_limit_scale(width, height, PORT_WINDOW_LARGEST, PORT_WINDOW_LARGEST, &new_width, &new_height);
		pthread_mutex_unlock(&port_window_lock);
		if (new_width != old_width || new_height != old_height)
			port_window.backend->resize(new_width, new_height);
	}
	/* Outside full screen, a window with no inside size now (minimized on Windows)
	   cannot say whether its size matched the old frame. Keep the old frame size
	   so the next frame of a different size checks again. */
	if (port_window.fullscreen || (now_width && now_height))
	{
		pthread_mutex_lock(&port_window_lock);
		port_window.frame_width = width;
		port_window.frame_height = height;
		pthread_mutex_unlock(&port_window_lock);
	}
}

/* whether the window changed since this was last asked, or a part of it was uncovered */
static int port_window_changed(void)
{
	int changed;
	pthread_mutex_lock(&port_window_lock);
	changed = port_window.redraw;
	port_window.redraw = 0;
	pthread_mutex_unlock(&port_window_lock);
	return changed;
}

static int port_window_show_frame(const struct port_window_frame *frame, struct port_window_picture *picture)
{
#if defined(PORT_ANDROID_APP) || defined(PORT_ANDROID_TEST)
	if (frame->curve)
		return port_android_window_show(frame->pixels, frame->width, frame->height, frame->pitch, picture, frame->curve);
#endif
	return port_window.backend->show(frame->pixels, frame->width, frame->height, frame->pitch, picture);
}

/* a frame shown in the open window, and what goes with it: the events, the title and the
   counts. 1 if the last drawing attempt succeeded */
static int port_window_frame(const struct port_window_frame *frame)
{
	struct port_window_picture picture;
	const double began = port_window_clock();
	double shown_at, events_over, shown_again = 0;
	int shown = port_window_show_frame(frame, &picture), closed, again, fullscreen;
	shown_at = port_window_clock();
	port_window_events(PORT_WINDOW_AT_FRAME);
	/* closed in these events: no new title or second showing of the frame */
	closed = port_window_state() == PORT_WINDOW_CLOSED;
	if (!closed)
		port_window_title_frame(frame, shown_at);
	events_over = port_window_clock();
	/* the window's size changed in these events (the player, or the full-screen key), or a
	   part of it was uncovered: the same frame again, so the window does not wait for the
	   next one */
	/* A restore or a device reset can make a failed first attempt worth retrying. */
	again = port_window_changed() && !closed;
	if (again)
	{
		shown = port_window_show_frame(frame, &picture);
		shown_again = port_window_clock() - events_over;
	}
	port_window_count_frame(shown, again, shown_at - began + shown_again, events_over - shown_at);
	if (shown)
	{
		pthread_mutex_lock(&port_window_lock);
		port_window.picture = picture;
		fullscreen = port_window.fullscreen;
		pthread_mutex_unlock(&port_window_lock);
		port_window_counts_lines(frame, &picture, fullscreen);
	}
	if (!closed)
		port_window_room_step(events_over + shown_again);
	return shown;
}

static int port_window_present_frame(const struct port_window_frame *frame, unsigned format)
{
	const unsigned width = frame->width, height = frame->height;
	int state;
	if (!port_window_wanted())
		return 0;
	if (format != PORT_WINDOW_FORMAT_LINEAR_ARGB8888 && format != PORT_WINDOW_FORMAT_LINEAR_XRGB8888)
	{
		port_window_note("a frame of a format the window does not show (only the device's linear 32-bit color "
			"formats) was left out");
		return 0;
	}
	if (!frame->pixels || !width || !height || width > PORT_WINDOW_LARGEST || height > PORT_WINDOW_LARGEST ||
		frame->pitch < width * 4)
		return 0;
	state = port_window_state();
	if (state == PORT_WINDOW_OFF)
	{
		if (!port_window_begin(width, height))
			return 0;
	}
	else if (state != PORT_WINDOW_OPEN)
		return 0;
	if (width != port_window.frame_width || height != port_window.frame_height)
		port_window_follow(width, height);
	return port_window_frame(frame);
}

int PORT_WINDOW_CALL port_window_present(const void *pixels, unsigned width, unsigned height, unsigned pitch,
	unsigned format)
{
	const struct port_window_frame frame = {.pixels = pixels, .width = width, .height = height, .pitch = pitch};
	return port_window_present_frame(&frame, format);
}

#if defined(PORT_ANDROID_APP) || defined(PORT_ANDROID_TEST)
int port_android_present(const void *pixels, unsigned width, unsigned height, unsigned pitch,
	unsigned format, const struct port_curve *curve)
{
	const struct port_window_frame frame = {pixels, width, height, pitch, curve};
	return port_window_present_frame(&frame, format);
}
#endif

int PORT_WINDOW_CALL port_window_answer(void)
{
	double began;
	int early;
	if (!__atomic_load_n(&port_window_answerable, __ATOMIC_ACQUIRE))
		return 0;
	began = port_window_clock();
	pthread_mutex_lock(&port_window_lock);
	early = began - port_window.pumped_at < PORT_WINDOW_ANSWER_EVERY;
	pthread_mutex_unlock(&port_window_lock);
	if (early || !port_window_presents_here())
		return 0;
	port_window_events(PORT_WINDOW_AT_ANSWER);
	if (port_window_state() != PORT_WINDOW_CLOSED)
		port_window_title_answer();
	port_window_count_answer(port_window_clock() - began);
	return 1;
}

/* ---- the status ---- */

void PORT_WINDOW_CALL port_window_read_status(struct port_window_status *status)
{
	struct port_window_script_counts script;
	memset(status, 0, sizeof(*status));
	pthread_mutex_lock(&port_window_lock);
	port_window_ask();
	status->state = port_window.state;
	status->scale = port_window.scale;
	status->width = port_window.picture.area_width;
	status->height = port_window.picture.area_height;
	status->frame_width = port_window.frame_width;
	status->frame_height = port_window.frame_height;
	status->picture_x = port_window.picture.x;
	status->picture_y = port_window.picture.y;
	status->picture_width = port_window.picture.width;
	status->picture_height = port_window.picture.height;
	status->fullscreen = port_window.fullscreen;
	status->refresh_wait = port_window.refresh_wait;
	status->refresh_hertz = port_window.refresh_hertz;
	status->hidden_at_close = port_window.hidden_at_close;
	snprintf(status->backend, sizeof(status->backend), "%s", port_window.describe);
	pthread_mutex_unlock(&port_window_lock);
	if (status->state == PORT_WINDOW_OPEN || status->state == PORT_WINDOW_CLOSED)
		status->window_id = port_window.backend->window_id();
	port_window_player_status(status);
	port_window_title_status(status);
	port_window_counts_status(status);
	port_window_script_counts(&script);
	status->key_script_steps = script.steps;
	status->key_script_made = script.made;
	status->key_script_refused = script.refused;
}
