/* port/runtime/gamepad_script_screens.h gives gamepad_script.c the front
   screen, its focused row and the number of players in the session.
   A script step can wait for a screen, a row or enough players.
   Only gamepad_script.c and gamepad_script_levels.h include this file.
   game_screens.h gives the offsets in the game's records. */
#ifndef PORT_GAMEPAD_SCRIPT_SCREENS_H
#define PORT_GAMEPAD_SCRIPT_SCREENS_H

#include "game_screens.h"

/* The game's window manager (g_window_manager) and its count of the players in
   its session, by the game's names and defined weakly, as the time globals in
   gamepad_script_levels.h. Unless the program supplies its own definitions,
   the script sees no screen and no players. */
unsigned char port_script_windows[PORT_GAME_WINDOWS_SIZE] __asm__("?g_window_manager@@3Vc_window_manager@@A")
	__attribute__((weak)) = {0};
LONG __attribute__((fastcall)) port_script_players(void) __asm__("?session_party_player_count@@Y" PORT_CC("I") "JXZ")
	__attribute__((weak));
LONG __attribute__((fastcall)) port_script_players(void)
{
	return 0;
}

/* the screen in front among the shared windows and the first player's windows */
struct port_script_front
{
	int screen;    /* its number, or -1 for none (or one still to come) */
	int ready;     /* it takes buttons */
	int row, rows; /* the row with the focus, from 1, of so many; 0 for none */
};

static const unsigned char *port_script_pointer(const unsigned char *record, unsigned offset)
{
	return (const unsigned char *)(uintptr_t)*(const volatile port_game_address *)(record + offset);
}

static int port_script_long(const unsigned char *record, unsigned offset)
{
	return __atomic_load_n((const LONG *)(record + offset), __ATOMIC_RELAXED);
}

/* Test the bit for a record in the list's pool. */
static int port_script_row_used(const unsigned char *used, int record)
{
	return used[record >> 3] >> (record & 7) & 1;
}

/* Count the rows in use and find this record's row. Leave both at zero
   if the pool or record is unavailable. */
static void port_script_list_row(const unsigned char *list, int record, struct port_script_front *front)
{
	const unsigned char *pool = port_script_pointer(list, PORT_GAME_LIST_ROWS);
	const unsigned char *used;
	int i, end, at = record & 0xffff;
	if (!pool || record == -1)
		return;
	used = port_script_pointer(pool, PORT_GAME_ROWS_USED);
	end = port_script_long(pool, PORT_GAME_ROWS_END);
	if (!used || end < 0 || end > port_script_long(pool, PORT_GAME_ROWS_ROOM) || end > PORT_SCRIPT_ROWS || at >= end ||
		!port_script_row_used(used, at))
		return;
	for (i = 0; i < end; i++)
		if (port_script_row_used(used, i))
		{
			front->rows++;
			front->row += i <= at;
		}
}

/* Returns the current screen of the first window that has a screen or
   expects one. Sets *focus to that window's focused widget.
   Returns NULL if the screen is still to come or no window has one. */
static const unsigned char *port_script_front_screen(const unsigned char **focus)
{
	static const unsigned short windows[] = {
#define X(offset, member) offset,
		PORT_GAME_WINDOWS(X)
#undef X
	};
	const unsigned char *screen = NULL;
	int i;
	for (i = 0; i < (int)(sizeof(windows) / sizeof(windows[0])); i++)
	{
		const unsigned char *window = port_script_windows + windows[i];
		screen = port_script_pointer(window, PORT_GAME_WINDOW_SCREEN);
		*focus = port_script_pointer(window, PORT_GAME_WINDOW_FOCUS);
		if (screen || port_script_pointer(window, PORT_GAME_WINDOW_NEXT))
			break;
	}
	return screen;
}

/* The row of a button, or of an item whose list never changes: its place among
   its parent's children of the same type. */
static void port_script_place_row(const unsigned char *parent, const unsigned char *item, struct port_script_front *front)
{
	const int type = port_script_long(item, PORT_GAME_WIDGET_TYPE);
	const unsigned char *widget;
	int i;
	for (widget = port_script_pointer(parent, PORT_GAME_WIDGET_CHILD), i = 0; widget && i < 256;
		widget = port_script_pointer(widget, PORT_GAME_WIDGET_NEXT), i++)
		if (port_script_long(widget, PORT_GAME_WIDGET_TYPE) == type)
		{
			front->rows++;
			if (widget == item)
				front->row = front->rows;
		}
}

/* Which screen is in front. Only on the game's thread, just before it reads
   its gamepads: it makes and frees its screens later in the same frame. */
static void port_script_look_front(struct port_script_front *front)
{
	const unsigned char *widget = NULL, *root, *item = NULL;
	const unsigned char *screen = port_script_front_screen(&widget);
	int depth, type;
	front->screen = -1;
	front->ready = front->row = front->rows = 0;
	if (!screen)
		return;
	front->screen = port_script_long(screen, PORT_GAME_SCREEN_ID);
	/* the game's own rule (channel_window_can_accept_input): the focus lies
	   within the screen, which is neither opening nor closing. (The count of 32,
	   and of 256 above, is for a chain of widgets that does not end) */
	for (root = widget, depth = 0; root && root != screen && depth < 32; depth++)
	{
		type = port_script_long(root, PORT_GAME_WIDGET_TYPE);
		if (!item && (type == PORT_GAME_TYPE_ITEM || type == PORT_GAME_TYPE_BUTTON))
			item = root;
		root = port_script_pointer(root, PORT_GAME_WIDGET_PARENT);
	}
	if (root != screen)
		return;
	front->ready = !(*(const volatile unsigned short *)(screen + PORT_GAME_WIDGET_MOVES) & PORT_GAME_WIDGET_MOVING);
	if (!item)
		return;
	type = port_script_long(item, PORT_GAME_WIDGET_TYPE);
	root = port_script_pointer(item, PORT_GAME_WIDGET_PARENT);
	if (type == PORT_GAME_TYPE_ITEM && root != screen && port_script_pointer(root, PORT_GAME_LIST_ROWS))
		port_script_list_row(root, port_script_long(item, PORT_GAME_ITEM_ROW), front);
	else
		port_script_place_row(root, item, front);
}

#endif
