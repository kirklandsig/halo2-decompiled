/* port/runtime/windows/settings_key_lists.c: a player's lists of keys as rows (settings_key_lists.h). */

#ifdef _WIN32
#include "../host_windows.h" /* the same calls on Windows */
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

#include "settings_key_lists.h"

#define ACTION(name) (PORT_WINDOW_FIRST_ACTION + PORT_WINDOW_##name)

/* ---- the rows ---- */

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

/* ---- the game's reader ---- */

enum { LIST_ROOM = 4096 }; /* 128 pairs, of which each has fewer than 32 letters */

static char texts[PORT_KEY_LISTS][LIST_ROOM];
static struct port_window_map maps[PORT_KEY_LISTS]; /* what the reader makes of them */
static struct port_window_map bases[PORT_KEY_LISTS]; /* and without them */
static int unread[PORT_KEY_LISTS];
static unsigned own_key = 68; /* F11's number */
static char file_name[1024];

/* the settings that the reader asks for, and what it says of them */
static const char *asked[PORT_KEY_LISTS];
static int left_out;

const char *port_window_setting(const char *name)
{
	const char *value = strcmp(name, "HALO2_PORT_WINDOW_MAP") == 0 ? asked[PORT_KEYS_PLAY] :
		strcmp(name, "HALO2_PORT_WINDOW_MENU_MAP") == 0 ? asked[PORT_KEYS_MENU] :
		strcmp(name, "HALO2_PORT_WINDOW_MAP_FILE") == 0 ? file_name : NULL;
	return value && *value ? value : NULL;
}

void port_window_note(const char *text)
{
	left_out |= strstr(text, "is left out") != NULL || strstr(text, "has no line") != NULL;
}

static int same(const struct port_window_input *a, const struct port_window_input *b)
{
	return a->kind == b->kind && a->code == b->code;
}

static int is_own_key(const struct port_window_input *input)
{
	return input->kind == PORT_WINDOW_KEY && input->code == own_key;
}

/* Reads with these two lists. The key for full screen drives nothing, whatever a map says of it. */
static void read_maps(const char *play, const char *menu, struct port_window_map read[PORT_KEY_LISTS])
{
	int list, i, kept;
	asked[PORT_KEYS_PLAY] = play;
	asked[PORT_KEYS_MENU] = menu;
	left_out = 0;
	port_window_map_read(&read[PORT_KEYS_PLAY], &read[PORT_KEYS_MENU], own_key);
	for (list = 0; list < PORT_KEY_LISTS; list++)
	{
		for (i = kept = 0; i < read[list].count; i++)
			if (!is_own_key(&read[list].bindings[i].input))
				read[list].bindings[kept++] = read[list].bindings[i];
		read[list].count = kept;
	}
}

/* a line that changes nothing: with it a menu has its own usual keys, and none of the play list's */
#define NO_CHANGE ","

static void read_all(void)
{
	struct port_window_map read[PORT_KEY_LISTS];
	read_maps("", "", read); /* (for what is said of the player's file alone) */
	read_maps("", NO_CHANGE, bases);
	read_maps(texts[PORT_KEYS_PLAY], NO_CHANGE, read);
	unread[PORT_KEYS_PLAY] = *texts[PORT_KEYS_PLAY] && left_out;
	read_maps("", texts[PORT_KEYS_MENU], read);
	unread[PORT_KEYS_MENU] = *texts[PORT_KEYS_MENU] && left_out;
	read_maps(texts[PORT_KEYS_PLAY], texts[PORT_KEYS_MENU], maps);
}

void port_key_list_put(enum port_key_list list, const char *text)
{
	snprintf(texts[list], LIST_ROOM, "%s", text);
	read_all();
}

const char *port_key_list(enum port_key_list list)
{
	return texts[list];
}

void port_key_lists_beside(const char *full_screen, const char *file)
{
	struct port_window_input key;
	own_key = port_window_named(full_screen, strlen(full_screen), "none") ? PORT_WINDOW_KEYS :
		port_window_input_named(full_screen, strlen(full_screen), &key) && key.kind == PORT_WINDOW_KEY ? key.code : 68;
	snprintf(file_name, sizeof(file_name), "%s", file ? file : "");
	read_all();
}

int port_key_is_full_screen(const struct port_window_input *input)
{
	return is_own_key(input);
}

int port_key_list_unread(enum port_key_list list)
{
	return unread[list];
}

/* ---- a map ---- */

/* whether B has all that ELEMENT has in A, with the mouse's motion the same way round */
static int row_within(const struct port_window_map *a, const struct port_window_map *b, int element)
{
	int i, k;
	for (i = 0; i < a->count; i++)
	{
		if (a->bindings[i].element != element)
			continue;
		for (k = 0; k < b->count; k++)
			if (b->bindings[k].element == element && same(&a->bindings[i].input, &b->bindings[k].input) &&
				a->bindings[i].input.reversed == b->bindings[k].input.reversed)
				break;
		if (k == b->count)
			return 0;
	}
	return 1;
}

/* whether ELEMENT has the same in both, in any order */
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

static void insert_at(struct port_window_map *map, int at, int element, const struct port_window_input *input)
{
	if (map->count == PORT_WINDOW_BINDINGS)
		return;
	memmove(&map->bindings[at + 1], &map->bindings[at], (size_t)(map->count - at) * sizeof(map->bindings[0]));
	map->bindings[at].element = (unsigned char)element;
	map->bindings[at].input = *input;
	map->count++;
}

/* The moment of a play action: on foot, with two weapons, or in a vehicle. 0 is a button, which works in all of them. */
static int moment(int element)
{
	return element < PORT_WINDOW_FIRST_ACTION ? 0 : element <= ACTION(GRENADE) ? 1 : element == ACTION(LEFT_WEAPON) ? 2 : 3;
}

/* INPUT taken from every part that would work at the same time as ELEMENT. The answer is one of them, or -1 */
static int take_from_others(struct port_window_map *map, int element, const struct port_window_input *input)
{
	int i, from = -1;
	for (i = 0; i < map->count; i++)
	{
		const int other = map->bindings[i].element;
		if (other == element || !same(&map->bindings[i].input, input) ||
			(moment(other) && moment(element) && moment(other) != moment(element)))
			continue;
		from = other;
		remove_at(map, i--);
	}
	return from;
}

/* ---- a map as a list ---- */

static void add_pair(char *text, int element, const char *input)
{
	const size_t length = strlen(text);
	snprintf(text + length, LIST_ROOM - length, "%s%s:%s", length ? ", " : "", port_window_element_name(element), input);
}

/* the list that names the parts of NAMED with the keys they have in MAP */
static void list_of(const struct port_window_map *map, const char *named, char *text)
{
	char name[32];
	int element, i, some;
	*text = 0;
	/* (in the map's order, for of two play actions on one key the first counts) */
	for (i = 0; i < map->count; i++)
		if (named[map->bindings[i].element])
		{
			port_window_input_name(&map->bindings[i].input, name, sizeof(name));
			add_pair(text, map->bindings[i].element, name);
		}
	for (element = 0; element < PORT_WINDOW_ELEMENTS; element++)
	{
		for (i = some = 0; i < map->count; i++)
			some |= map->bindings[i].element == element;
		if (named[element] && !some)
			add_pair(text, element, "none");
	}
}

static void read_list(enum port_key_list list, const char *text, struct port_window_map *map)
{
	struct port_window_map read[PORT_KEY_LISTS];
	if (list == PORT_KEYS_PLAY)
		read_maps(text, NO_CHANGE, read);
	else
		read_maps(texts[PORT_KEYS_PLAY], text, read);
	*map = read[list];
}

/* makes the list for MAP the player's */
static void write_list(enum port_key_list list, const struct port_window_map *map)
{
	char named[PORT_WINDOW_ELEMENTS], text[LIST_ROOM];
	struct port_window_map read;
	int element, more = 1;
	/* none, where that is the same: for the menus the play list counts then */
	read_list(list, "", &read);
	if (same_map(&read, map))
	{
		port_key_list_put(list, "");
		return;
	}
	for (element = 0; element < PORT_WINDOW_ELEMENTS; element++)
		named[element] = !same_row(&bases[list], map, element);
	/* a key given away can be missed by a part that keeps its own: that one is named too */
	while (more)
	{
		list_of(map, named, text);
		read_list(list, *text ? text : NO_CHANGE, &read);
		for (element = more = 0; element < PORT_WINDOW_ELEMENTS; element++)
			if (!named[element] && !same_row(&read, map, element))
				named[element] = 1, more = 1;
	}
	/* and one that has lost no more than was given away need not be */
	for (element = 0; element < PORT_WINDOW_ELEMENTS; element++)
		if (named[element])
		{
			named[element] = 0;
			list_of(map, named, text);
			read_list(list, *text ? text : NO_CHANGE, &read);
			named[element] = !same_map(&read, map);
		}
	list_of(map, named, text);
	if (!*text) /* a menu with its usual keys, where the play list would change them */
	{
		named[PORT_WINDOW_A] = 1;
		list_of(map, named, text);
	}
	port_key_list_put(list, text);
}

/* ---- the rows' keys ---- */

const struct port_window_input *port_key_of_row(enum port_key_list list, int element, size_t index)
{
	const struct port_window_map *map = &maps[list];
	int i;
	for (i = 0; i < map->count; i++)
		if (map->bindings[i].element == element && map->bindings[i].input.kind != PORT_WINDOW_MOTION && !index--)
			return &map->bindings[i].input;
	return NULL;
}

int port_key_row_changed(enum port_key_list list, int element)
{
	return !same_row(&maps[list], &bases[list], element);
}

void port_key_give(enum port_key_list list, int element, const struct port_window_input *before,
	const struct port_window_input *input, int *from)
{
	struct port_window_map map = maps[list];
	const struct port_window_input given = *input;
	int i, at = -1;
	*from = -1;
	if (before && same(before, input))
		return;
	/* (first, for BEFORE may be one of a row that is moved) */
	for (i = 0; i < map.count; i++)
		if (map.bindings[i].element == element && (same(&map.bindings[i].input, &given) ||
			(before && same(&map.bindings[i].input, before))))
		{
			if (before && same(&map.bindings[i].input, before))
				at = i;
			remove_at(&map, i--);
		}
	if (at < 0 || at > map.count)
		at = map.count;
	insert_at(&map, at, element, &given);
	*from = take_from_others(&map, element, &given);
	write_list(list, &map);
}

void port_key_take(enum port_key_list list, int element, const struct port_window_input *input)
{
	struct port_window_map map = maps[list];
	int i;
	for (i = 0; i < map.count; i++)
		if (map.bindings[i].element == element && same(&map.bindings[i].input, input))
			remove_at(&map, i--);
	write_list(list, &map);
}

void port_key_row_reset(enum port_key_list list, int element)
{
	struct port_window_map map = maps[list];
	int i;
	for (i = 0; i < map.count; i++)
		if (map.bindings[i].element == element)
			remove_at(&map, i--);
	for (i = 0; i < bases[list].count; i++)
		if (bases[list].bindings[i].element == element)
		{
			insert_at(&map, map.count, element, &bases[list].bindings[i].input);
			take_from_others(&map, element, &bases[list].bindings[i].input);
		}
	write_list(list, &map);
}
