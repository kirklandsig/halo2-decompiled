/* port/runtime/windows/settings_key_lists.h shows HALO2_PORT_WINDOW_MAP and HALO2_PORT_WINDOW_MENU_MAP as rows.
   The game's reader in window_map.c decides what the rows contain. An edit produces a list of changes or,
   if the reader cannot apply all the changes, a whole map. This part needs no Windows controls. */
#ifndef PORT_RUNTIME_SETTINGS_KEY_LISTS_H
#define PORT_RUNTIME_SETTINGS_KEY_LISTS_H

#include <stddef.h>

struct port_window_input;

enum port_key_list { PORT_KEYS_PLAY, PORT_KEYS_MENU, PORT_KEY_LISTS };

/* Each row names a gamepad part or play action from window_parts.h. A nonempty GROUP starts a section. */
struct port_key_row
{
	int element;
	const char *label, *group;
};

/* Return the rows in display order and put their number in *COUNT. */
const struct port_key_row *port_key_rows(enum port_key_list list, size_t *count);

/* Return the label of a part, or its map name if the page has no row for it. */
const char *port_key_label(enum port_key_list list, int element);

/* Replace the list with a copy of TEXT from the settings file. An empty string clears the list. */
void port_key_list_put(enum port_key_list list, const char *text);

/* Return the current text for the file. It lasts until the list is replaced by a put or a row edit. */
const char *port_key_list(enum port_key_list list);

/* Set the reserved full screen key by name ("none" disables it) and the path to the player's separate file of
   keys (HALO2_PORT_WINDOW_MAP_FILE, or NULL). Read both lists again with these settings. */
void port_key_lists_set_full_screen_and_file(const char *full_screen, const char *file);
int port_key_is_full_screen(const struct port_window_input *input);

/* Return 1 if the list contains text the game cannot use. An edit drops that text. */
int port_key_list_has_unusable(enum port_key_list list);

/* Return key INDEX in the row, counting from zero, or NULL past the last key. The pointer lasts until the maps reload. */
const struct port_window_input *port_key_of_row(enum port_key_list list, int element, size_t index);

/* Compare with the base row, before either list or inheritance from play. Return 1 if the keys differ. */
int port_key_row_changed(enum port_key_list list, int element);

/* Give INPUT to the row in place of BEFORE, or add it if BEFORE is NULL.
   Other rows lose INPUT unless both rows are actions in different situations, like zoom and brake.
   Put one part that lost INPUT in *FROM, or -1 if none did. If BEFORE matches INPUT, just set *FROM to -1.
   Return 1 on success or 0 if the map is full and the list was left unchanged. */
int port_key_give(enum port_key_list list, int element, const struct port_window_input *before,
	const struct port_window_input *input, int *from);

/* Remove INPUT from the row. */
void port_key_take(enum port_key_list list, int element, const struct port_window_input *input);

/* Restore the row's keys from the base map, taking them back from other rows as above.
   Return 1 on success or 0 if they do not all fit and the list was left unchanged. */
int port_key_row_reset(enum port_key_list list, int element);

#endif
