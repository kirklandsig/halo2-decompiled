/* port/runtime/windows/settings_key_lists.h: a player's lists of keys (HALO2_PORT_WINDOW_MAP for play and
   HALO2_PORT_WINDOW_MENU_MAP for menus) as rows of a settings window.

   The lists stay what counts: a row shows what the game's own reader (port/window/window_map.c) makes of them, and a change
   becomes a new list, the shortest one that the reader takes for the same keys. As settings_pages.h beside it, nothing here
   belongs to one system or one kind of window. */
#ifndef PORT_RUNTIME_SETTINGS_KEY_LISTS_H
#define PORT_RUNTIME_SETTINGS_KEY_LISTS_H

#include <stddef.h>
#include "../../window/window_parts.h"

enum port_key_list { PORT_KEYS_PLAY, PORT_KEYS_MENU, PORT_KEY_LISTS };

/* A row's part of the gamepad, or play action, with words for the player. A row with a GROUP begins one. */
struct port_key_row
{
	int element; /* window_parts.h */
	const char *label, *group;
};
const struct port_key_row *port_key_rows(enum port_key_list list, size_t *count);

/* the words for any part, also one that has no row in the list */
const char *port_key_label(enum port_key_list list, int element);

/* Puts a list as the file has it: "" for none. The last of these counts: a change below is one too. */
void port_key_list_put(enum port_key_list list, const char *text);
const char *port_key_list(enum port_key_list list);

/* the key for full screen, by its name, which no list can have, and the player's file of keys or NULL */
void port_key_lists_beside(const char *full_screen, const char *file);
int port_key_is_full_screen(const struct port_window_input *input);

/* whether the game leaves out a part of the list. A change drops such a part. */
int port_key_list_unread(enum port_key_list list);

/* the key INDEX of a part, or NULL behind the last. It holds until the next change. */
const struct port_window_input *port_key_of_row(enum port_key_list list, int element, size_t index);

/* whether a part has other keys than without the player's list */
int port_key_row_changed(enum port_key_list list, int element);

/* Gives INPUT to a part, in the place of BEFORE or as one more (NULL). Another part that had it loses it, but for two play
   actions of different moments, as zoom on foot and the brake: *FROM is that part, or -1. */
void port_key_give(enum port_key_list list, int element, const struct port_window_input *before,
	const struct port_window_input *input, int *from);
void port_key_take(enum port_key_list list, int element, const struct port_window_input *input);
/* the keys that a part has without the player's list. Other parts lose them */
void port_key_row_reset(enum port_key_list list, int element);

#endif
