/* port/window/window_map.c: which key, mouse button or motion of the mouse
   drives which part of the gamepad. Play and menus have separate maps.
   Only the play map can name actions. A line can change a map or give
   a whole one (docs/controls.md, "Your own keys" and "The map"):

       lefttrigger:f, white:v, rightstick:mouseright
       keyboard,my map,a:space,b:q,...

   The first form is a list of changes. A button it names has just the keys the
   line gives it (none: no key), a key it gives away is taken from the button
   that had it, and all else stays. The second one, which begins with the word
   keyboard, is a whole map in the form of the gamepads' lines
   (port/runtime/docs/gamepads.md, "Maps for pads with another layout"): what it
   leaves out does nothing.

   The lines are read one after the other, each into the map as it is by then.
   A part of a line that cannot be read is left out, and a line of the log says
   which one and what would be right. The start programs look for those lines by
   their first words (port/runtime/launch_windows.c, port/runtime/linux/play.sh).

   Start with port_window_map_read. It reads the default map, the player's
   file and then the map setting. port_window_map_line reads one line and
   port_window_map_change applies its bindings. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "window_parts.h"
#include "../runtime/gamepad_maps.h" /* port_map_plain */

/* the port's own map (docs/controls.md, "The controls") */
static const char port_window_default_map[] =
	"keyboard,default,"
	"a:space,a:enter,b:q,b:backspace,x:e,x:r,y:1,y:wheelup,y:wheeldown,"
	"rightshoulder:g,leftshoulder:f,lefttrigger:mouseright,righttrigger:mouseleft,"
	"dpup:up,dpdown:down,dpleft:left,dpright:right,start:escape,back:tab,"
	"leftstick:lctrl,leftstick:c,rightstick:mousemiddle,rightstick:z,"
	"-lefty:w,+lefty:s,-leftx:a,+leftx:d,walk:lshift,"
	"rightx:mousex,righty:mousey,-righty:i,+righty:k,-rightx:j,+rightx:l,";

static const char port_window_menu_map[] =
	"keyboard,menus,"
	"dpup:w,dpup:up,dpdown:s,dpdown:down,dpleft:a,dpleft:left,dpright:d,dpright:right,"
	"a:space,a:enter,a:mouseleft,b:escape,b:backspace,b:b,y:tab,y:y,x:x,white:q,black:e,";

/* ---- the names ---- */

/* The names of what a map drives, one row for each number from PORT_WINDOW_A on, in
   the order of that enum (window_parts.h). name is the one in a gamepad's line,
   except for walk and the play actions, which belong to the window. plain is in plain words
   where the first says little: the console's pad has a black and a
   white button, and in such a line up is minus */
static const struct
{
	const char *name, *plain;
} port_window_elements[PORT_WINDOW_ELEMENTS] = {
	{"a", "a"}, {"b", "b"}, {"x", "x"}, {"y", "y"}, {"rightshoulder", "black"}, {"leftshoulder", "white"},
	{"lefttrigger", "lefttrigger"}, {"righttrigger", "righttrigger"},
	{"dpup", "dpup"}, {"dpdown", "dpdown"}, {"dpleft", "dpleft"}, {"dpright", "dpright"},
	{"start", "start"}, {"back", "back"}, {"leftstick", "leftstick"}, {"rightstick", "rightstick"},
	{"+leftx", "leftstickright"}, {"-leftx", "leftstickleft"}, {"+lefty", "leftstickdown"}, {"-lefty", "leftstickup"},
	{"+rightx", "rightstickright"}, {"-rightx", "rightstickleft"}, {"+righty", "rightstickdown"},
	{"-righty", "rightstickup"},
	{"leftx", "leftx"}, {"lefty", "lefty"}, {"rightx", "rightx"}, {"righty", "righty"}, {"walk", "walk"},
	/* The actions in window.h, in order. */
	{"zoom", "zoom"}, {"grenade", "grenade"}, {"leftweapon", "leftweapon"},
	{"boost", "boost"}, {"brake", "brake"}, {"handbrake", "handbrake"}, {"secondary", "secondary"},
	{"trick", "trick"}};

/* the keys by the USB standard's numbers (window_backend.h), and the mouse.
   Letters, digits and the keys that are only numbered have no row
   (port_window_key_numbered) */
static const struct
{
	const char *name;
	unsigned char kind;
	unsigned short code;
} port_window_inputs[] = {
	{"mouseleft", PORT_WINDOW_BUTTON, 1}, {"mousemiddle", PORT_WINDOW_BUTTON, 2}, {"mouseright", PORT_WINDOW_BUTTON, 3},
	{"mouse4", PORT_WINDOW_BUTTON, 4}, {"mouse5", PORT_WINDOW_BUTTON, 5},
	{"wheelup", PORT_WINDOW_WHEEL, PORT_WINDOW_WHEEL_UP}, {"wheeldown", PORT_WINDOW_WHEEL, PORT_WINDOW_WHEEL_DOWN},
	{"mousex", PORT_WINDOW_MOTION, 0}, {"mousey", PORT_WINDOW_MOTION, 1},
	{"space", PORT_WINDOW_KEY, 44}, {"enter", PORT_WINDOW_KEY, 40}, {"return", PORT_WINDOW_KEY, 40},
	{"escape", PORT_WINDOW_KEY, 41}, {"backspace", PORT_WINDOW_KEY, 42}, {"tab", PORT_WINDOW_KEY, 43},
	{"lshift", PORT_WINDOW_KEY, 225}, {"rshift", PORT_WINDOW_KEY, 229}, {"lctrl", PORT_WINDOW_KEY, 224},
	{"rctrl", PORT_WINDOW_KEY, 228}, {"lalt", PORT_WINDOW_KEY, 226}, {"ralt", PORT_WINDOW_KEY, 230},
	{"lgui", PORT_WINDOW_KEY, 227}, {"rgui", PORT_WINDOW_KEY, 231},
	{"up", PORT_WINDOW_KEY, 82}, {"down", PORT_WINDOW_KEY, 81}, {"left", PORT_WINDOW_KEY, 80},
	{"right", PORT_WINDOW_KEY, 79}, {"insert", PORT_WINDOW_KEY, 73}, {"delete", PORT_WINDOW_KEY, 76},
	{"home", PORT_WINDOW_KEY, 74}, {"end", PORT_WINDOW_KEY, 77}, {"pageup", PORT_WINDOW_KEY, 75},
	{"pagedown", PORT_WINDOW_KEY, 78}, {"minus", PORT_WINDOW_KEY, 45}, {"equals", PORT_WINDOW_KEY, 46},
	{"leftbracket", PORT_WINDOW_KEY, 47}, {"rightbracket", PORT_WINDOW_KEY, 48}, {"backslash", PORT_WINDOW_KEY, 49},
	{"semicolon", PORT_WINDOW_KEY, 51}, {"apostrophe", PORT_WINDOW_KEY, 52}, {"grave", PORT_WINDOW_KEY, 53},
	{"comma", PORT_WINDOW_KEY, 54}, {"period", PORT_WINDOW_KEY, 55}, {"slash", PORT_WINDOW_KEY, 56},
	{"capslock", PORT_WINDOW_KEY, 57}, {"numlock", PORT_WINDOW_KEY, 83}, {"scrolllock", PORT_WINDOW_KEY, 71},
	{"printscreen", PORT_WINDOW_KEY, 70}, {"pause", PORT_WINDOW_KEY, 72},
	{"kp_enter", PORT_WINDOW_KEY, 88}, {"kp_plus", PORT_WINDOW_KEY, 87}, {"kp_minus", PORT_WINDOW_KEY, 86},
	{"kp_multiply", PORT_WINDOW_KEY, 85}, {"kp_divide", PORT_WINDOW_KEY, 84}, {"kp_period", PORT_WINDOW_KEY, 99}};

#define PORT_WINDOW_INPUTS (sizeof(port_window_inputs) / sizeof(port_window_inputs[0]))

static int port_window_lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

int port_window_named(const char *text, size_t length, const char *name)
{
	size_t i;
	for (i = 0; i < length; i++)
		if (!name[i] || port_window_lower((unsigned char)text[i]) != name[i])
			return 0;
	return name[length] == 0;
}

/* a whole number of up to four digits below LIMIT, or -1 */
static int port_window_number(const char *text, size_t length, int limit)
{
	int value = 0;
	size_t i;
	if (!length || length > 4)
		return -1;
	for (i = 0; i < length; i++)
	{
		if (text[i] < '0' || text[i] > '9')
			return -1;
		value = value * 10 + (text[i] - '0');
	}
	return value < limit ? value : -1;
}

/* the keys whose numbers follow from their names, or -1: a to z are 4 to 29, 1 to
   9 and then 0 are 30 to 39, f1 to f12 are 58 to 69, kp1 to kp9 and then kp0 are
   89 to 98, and keyN is any key by its number */
static int port_window_key_numbered(const char *text, size_t length)
{
	const int first = length ? port_window_lower((unsigned char)text[0]) : 0;
	int number;
	if (length == 1 && first >= 'a' && first <= 'z')
		return 4 + first - 'a';
	if (length == 1 && first >= '0' && first <= '9')
		return first == '0' ? 39 : 30 + first - '1';
	if (first == 'f' && (number = port_window_number(text + 1, length - 1, 13)) > 0)
		return 58 + number - 1;
	if (length == 3 && port_window_named(text, 2, "kp") && (number = port_window_number(text + 2, 1, 10)) >= 0)
		return number ? 89 + number - 1 : 98;
	if (length > 3 && port_window_named(text, 3, "key"))
		return port_window_number(text + 3, length - 3, PORT_WINDOW_KEYS);
	return -1;
}

int port_window_input_named(const char *text, size_t length, struct port_window_input *input)
{
	const int key = port_window_key_numbered(text, length);
	size_t i;
	input->reversed = length > 1 && text[length - 1] == '~'; /* mousex~: the motion turned round */
	input->kind = PORT_WINDOW_KEY;
	input->code = (unsigned short)key;
	if (key >= 0)
		return 1;
	length -= input->reversed;
	for (i = 0; i < PORT_WINDOW_INPUTS; i++)
		if (port_window_named(text, length, port_window_inputs[i].name))
		{
			input->kind = port_window_inputs[i].kind;
			input->code = port_window_inputs[i].code;
			return !input->reversed || input->kind == PORT_WINDOW_MOTION;
		}
	return 0;
}

const char *port_window_element_name(int element)
{
	return port_window_elements[element].plain;
}

void port_window_input_name(const struct port_window_input *input, char *name, size_t size)
{
	const unsigned code = input->code;
	size_t i;
	for (i = 0; i < PORT_WINDOW_INPUTS; i++)
		if (port_window_inputs[i].kind == input->kind && port_window_inputs[i].code == code)
		{
			snprintf(name, size, "%s%s", port_window_inputs[i].name, input->reversed ? "~" : "");
			return;
		}
	if (code >= 4 && code < 30)
		snprintf(name, size, "%c", (char)('a' + code - 4));
	else if (code >= 30 && code < 40)
		snprintf(name, size, "%u", (code - 29) % 10);
	else if (code >= 58 && code < 70)
		snprintf(name, size, "f%u", code - 57);
	else if (code >= 89 && code < 99)
		snprintf(name, size, "kp%u", (code - 88) % 10);
	else
		snprintf(name, size, "key%u", code);
}

/* ---- the lines ---- */

/* a piece of a line, which ends by its length */
struct port_window_piece
{
	const char *at;
	size_t length;
};

/* the piece's place of its first C, or its length */
static size_t port_window_until(struct port_window_piece piece, char c)
{
	size_t length = 0;
	while (length < piece.length && piece.at[length] != c)
		length++;
	return length;
}

/* LENGTH letters from AT, without the blanks at their two ends */
static struct port_window_piece port_window_trimmed(const char *at, size_t length)
{
	struct port_window_piece piece = {at, length};
	while (piece.length && strchr(" \t\r\n", piece.at[0]))
	{
		piece.at++;
		piece.length--;
	}
	while (piece.length && strchr(" \t\r\n", piece.at[piece.length - 1]))
		piece.length--;
	return piece;
}

/* Takes the next field off the front of LINE, without the blanks at its two ends.
   Commas separate the fields. Returns 1, or 0 when no field is left */
static int port_window_field(struct port_window_piece *line, struct port_window_piece *field)
{
	const size_t length = port_window_until(*line, ',');
	if (!line->at)
		return 0;
	*field = port_window_trimmed(line->at, length);
	line->at = length < line->length ? line->at + length + 1 : NULL;
	line->length = line->at ? line->length - length - 1 : 0;
	return 1;
}

/* Split a field at its first colon and trim both sides. Return 0 if there is no colon. */
static int port_window_split_field(struct port_window_piece field, struct port_window_piece *left,
	struct port_window_piece *right)
{
	const size_t colon = port_window_until(field, ':');
	if (colon == field.length)
		return 0;
	*left = port_window_trimmed(field.at, colon);
	*right = port_window_trimmed(field.at + colon + 1, field.length - colon - 1);
	return 1;
}

/* a line can be for one system alone: platform:Windows, platform:Linux, platform:Mac */
#ifdef _WIN32
#define PORT_WINDOW_SYSTEM "windows"
#elif defined(__APPLE__)
#define PORT_WINDOW_SYSTEM "mac"
#else
#define PORT_WINDOW_SYSTEM "linux"
#endif
/* Recognizes a platform field and sets *here to say whether it names this system. */
static int port_window_is_platform(struct port_window_piece field, int *here)
{
	struct port_window_piece word, system;
	if (!port_window_split_field(field, &word, &system) || !port_window_named(word.at, word.length, "platform"))
		return 0;
	*here = port_window_named(system.at, system.length, PORT_WINDOW_SYSTEM);
	return 1;
}

/* Whether a line is a gamepad's, by its first field: the pad's number of 32
   hexadecimal digits, or the word xinput. A file of a player's may hold both
   kinds, and each side reads its own */
static int port_window_is_gamepads(struct port_window_piece first)
{
	size_t i;
	if (port_window_named(first.at, first.length, "xinput"))
		return 1;
	for (i = 0; i < first.length; i++)
		if (!strchr("0123456789abcdef", port_window_lower((unsigned char)first.at[i])))
			return 0;
	return first.length == 32;
}

/* whether a line is one for the keyboard of this system */
static int port_window_is_for_keys(struct port_window_piece line)
{
	struct port_window_piece field;
	int first = 1, here = 1;
	if (!line.length || line.at[0] == '#')
		return 0;
	while (port_window_field(&line, &field))
	{
		if (first && port_window_is_gamepads(field))
			return 0;
		if (port_window_is_platform(field, &here) && !here)
			return 0;
		first = 0;
	}
	return 1;
}

/* ---- the pairs of a line, button:key ---- */

/* Marks a pair whose input is the word none. It removes the button's old
   bindings. The marker stays in the temporary map of changes and never
   enters the player's map. */
#define PORT_WINDOW_NO_KEY 255

static int port_window_element_named(struct port_window_piece name)
{
	int element;
	for (element = 0; element < PORT_WINDOW_ELEMENTS; element++)
		if (port_window_named(name.at, name.length, port_window_elements[element].name) ||
			port_window_named(name.at, name.length, port_window_elements[element].plain))
			return element;
	return -1;
}

/* Append NAME to the comma-separated list in TEXT. */
static void port_window_name_add(char *text, size_t room, const char *name)
{
	const size_t length = strlen(text);
	snprintf(text + length, room - length, "%s%s", length ? ", " : "", name);
}

/* what is wrong with a name in the button's place */
static void port_window_no_button(char *why, size_t room, struct port_window_piece button,
	struct port_window_piece key, int menu)
{
	struct port_window_input input;
	char names[500] = "";
	const int limit = menu ? PORT_WINDOW_FIRST_ACTION : PORT_WINDOW_ELEMENTS;
	int element = port_window_element_named(key);
	if (element >= 0 && element < limit && port_window_input_named(button.at, button.length, &input))
	{
		snprintf(why, room, "the button comes first, so write %.*s:%.*s", (int)key.length, key.at, (int)button.length,
			button.at);
		return;
	}
	for (element = 0; element < PORT_WINDOW_FIRST_ACTION; element++)
		port_window_name_add(names, sizeof(names), port_window_elements[element].plain);
	snprintf(why, room, "the part before the colon is no button of the gamepad. The buttons are %s", names);
	if (!menu)
	{
		names[0] = 0;
		for (; element < limit; element++)
			port_window_name_add(names, sizeof(names), port_window_elements[element].plain);
		snprintf(why + strlen(why), room - strlen(why), ". The play actions are %s", names);
	}
}

/* Writes an explanation of an unknown key name and a list of valid names into why. */
static void port_window_no_key(char *why, size_t room)
{
	char names[700] = "";
	size_t i;
	for (i = 0; i < PORT_WINDOW_INPUTS; i++)
		if (port_window_inputs[i].kind != PORT_WINDOW_MOTION)
			port_window_name_add(names, sizeof(names), port_window_inputs[i].name);
	snprintf(why, room, "The name after the colon is not a valid key. "
		"The keys are a to z, 0 to 9, f1 to f12, %s, kp0 to kp9, key0 to key%d for any key by its number, "
		"and none for no key", names, PORT_WINDOW_KEYS - 1);
}

/* what a pair binds: 1, or 0 with WHY it cannot be used and what would be right */
static int port_window_pair(struct port_window_piece pair, unsigned own_key, int menu,
	struct port_window_binding *binding, char *why, size_t room)
{
	struct port_window_piece button, key;
	int element, by_mouse;
	if (!port_window_split_field(pair, &button, &key))
	{
		snprintf(why, room, "it has no colon. Write button:key, as in a:space; a whole map begins with the word keyboard "
			"and a comma");
		return 0;
	}
	element = port_window_element_named(button);
	by_mouse = element >= PORT_WINDOW_AXES && element < PORT_WINDOW_WALK;
	why[0] = 0;
	if (port_window_until(key, ':') < key.length)
		snprintf(why, room, "it has two colons. A comma goes between two pairs, as in a:space, b:q");
	else if (element < 0)
		port_window_no_button(why, room, button, key, menu);
	else if (menu && element >= PORT_WINDOW_FIRST_ACTION)
		snprintf(why, room, "actions belong in HALO2_PORT_WINDOW_MAP. Use a gamepad button in HALO2_PORT_WINDOW_MENU_MAP");
	else if (port_window_named(key.at, key.length, "none"))
		binding->input = (struct port_window_input){.kind = PORT_WINDOW_NO_KEY};
	else if (!port_window_input_named(key.at, key.length, &binding->input))
		port_window_no_key(why, room);
	else if (by_mouse && binding->input.kind != PORT_WINDOW_MOTION)
		snprintf(why, room, "%.*s is a stick moved by the mouse, by mousex or mousey. A key pushes a stick to one side: "
			"leftstickup, rightstickleft and so on", (int)button.length, button.at);
	else if (!by_mouse && binding->input.kind == PORT_WINDOW_MOTION)
		snprintf(why, room, "the mouse's motion moves a stick alone: leftx, lefty, rightx or righty");
	else if (binding->input.kind == PORT_WINDOW_KEY && binding->input.code == own_key)
		snprintf(why, room, "%.*s switches the full screen. HALO2_PORT_WINDOW_FULLSCREEN_KEY gives that another key",
			(int)key.length, key.at);
	binding->element = (unsigned char)element;
	return !why[0];
}

static int port_window_same_input(const struct port_window_binding *a, const struct port_window_binding *b)
{
	return a->input.kind == b->input.kind && a->input.code == b->input.code;
}

/* Resolve the play actions in line order. Only the first applicable
   action on a key has a button. Direct button bindings still combine. */
void port_window_map_actions(struct port_window_map *map, const struct port_window_actions *actions)
{
	for (int i = 0; i < map->count; i++)
	{
		struct port_window_binding *binding = &map->bindings[i];
		if (binding->element < PORT_WINDOW_FIRST_ACTION)
			continue;
		binding->action_button = actions->button[binding->element - PORT_WINDOW_FIRST_ACTION];
		for (int j = 0; j < i && binding->action_button >= 0; j++)
		{
			const struct port_window_binding *earlier = &map->bindings[j];
			if (earlier->element >= PORT_WINDOW_FIRST_ACTION && earlier->action_button >= 0 &&
				port_window_same_input(earlier, binding))
				binding->action_button = -1;
		}
	}
}

/* Adds a binding and returns 1 if it fits or is already present.
   Returns 0 only if a new binding needs space in a full map.
   For the same gamepad element, input kind and code, the first binding
   wins even if the next one reverses the mouse motion. */
static int port_window_map_add(struct port_window_map *map, const struct port_window_binding *binding)
{
	int i;
	for (i = 0; i < map->count; i++)
		if (map->bindings[i].element == binding->element && port_window_same_input(&map->bindings[i], binding))
			return 1;
	if (map->count == PORT_WINDOW_BINDINGS)
		return 0;
	map->bindings[map->count++] = *binding;
	return 1;
}

/* Adds the pairs of a line to MAP. For a whole map, LINE starts after the
   first two fields ("keyboard" and the map name).
   A pair that cannot be used is left out, and a line of the log says why */
static void port_window_map_pairs(struct port_window_map *map, struct port_window_piece line, unsigned own_key,
	int menu)
{
	struct port_window_piece pair;
	struct port_window_binding binding = {.by_player = 1, .action_button = -1};
	char why[900], note[1100];
	int here;
	while (port_window_field(&line, &pair))
	{
		if (!pair.length || port_window_is_platform(pair, &here))
			continue;
		if (port_window_pair(pair, own_key, menu, &binding, why, sizeof(why)))
		{
			if (port_window_map_add(map, &binding))
				continue;
			snprintf(why, sizeof(why), "a map holds %d pairs at most", PORT_WINDOW_BINDINGS);
		}
		snprintf(note, sizeof(note), "map: \"%.*s\" is left out: %s", pair.length < 100 ? (int)pair.length : 100, pair.at, why);
		port_window_note(note);
	}
}

/* ---- the map ---- */

/* Return 1 when the map names this element, even if a change binds it to none. */
static int port_window_map_has_element(const struct port_window_map *map, int element)
{
	int i;
	for (i = 0; i < map->count; i++)
		if (map->bindings[i].element == element)
			return 1;
	return 0;
}

/* Return 1 when any element uses this input, regardless of the direction of mouse motion. */
static int port_window_map_has_input(const struct port_window_map *map, const struct port_window_binding *binding)
{
	int i;
	for (i = 0; i < map->count; i++)
		if (port_window_same_input(&map->bindings[i], binding))
			return 1;
	return 0;
}

/* whether nothing drives this part of the gamepad. A stick's side has the mouse
   as well: there are eight sides, two to an axis */
static int port_window_is_bare(const struct port_window_map *map, int element)
{
	const int side = element - PORT_WINDOW_STICK_SIDES;
	return !port_window_map_has_element(map, element) &&
		!(element >= PORT_WINDOW_STICK_SIDES && element < PORT_WINDOW_AXES &&
			port_window_map_has_element(map, PORT_WINDOW_AXES + side / 2));
}

/* a line's changes made: the buttons they name lose the keys they had, and
   every button loses the keys they give away. A whole map is a change to an
   empty one */
static void port_window_map_change(struct port_window_map *map, const struct port_window_map *changes)
{
	const struct port_window_map before = *map;
	char bare[500] = "", note[600];
	int i;
	map->count = 0;
	for (i = 0; i < before.count; i++)
		if (!port_window_map_has_element(changes, before.bindings[i].element) &&
			!port_window_map_has_input(changes, &before.bindings[i]))
			map->bindings[map->count++] = before.bindings[i];
	for (i = 0; i < changes->count; i++)
		if (changes->bindings[i].input.kind != PORT_WINDOW_NO_KEY && !port_window_map_add(map, &changes->bindings[i]))
		{
			snprintf(note, sizeof(note), "map: \"%s\" is left out in part: a map holds %d pairs at most",
				port_window_elements[changes->bindings[i].element].plain, PORT_WINDOW_BINDINGS);
			port_window_note(note);
		}
	/* a player who gives a key away may not think of what it did before */
	for (i = 0; i < PORT_WINDOW_ELEMENTS; i++)
		if (port_window_is_bare(map, i) && !port_window_is_bare(&before, i) && !port_window_map_has_element(changes, i))
			port_window_name_add(bare, sizeof(bare), port_window_elements[i].plain);
	if (bare[0])
	{
		snprintf(note, sizeof(note), "map: no key is left for %s, since other buttons were given theirs", bare);
		port_window_note(note);
	}
}

/* Applies one line to the map. Returns 1 if the line is for this system's
   keyboard, even if no pair is usable. Returns 0 for other lines.
   A whole map clears the previous map before the pairs are checked. */
static int port_window_map_line(struct port_window_map *map, const char *text, size_t length, unsigned own_key,
	int menu)
{
	struct port_window_piece line = port_window_trimmed(text, length), rest = line, first, name;
	struct port_window_map changes = {.count = 0};
	int whole;
	if (!port_window_is_for_keys(line))
		return 0;
	port_window_field(&rest, &first);
	whole = port_window_named(first.at, first.length, "keyboard");
	if (whole)
	{
		map->count = 0;
		map->name[0] = 0;
		line = rest;
		/* Leave room to append ", changed" to the map name. */
		if (port_window_field(&line, &name))
			snprintf(map->name, sizeof(map->name), "%.*s", name.length < 50 ? (int)name.length : 50, name.at);
	}
	port_window_map_pairs(&changes, line, own_key, menu);
	port_window_map_change(map, &changes);
	if (!whole && changes.count && !strstr(map->name, ", changed"))
		snprintf(map->name + strlen(map->name), sizeof(map->name) - strlen(map->name), ", changed");
	return 1;
}

/* the lines of a text read into the map; 0 when none is for the keyboard of this system */
static int port_window_map_lines(struct port_window_map *map, const char *text, size_t length, unsigned own_key,
	int menu)
{
	struct port_window_piece rest = {text, length};
	int found = 0;
	while (rest.length)
	{
		const size_t line = port_window_until(rest, '\n');
		const size_t consumed = line + (line < rest.length);
		found |= port_window_map_line(map, rest.at, line, own_key, menu);
		rest.at += consumed;
		rest.length -= consumed;
	}
	return found;
}

/* Returns a file's text and puts its length in *LENGTH. No zero byte ends the text.
   A byte order mark is taken off, and UTF-16 with one becomes plain letters. The
   caller frees the text. NULL on failure to open, seek or allocate */
static char *port_window_file_text(const char *path, size_t *length)
{
	FILE *file = fopen(path, "rb");
	char *text = NULL;
	long size;
	if (!file)
		return NULL;
	if (fseek(file, 0, SEEK_END) == 0 && (size = ftell(file)) >= 0 && fseek(file, 0, SEEK_SET) == 0 &&
		(text = malloc((size_t)size + 1)) != NULL)
		*length = port_map_plain(text, fread(text, 1, (size_t)size, file));
	fclose(file);
	return text;
}

/* the lines of HALO2_PORT_WINDOW_MAP_FILE */
static void port_window_map_file(struct port_window_map *map, const char *path, unsigned own_key)
{
	size_t length = 0;
	char *text = port_window_file_text(path, &length), note[260];
	if (!text || !port_window_map_lines(map, text, length, own_key, 0))
	{
		snprintf(note, sizeof(note), text ? "map: the file %.100s has no line for the keyboard on this system" :
			"map: the file %.100s cannot be read, so its keys do not count. See whether it is there under that name", path);
		port_window_note(note);
	}
	free(text);
}

/* Load a built-in map and mark its bindings as defaults. The window
   takes the full-screen key first even if it has a default binding. */
static void port_window_defaults(struct port_window_map *map, const char *line)
{
	port_window_map_line(map, line, strlen(line), PORT_WINDOW_KEYS, 0);
	for (int i = 0; i < map->count; i++)
		map->bindings[i].by_player = 0;
}

/* Inherit the player's remaining bindings from play except for actions,
   then fill unused inputs from the menu defaults. This keeps old maps
   working in menus, including keys assigned to two buttons. */
static void port_window_inherit_keys(struct port_window_map *menu, const struct port_window_map *play)
{
	const struct port_window_map defaults = *menu;
	menu->count = 0;
	for (int i = 0; i < play->count; i++)
		if (play->bindings[i].by_player && play->bindings[i].element < PORT_WINDOW_FIRST_ACTION)
			port_window_map_add(menu, &play->bindings[i]);
	for (int i = 0; i < defaults.count; i++)
		if (!port_window_map_has_input(menu, &defaults.bindings[i]) && !port_window_map_add(menu, &defaults.bindings[i]))
		{
			port_window_note("map: the player's keys leave no room for all the usual menu keys");
			break;
		}
}

void port_window_map_read(struct port_window_map *map, struct port_window_map *menu, unsigned own_key)
{
	const char *path = port_window_setting("HALO2_PORT_WINDOW_MAP_FILE");
	const char *lines = port_window_setting("HALO2_PORT_WINDOW_MAP");
	const char *menus = port_window_setting("HALO2_PORT_WINDOW_MENU_MAP");
	port_window_defaults(map, port_window_default_map);
	if (path)
		port_window_map_file(map, path, own_key);
	/* One line in the settings file. An environment variable can hold more. */
	if (lines && !port_window_map_lines(map, lines, strlen(lines), own_key, 0))
		port_window_note("map: HALO2_PORT_WINDOW_MAP has no line for the keyboard on this system");

	port_window_defaults(menu, port_window_menu_map);
	if (menus && port_window_map_lines(menu, menus, strlen(menus), own_key, 1))
		return;
	if (menus)
		port_window_note("map: HALO2_PORT_WINDOW_MENU_MAP has no line for the keyboard on this system");
	port_window_inherit_keys(menu, map);
}
