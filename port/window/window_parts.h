/* port/window/window_parts.h: what window.c shares with the three files that
   have one subject each: window_draw.c (the picture's place and its drawing),
   window_map.c (which key drives what on the gamepad) and window_script.c (keys
   played by a script). What the ways of making a window need as well is in
   window_backend.h. */
#ifndef PORT_WINDOW_PARTS_H
#define PORT_WINDOW_PARTS_H

#include "window_backend.h"

/* whether a setting that takes 0 or 1 is on. Any other word gets a line in the
   log, which ends with what is so then (OTHERWISE), and counts as 0 */
int port_window_setting_is_on(const char *name, const char *otherwise);

/* ---- the picture (window_draw.c) ---- */

/* the picture's settings, read once */
void port_window_draw_ask(void);
/* the window's size for frames of a size while the player has given it no
   other: SCALE times the frame, in the picture's shape */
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
	/* the sticks pushed to one side by a key: the left one right, left, down
	   and up, then the right one */
	PORT_WINDOW_HALVES,
	/* and moved by the mouse: the left one across and down, then the right one */
	PORT_WINDOW_AXES = PORT_WINDOW_HALVES + 8,
	PORT_WINDOW_RIGHT_STICK = PORT_WINDOW_AXES + 2,
	/* the window's own, which no gamepad has: while it is held, the left
	   stick's keys push that part of the way */
	PORT_WINDOW_WALK = PORT_WINDOW_AXES + 4,
	PORT_WINDOW_ELEMENTS
};

enum { PORT_WINDOW_KEY, PORT_WINDOW_BUTTON, PORT_WINDOW_WHEEL, PORT_WINDOW_MOTION };

struct port_window_input
{
	unsigned char kind;
	unsigned char reversed; /* the mouse's motion, turned round */
	unsigned short code;    /* the key's position; the button 1-5; the wheel 1 up, 2 down; the motion 0 across, 1 down */
};

struct port_window_binding
{
	unsigned char element;
	struct port_window_input input;
};

#define PORT_WINDOW_BINDINGS 128

struct port_window_map
{
	struct port_window_binding bindings[PORT_WINDOW_BINDINGS];
	int count;
	char name[64];
};

/* the player's map: the port's own, and what HALO2_PORT_WINDOW_MAP_FILE and
   HALO2_PORT_WINDOW_MAP change in it or put in its place (README.md, "Your own
   keys"). own_key: the key the window keeps for the full screen, which no
   button can have. Whatever cannot be read gets a line in the log */
void port_window_map_read(struct port_window_map *map, unsigned own_key);

/* a key, a mouse button, a notch of the wheel or the mouse's motion by its
   name in a map: 1, or 0 when it is no such name */
int port_window_input_named(const char *text, size_t length, struct port_window_input *input);

/* whether a text is this name, written with small or capital letters */
int port_window_named(const char *text, size_t length, const char *name);

/* ---- the script of keys (window_script.c) ---- */

/* the file of HALO2_PORT_WINDOW_KEY_SCRIPT read, as the window opens */
void port_window_script_read(void);
/* the steps whose time has come, on the presenting thread: seconds since the
   window opened, and the game's reads of the window's port so far. 1 while there
   is a script */
int port_window_script_run(double seconds, unsigned long reads);
/* the steps read (-1: there is no such file), those made, and the lines left
   out. Any thread may ask */
struct port_window_script_counts
{
	int steps;
	unsigned long made, refused;
};
void port_window_script_counts(struct port_window_script_counts *counts);

/* a key, a mouse button, the mouse's motion in pixels and the wheel, on their
   way into the map (window.c). scripted: they come from the script, and count
   without the focus too */
void port_window_key(unsigned key, int down, int scripted);
void port_window_button(unsigned button, int down, int scripted);
void port_window_moved(double dx, double dy, int scripted);
void port_window_wheel(int steps, int scripted);
/* every key and button up, the mouse still */
void port_window_all_up(void);

#endif
