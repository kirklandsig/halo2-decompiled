/* port/runtime/windows/settings_key_lists.c turns the player's lists of keys into rows and edits them.

   Start at read_all. The game's own reader in port/window/window_map.c fills maps with the keys in use and
   bases with the keys before either list or inheritance from play. port_key_of_row finds a row's keys in maps.
   port_key_give, port_key_take and port_key_row_reset edit a copy. write_list turns that copy back into text. */

#ifdef _WIN32
#include "../host_windows.h"
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

#include "settings_key_lists.h"
#include "../../window/window_parts.h"

#define ACTION(name) (PORT_WINDOW_FIRST_ACTION + PORT_WINDOW_##name)

/* The words are for the game's usual layout of the buttons (port/window/docs/controls.md, "In play"). */
static const struct port_key_row play_rows[] = {
	{PORT_WINDOW_LEFT_STICK_UP, "Forward", "Moving"},
	{PORT_WINDOW_LEFT_STICK_DOWN, "Back", NULL},
	{PORT_WINDOW_LEFT_STICK_LEFT, "Left", NULL},
	{PORT_WINDOW_LEFT_STICK_RIGHT, "Right", NULL},
	{PORT_WINDOW_WALK, "Walk slowly (hold)", NULL},
	{PORT_WINDOW_A, "Jump", NULL},
	{PORT_WINDOW_LEFT_THUMB, "Crouch", NULL},
	{PORT_WINDOW_RIGHT_TRIGGER, "Fire", "Fighting"},
	{PORT_WINDOW_LEFT_TRIGGER, "Grenade or left weapon", NULL},
	{PORT_WINDOW_X, "Reload, use, get in", NULL},
	{PORT_WINDOW_B, "Melee", NULL},
	{PORT_WINDOW_Y, "Switch weapon", NULL},
	{PORT_WINDOW_BLACK, "Switch grenades", NULL},
	{PORT_WINDOW_RIGHT_THUMB, "Zoom", NULL},
	{PORT_WINDOW_WHITE, "Flashlight", NULL},
	{PORT_WINDOW_START, "Pause", "Other"},
	{PORT_WINDOW_BACK, "Scores", NULL},
	{PORT_WINDOW_RIGHT_STICK_UP, "Look up", NULL},
	{PORT_WINDOW_RIGHT_STICK_DOWN, "Look down", NULL},
	{PORT_WINDOW_RIGHT_STICK_LEFT, "Look left", NULL},
	{PORT_WINDOW_RIGHT_STICK_RIGHT, "Look right", NULL},
	{PORT_WINDOW_DPAD_UP, "D-pad up", NULL},
	{PORT_WINDOW_DPAD_DOWN, "D-pad down", NULL},
	{PORT_WINDOW_DPAD_LEFT, "D-pad left", NULL},
	{PORT_WINDOW_DPAD_RIGHT, "D-pad right", NULL},
	{ACTION(ZOOM), "Only zoom", "Keys for one thing only"},
	{ACTION(GRENADE), "Only throw a grenade", NULL},
	{ACTION(LEFT_WEAPON), "Only fire the left weapon", NULL},
	{ACTION(BOOST), "Vehicle: boost", NULL},
	{ACTION(BRAKE), "Vehicle: brake", NULL},
	{ACTION(HANDBRAKE), "Vehicle: handbrake", NULL},
	{ACTION(SECONDARY), "Vehicle: second weapon", NULL},
	{ACTION(TRICK), "Vehicle: roll or loop", NULL},
};
static const struct port_key_row menu_rows[] = {
	{PORT_WINDOW_A, "Choose", "Choosing"},
	{PORT_WINDOW_B, "Go back", NULL},
	{PORT_WINDOW_DPAD_UP, "Up", NULL},
	{PORT_WINDOW_DPAD_DOWN, "Down", NULL},
	{PORT_WINDOW_DPAD_LEFT, "Left", NULL},
	{PORT_WINDOW_DPAD_RIGHT, "Right", NULL},
	{PORT_WINDOW_X, "X button", "Buttons named on the screen"},
	{PORT_WINDOW_Y, "Y button", NULL},
	{PORT_WINDOW_WHITE, "White button", NULL},
	{PORT_WINDOW_BLACK, "Black button", NULL},
	{PORT_WINDOW_START, "Start button", NULL},
};

const struct port_key_row *port_key_rows(enum port_key_list list, size_t *count)
{
	*count = list == PORT_KEYS_PLAY ? sizeof(play_rows) / sizeof(play_rows[0]) : sizeof(menu_rows) / sizeof(menu_rows[0]);
	return list == PORT_KEYS_PLAY ? play_rows : menu_rows;
}

const char *port_key_label(enum port_key_list list, int element)
{
	size_t count, i;
	const struct port_key_row *rows = port_key_rows(list, &count);
	for (i = 0; i < count; i++)
		if (rows[i].element == element)
			return rows[i].label;
	return port_window_element_name(element);
}

enum { F11_KEY = 68 };

static char *texts[PORT_KEY_LISTS];
static struct port_window_map maps[PORT_KEY_LISTS], bases[PORT_KEY_LISTS];
static int unusable[PORT_KEY_LISTS];
static unsigned own_key = F11_KEY; /* The full screen key has a USB number, or PORT_WINDOW_KEYS for none. */
static char file_name[1024];

static const char *asked[PORT_KEY_LISTS];
static int left_out;

/* Supply the settings that window_map.c normally gets from window.c. */
const char *port_window_setting(const char *name)
{
	const char *value = NULL;
	if (strcmp(name, "HALO2_PORT_WINDOW_MAP") == 0)
		value = asked[PORT_KEYS_PLAY];
	else if (strcmp(name, "HALO2_PORT_WINDOW_MENU_MAP") == 0)
		value = asked[PORT_KEYS_MENU];
	else if (strcmp(name, "HALO2_PORT_WINDOW_MAP_FILE") == 0)
		value = file_name;
	return value && *value ? value : NULL;
}

/* Count the reader's notes about skipped pairs and missing lines in place of logging them as window.c does. */
void port_window_note(const char *text)
{
	if (strstr(text, "is left out") || strstr(text, "has no line"))
		left_out++;
}

static int same_input(const struct port_window_input *a, const struct port_window_input *b)
{
	return a->kind == b->kind && a->code == b->code;
}

int port_key_is_full_screen(const struct port_window_input *input)
{
	return input->kind == PORT_WINDOW_KEY && input->code == own_key;
}

/* Fill READ with the game's maps for PLAY and MENU and return the number of notes about omissions.
   The window takes the full screen key even if a default binding still names it. */
static int read_maps(const char *play, const char *menu, struct port_window_map read[PORT_KEY_LISTS])
{
	int list, i, kept;
	asked[PORT_KEYS_PLAY] = play;
	asked[PORT_KEYS_MENU] = menu;
	left_out = 0;
	port_window_map_read(&read[PORT_KEYS_PLAY], &read[PORT_KEYS_MENU], own_key);
	for (list = 0; list < PORT_KEY_LISTS; list++)
	{
		for (i = kept = 0; i < read[list].count; i++)
			if (!port_key_is_full_screen(&read[list].bindings[i].input))
				read[list].bindings[kept++] = read[list].bindings[i];
		read[list].count = kept;
	}
	return left_out;
}

/* A nonempty menu list of empty fields keeps the usual menu keys and prevents inheritance from play. */
#define NO_CHANGE ","

const char *port_key_list(enum port_key_list list)
{
	return texts[list] ? texts[list] : "";
}

/* Read the base maps without either list or menu inheritance. Check each nonempty list for notes
   beyond those from the player's separate file of keys, then read both lists together. */
static void read_all(void)
{
	const char *play = port_key_list(PORT_KEYS_PLAY), *menu = port_key_list(PORT_KEYS_MENU);
	struct port_window_map read[PORT_KEY_LISTS];
	const int from_file = read_maps("", NO_CHANGE, bases);
	unusable[PORT_KEYS_PLAY] = *play && read_maps(play, NO_CHANGE, read) > from_file;
	unusable[PORT_KEYS_MENU] = *menu && read_maps("", menu, read) > from_file;
	read_maps(play, menu, maps);
}

void port_key_list_put(enum port_key_list list, const char *text)
{
	char *copy = strdup(text);
	if (!copy)
		exit(1);
	free(texts[list]);
	texts[list] = copy;
	read_all();
}

void port_key_lists_set_full_screen_and_file(const char *full_screen, const char *file)
{
	struct port_window_input key;
	own_key = F11_KEY;
	if (port_window_named(full_screen, strlen(full_screen), "none"))
		own_key = PORT_WINDOW_KEYS;
	else if (port_window_input_named(full_screen, strlen(full_screen), &key) && key.kind == PORT_WINDOW_KEY)
		own_key = key.code;
	snprintf(file_name, sizeof(file_name), "%s", file ? file : "");
	read_all();
}

int port_key_list_has_unusable(enum port_key_list list)
{
	return unusable[list];
}

/* Return 1 if B includes every binding of ELEMENT in A, including the direction of mouse motion. */
static int row_within(const struct port_window_map *a, const struct port_window_map *b, int element)
{
	int i, k;
	for (i = 0; i < a->count; i++)
	{
		if (a->bindings[i].element != element)
			continue;
		for (k = 0; k < b->count; k++)
			if (b->bindings[k].element == element && same_input(&a->bindings[i].input, &b->bindings[k].input) &&
				a->bindings[i].input.reversed == b->bindings[k].input.reversed)
				break;
		if (k == b->count)
			return 0;
	}
	return 1;
}

/* Compare the bindings of ELEMENT in any order. */
static int same_row(const struct port_window_map *a, const struct port_window_map *b, int element)
{
	return row_within(a, b, element) && row_within(b, a, element);
}

static int same_map(const struct port_window_map *a, const struct port_window_map *b)
{
	int element;
	for (element = 0; element < PORT_WINDOW_ELEMENTS; element++)
		if (!same_row(a, b, element))
			return 0;
	return 1;
}

static void remove_at(struct port_window_map *map, int at)
{
	map->count--;
	memmove(&map->bindings[at], &map->bindings[at + 1], (size_t)(map->count - at) * sizeof(map->bindings[0]));
}

/* Insert a binding at AT and return 1, or return 0 if the map is full. */
static int insert_at(struct port_window_map *map, int at, int element, const struct port_window_input *input)
{
	if (map->count == PORT_WINDOW_BINDINGS)
		return 0;
	memmove(&map->bindings[at + 1], &map->bindings[at], (size_t)(map->count - at) * sizeof(map->bindings[0]));
	map->bindings[at].element = (unsigned char)element;
	map->bindings[at].input = *input;
	map->count++;
	return 1;
}

/* Return 1 for actions on foot, 2 for two weapons and 3 for a vehicle. Buttons work in all three and return 0. */
static int moment(int element)
{
	if (element < PORT_WINDOW_FIRST_ACTION)
		return 0;
	if (element <= ACTION(GRENADE))
		return 1;
	return element == ACTION(LEFT_WEAPON) ? 2 : 3;
}

/* Take INPUT from every other part that can act at the same time as ELEMENT. Return one such part or -1. */
static int take_from_others(struct port_window_map *map, int element, const struct port_window_input *input)
{
	const int when = moment(element);
	int i, from = -1;
	for (i = 0; i < map->count; i++)
	{
		const int other = map->bindings[i].element;
		if (other == element || !same_input(&map->bindings[i].input, input))
			continue;
		if (when && moment(other) && moment(other) != when)
			continue;
		from = other;
		remove_at(map, i--);
	}
	return from;
}

/* Allow 32 bytes per generated pair including separators, plus room for the whole map header.
   A list of changes can also have one :none pair for each empty row. */
enum { LIST_ROOM = 32 * (PORT_WINDOW_BINDINGS + PORT_WINDOW_ELEMENTS + 1) };

static void add_pair(char *text, int element, const char *input)
{
	const size_t length = strlen(text);
	snprintf(text + length, LIST_ROOM - length, "%s%s:%s", length ? ", " : "", port_window_element_name(element), input);
}

/* Write the keys of the named parts, or a whole map when NAMED is NULL. */
static void list_of(const struct port_window_map *map, const char *named, char *text)
{
	char name[32];
	char bound[PORT_WINDOW_ELEMENTS] = {0};
	int element, i;
	strcpy(text, named ? "" : "keyboard,custom");
	/* Keep map order because the first applicable play action on a shared key wins. */
	for (i = 0; i < map->count; i++)
	{
		element = map->bindings[i].element;
		if (named && !named[element])
			continue;
		port_window_input_name(&map->bindings[i].input, name, sizeof(name));
		add_pair(text, element, name);
		bound[element] = 1;
	}
	if (named)
		for (element = 0; element < PORT_WINDOW_ELEMENTS; element++)
			if (named[element] && !bound[element])
				add_pair(text, element, "none");
}

/* Read a proposed edit with the same inheritance rules as the game. */
static void read_list(enum port_key_list list, const char *text, struct port_window_map *map)
{
	struct port_window_map read[PORT_KEY_LISTS];
	if (list == PORT_KEYS_PLAY)
		read_maps(text, NO_CHANGE, read);
	else
		read_maps(port_key_list(PORT_KEYS_PLAY), text, read);
	*map = read[list];
}

/* Find a short list that the game reads as MAP. Try an empty list, then rows that differ from the base.
   Add any rows that need to keep a shared key, then drop each row the reader can reconstruct. */
static void write_list(enum port_key_list list, const struct port_window_map *map)
{
	char named[PORT_WINDOW_ELEMENTS], text[LIST_ROOM];
	struct port_window_map read;
	int element, more = 1;
	/* An empty menu list inherits keys from play, so try it before comparing with the base map. */
	read_list(list, "", &read);
	if (same_map(&read, map))
	{
		port_key_list_put(list, "");
		return;
	}
	for (element = 0; element < PORT_WINDOW_ELEMENTS; element++)
		named[element] = !same_row(&bases[list], map, element);
	/* The reader takes assigned keys away from unnamed rows. Name any row that should keep such a key. */
	while (more)
	{
		list_of(map, named, text);
		read_list(list, *text ? text : NO_CHANGE, &read);
		more = 0;
		for (element = 0; element < PORT_WINDOW_ELEMENTS; element++)
			if (!named[element] && !same_row(&read, map, element))
			{
				named[element] = 1;
				more = 1;
			}
	}
	/* A row that only lost keys to other rows may no longer need an entry. */
	for (element = 0; element < PORT_WINDOW_ELEMENTS; element++)
		if (named[element])
		{
			named[element] = 0;
			list_of(map, named, text);
			read_list(list, *text ? text : NO_CHANGE, &read);
			named[element] = !same_map(&read, map);
		}
	list_of(map, named, text);
	/* Keep the menu list nonempty when the usual menu keys would otherwise change through inheritance. */
	if (!*text)
	{
		named[PORT_WINDOW_A] = 1;
		list_of(map, named, text);
	}
	port_key_list_put(list, text);
	/* The reader counts :none pairs against the same limit as keys, and leaves out what is over it.
	   A whole map needs only the bindings. */
	if (unusable[list] || !same_map(&maps[list], map))
	{
		list_of(map, NULL, text);
		port_key_list_put(list, text);
	}
}

const struct port_window_input *port_key_of_row(enum port_key_list list, int element, size_t index)
{
	const struct port_window_map *map = &maps[list];
	int i;
	for (i = 0; i < map->count; i++)
	{
		const struct port_window_binding *binding = &map->bindings[i];
		if (binding->element != element || binding->input.kind == PORT_WINDOW_MOTION)
			continue;
		if (!index)
			return &binding->input;
		index--;
	}
	return NULL;
}

int port_key_row_changed(enum port_key_list list, int element)
{
	return !same_row(&maps[list], &bases[list], element);
}

int port_key_give(enum port_key_list list, int element, const struct port_window_input *before,
	const struct port_window_input *input, int *from)
{
	struct port_window_map map = maps[list];
	int i, at = -1;
	*from = -1;
	if (before && same_input(before, input))
		return 1;
	*from = take_from_others(&map, element, input);
	/* Remove BEFORE and any duplicate of INPUT from this row. Give INPUT the old position of BEFORE. */
	for (i = 0; i < map.count; i++)
	{
		const struct port_window_binding *binding = &map.bindings[i];
		if (binding->element != element)
			continue;
		if (before && same_input(&binding->input, before))
			at = i;
		else if (!same_input(&binding->input, input))
			continue;
		remove_at(&map, i--);
	}
	if (at < 0)
		at = map.count;
	if (!insert_at(&map, at, element, input))
		return 0;
	write_list(list, &map);
	return 1;
}

void port_key_take(enum port_key_list list, int element, const struct port_window_input *input)
{
	struct port_window_map map = maps[list];
	int i;
	for (i = 0; i < map.count; i++)
		if (map.bindings[i].element == element && same_input(&map.bindings[i].input, input))
			remove_at(&map, i--);
	write_list(list, &map);
}

int port_key_row_reset(enum port_key_list list, int element)
{
	struct port_window_map map = maps[list];
	const struct port_window_map *base = &bases[list];
	int i;
	for (i = 0; i < map.count; i++)
		if (map.bindings[i].element == element)
			remove_at(&map, i--);
	/* Free all the places we can before adding even the first key. */
	for (i = 0; i < base->count; i++)
		if (base->bindings[i].element == element)
			take_from_others(&map, element, &base->bindings[i].input);
	for (i = 0; i < base->count; i++)
		if (base->bindings[i].element == element && !insert_at(&map, map.count, element, &base->bindings[i].input))
			return 0;
	write_list(list, &map);
	return 1;
}
