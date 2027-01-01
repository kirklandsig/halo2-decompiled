/* port/window/window_parts.h: what window.c shares with the files that have one
   subject each: window_player.c (the player's keyboard and mouse as a gamepad),
   window_map.c (which key drives what on it), window_script.c (keys played by a
   script), window_draw.c (the picture's place and its drawing), window_title.c
   (what the title says) and window_counts.c (what the window did and cost). What
   the ways of making a window need as well is in window_backend.h.

   The script shares its counts by atomic operations. A file with a lock of its
   own takes no other of the window's but the notes' while it holds that one. */
#ifndef PORT_WINDOW_PARTS_H
#define PORT_WINDOW_PARTS_H

#include "window_backend.h"
#if defined(PORT_ANDROID_APP) || defined(PORT_ANDROID_TEST)
#include "../android/host/screen.h"
#endif
#include "../runtime/host_input.h"

/* Returns the backend that makes the window here (window.c). It is NULL until
   window.c selects a backend. It stays set even if the backend fails to open. */
const struct port_window_backend *port_window_backend_used(void);

/* a frame on its way into the window */
struct port_window_frame
{
	const unsigned char *pixels; /* blue, green, red and a fourth byte that is not shown */
	unsigned width, height, pitch;
#if defined(PORT_ANDROID_APP) || defined(PORT_ANDROID_TEST)
	const struct port_curve *curve;
#endif
};

/* The title's black test and the optional checksum see the same colors
   even when the window applies the curve during upload. */
static inline unsigned port_window_rgb(const struct port_window_frame *frame, const unsigned char *pixel)
{
#if defined(PORT_ANDROID_APP) || defined(PORT_ANDROID_TEST)
	const struct port_curve *curve = frame->curve;
	if (curve)
		return port_curve_rgb(curve, pixel);
#else
	(void)frame;
#endif
	return pixel[0] | pixel[1] << 8 | pixel[2] << 16;
}

/* whether a setting that takes 0 or 1 is on. Any other word gets a line in the
   log, which ends with what is so then (OTHERWISE), and counts as 0 */
int port_window_setting_is_on(const char *name, const char *otherwise);

/* ---- the picture (window_draw.c) ---- */

/* Reads the picture's settings. window.c calls this and each other ..._ask below once,
   before the window opens. */
void port_window_draw_ask(void);
/* the window's natural size. SCALE multiplies the frame height.
   The picture's shape gives the width. */
void port_window_natural_size(unsigned frame_width, unsigned frame_height, unsigned scale, unsigned *width,
	unsigned *height);

/* ---- the map of the keyboard and the mouse (window_map.c) ---- */

/* what a map can drive. The numbers of the first 16 are the game's own: its
   eight analog buttons, then its eight digital bits from the lowest */
enum
{
	PORT_WINDOW_A, PORT_WINDOW_B, PORT_WINDOW_X, PORT_WINDOW_Y, PORT_WINDOW_BLACK, PORT_WINDOW_WHITE,
	PORT_WINDOW_LEFT_TRIGGER, PORT_WINDOW_RIGHT_TRIGGER,
	PORT_WINDOW_DPAD_UP, PORT_WINDOW_DPAD_DOWN, PORT_WINDOW_DPAD_LEFT, PORT_WINDOW_DPAD_RIGHT, PORT_WINDOW_START,
	PORT_WINDOW_BACK, PORT_WINDOW_LEFT_THUMB, PORT_WINDOW_RIGHT_THUMB,
	/* Keys push a stick to one side. Each pair corresponds to one mouse axis below. */
	PORT_WINDOW_STICK_SIDES,
	PORT_WINDOW_LEFT_STICK_RIGHT = PORT_WINDOW_STICK_SIDES, PORT_WINDOW_LEFT_STICK_LEFT,
	PORT_WINDOW_LEFT_STICK_DOWN, PORT_WINDOW_LEFT_STICK_UP,
	PORT_WINDOW_RIGHT_STICK_RIGHT, PORT_WINDOW_RIGHT_STICK_LEFT,
	PORT_WINDOW_RIGHT_STICK_DOWN, PORT_WINDOW_RIGHT_STICK_UP,
	/* and moved by the mouse: the left one across and down, then the right one */
	PORT_WINDOW_AXES,
	PORT_WINDOW_RIGHT_STICK = PORT_WINDOW_AXES + 2,
	/* the window's own, which no gamepad has: while it is held, the left
	   stick's keys push that part of the way */
	PORT_WINDOW_WALK = PORT_WINDOW_AXES + 4,
	PORT_WINDOW_FIRST_ACTION,
	PORT_WINDOW_ELEMENTS = PORT_WINDOW_FIRST_ACTION + PORT_WINDOW_ACTION_COUNT
};

enum { PORT_WINDOW_KEY, PORT_WINDOW_BUTTON, PORT_WINDOW_WHEEL, PORT_WINDOW_MOTION };
enum { PORT_WINDOW_WHEEL_UP = 1, PORT_WINDOW_WHEEL_DOWN = 2 };

struct port_window_input
{
	unsigned char kind;
	unsigned char reversed; /* the mouse's motion, turned round */
	unsigned short code;    /* the key's position; the button 1-5; the wheel 1 up, 2 down; the motion 0 across, 1 down */
};

struct port_window_binding
{
	unsigned char element;
	unsigned char by_player; /* explicitly assigned, even if it repeats a default */
	signed char action_button; /* for action bindings only, -1 when inactive or superseded */
	struct port_window_input input;
};

#define PORT_WINDOW_BINDINGS 128

struct port_window_map
{
	struct port_window_binding bindings[PORT_WINDOW_BINDINGS];
	int count;
	char name[64];
};

/* Builds the player's map from the default map, HALO2_PORT_WINDOW_MAP_FILE
   and HALO2_PORT_WINDOW_MAP, in that order. Each can change or replace the
   map before it. The menu has its own defaults. Unless HALO2_PORT_WINDOW_MENU_MAP
   gives it a line for this system's keyboard, the menu also takes the player's
   bindings except for actions.
   own_key is the full-screen key, or PORT_WINDOW_KEYS if none is set.
   The player's lines cannot bind that key. A default binding can remain
   in the map, but the window takes the key before it reaches the gamepad.
   The log reports what the map reader cannot use. */
void port_window_map_read(struct port_window_map *map, struct port_window_map *menu, unsigned own_key);

/* Choose the current gamepad button for each action in the play map. */
void port_window_map_actions(struct port_window_map *map, const struct port_window_actions *actions);

/* Finds a key, a mouse button, a notch of the wheel or the mouse's motion by its
   name in a map. Returns 1, or 0 when it is no such name. A trailing ~ sets
   reversed for mousex and mousey. It makes any other name invalid. */
int port_window_input_named(const char *text, size_t length, struct port_window_input *input);
/* the other way: the name that port_window_input_named reads as INPUT */
void port_window_input_name(const struct port_window_input *input, char *name, size_t size);
/* the name of a part of the gamepad or a play action in a list of changes */
const char *port_window_element_name(int element);

/* whether a text in small or capital letters is NAME, given in small letters */
int port_window_named(const char *text, size_t length, const char *name);

/* ---- the script of keys (window_script.c) ---- */

/* the file of HALO2_PORT_WINDOW_KEY_SCRIPT read, as the window opens */
void port_window_script_read(void);
/* Runs the script steps that are due. Call on the presenting thread with
   the seconds since the window opened and the number of completed calls
   to port_window_before_read. Returns 1 if the script is running and at
   least one step has been read, even after the last step runs. */
int port_window_script_run(double seconds, unsigned long reads);
/* the steps read (-1 if opening the file or allocating the steps failed),
   those made, and the lines left out. Any thread may ask */
struct port_window_script_counts
{
	int steps;
	unsigned long made, refused;
};
void port_window_script_counts(struct port_window_script_counts *counts);

/* ---- the player's keyboard and mouse (window_player.c) ---- */

/* the settings, read once */
void port_window_player_ask(void);
/* Call once the window is open. Except on Android it reads the map and the script,
   and plugs the keyboard and mouse in as a gamepad. If a gamepad script is active
   and no port is available, the keyboard and mouse stay unplugged. */
void port_window_player_open(void);
/* the map and the gamepad's port, for the opening line */
void port_window_player_words(char *text, size_t room);
/* Call after the window's events are taken at SOURCE (PORT_WINDOW_AT_...). It measures
   the mouse's speed at intervals of at least 8 milliseconds. It skips the measurement
   at an answer within a long frame. Outside a read it tries to give
   the runtime the state if the last read was over half a second ago
   or the keyboard is missing from a shared port. */
void port_window_player_taken(int source, double now);
/* The runtime calls port_window_before_read (window.c) just before the game reads the
   window's port. It also calls it when checking the ports for the first player's seat.
   On the presenting thread it processes events first if the window is open.
   A dedicated window thread takes its own messages. In either case the callback
   calls port_window_player_read, which gives the runtime the current state. */
void PORT_HOST_CALL port_window_before_read(int port);
void port_window_player_read(void);
/* the window's gamepad port; -1: none */
int port_window_player_port(void);
/* full-screen requests from keys since this was last asked, including Alt+Enter */
int port_window_player_switches(void);
/* the window is closed: nothing is held any more, the mouse is let go, and no key
   or focus changes that */
void port_window_player_end(void);
/* the port, the focus and the capture */
void port_window_player_status(struct port_window_status *status);

/* a key, a mouse button, the mouse's motion in pixels or raw mouse counts and the wheel, on their
   way into the map. scripted: they come from the script, and count without the
   focus too */
void port_window_key(unsigned key, int down, int scripted);
void port_window_button(unsigned button, int down, int scripted);
void port_window_moved(double dx, double dy, int scripted);
void port_window_wheel(int steps, int scripted);
/* every key and button up, the mouse still */
void port_window_all_up(void);

/* ---- the title (window_title.c) ----
   The presenting thread updates the title. Any thread may call
   port_window_title_status. */

/* the setting, read once, and whether the title has the game's frame rate */
void port_window_title_ask(void);
int port_window_title_has_rate(void);
void port_window_title_opened(double now);
/* Updates the title after a frame was handed to the window and its events were taken.
   shown_at marks the end of the first attempt, even if the frame was skipped.
   port_window_title_answer updates it after an answer within a long frame. */
void port_window_title_frame(const struct port_window_frame *frame, double shown_at);
void port_window_title_answer(void);
void port_window_title_status(struct port_window_status *status);

/* ---- the counts (window_counts.c) ----
   Any thread can report work or read the totals. The presenting thread
   alone counts frames and calls port_window_counts_lines. */

/* the setting, read once */
void port_window_counts_ask(void);
/* the window is open, which took so many seconds */
void port_window_count_opened(double seconds, double now);
/* the full screen switched on or off, and put over its display again */
void port_window_count_switch(void);
void port_window_count_refit(void);
/* a frame is done: shown or not, a second time as the window had changed, and the
   seconds of its showing and of its events */
void port_window_count_frame(int shown, int again, double show, double events);
/* port_window_count_source says where the events are taken from now on
   (PORT_WINDOW_AT_...). The window's own thread counts its messages separately.
   port_window_count_taking counts one taking of the events.
   port_window_count_left_to_read counts a frame that left them to the game's next
   read. */
void port_window_count_source(int source);
void port_window_count_taking(int source, double now);
void port_window_count_left_to_read(void);
/* the seconds of a part of the events (PORT_WINDOW_EVENT_...) */
void port_window_count_part(int source, int part, double seconds);
/* a call before a read, and an answer within a long frame, with their seconds */
void port_window_count_read(double seconds);
void port_window_count_answer(double seconds);
/* Counts a loop of the system's own as it begins (1) or ends (0). The system runs one
   while the window is held by its title bar (window_backend.h, port_window_on_loop). */
void port_window_count_loop(int begins);
/* the frames the window has finished processing, drawn or not, and the completed
   calls to port_window_before_read, including checks for the first player's seat */
unsigned long port_window_frames_handed(void);
unsigned long port_window_reads(void);
/* Writes the lines of counts to the log if the frame just counted is one that gets
   them (HALO2_PORT_WINDOW_COUNTS). picture: where the frame went in the window */
void port_window_counts_lines(const struct port_window_frame *frame, const struct port_window_picture *picture,
	int fullscreen);
void port_window_counts_status(struct port_window_status *status);
/* a sum of seconds for the status, as a whole number of microseconds (1e6) or
   nanoseconds (1e9). Where a long has 32 bits it goes round at 2 to the 32nd, for
   microseconds after about 71 minutes. Unsigned subtraction gives the elapsed
   units if the interval is shorter than one full turn. */
unsigned long port_window_seconds_to_units(double seconds, double units_per_second);

#endif
