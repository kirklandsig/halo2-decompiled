/* port/window/window_test_map.c tests how window_map.c reads a player's
   key map. The test supplies the settings and checks the resulting map
   and log messages. It also checks which input names the reader accepts
   and which input each name selects.

   Start at main for the groups of tests. changes saves the default map
   in default_map so rest can check which buttons keep their original keys.

       made_up_map [FILE]

   The test overwrites and removes FILE (by default window_test_map.txt). */

#include <stdio.h>
#include <string.h>

#include "window_parts.h"

#ifdef _WIN32
#define HERE "windows"
#define ELSEWHERE "Linux"
#else
#define HERE "linux"
#define ELSEWHERE "Windows"
#endif
#define F11 68

static int failed;
static const char *setting, *file_setting, *menu_setting;
static char said[8000];
static int notes;
static struct port_window_map default_map, map, menu;

static void check(int good, const char *what)
{
	printf("%s map %s\n", good ? "PASS" : "FAIL", what);
	failed += !good;
}

const char *port_window_setting(const char *name)
{
	return strcmp(name, "HALO2_PORT_WINDOW_MENU_MAP") == 0 ? menu_setting :
		strcmp(name, "HALO2_PORT_WINDOW_MAP") == 0 ? setting :
		strcmp(name, "HALO2_PORT_WINDOW_MAP_FILE") == 0 ? file_setting : NULL;
}

/* Record a message unless its text already appears anywhere in the test log.
   window.c checks for an exact match with a previous message. */
void port_window_note(const char *text)
{
	if (strstr(said, text))
		return;
	notes++;
	snprintf(said + strlen(said), sizeof(said) - strlen(said), "%s\n", text);
}

/* Read the play and menu maps as the window does when it opens.
   file is the path in HALO2_PORT_WINDOW_MAP_FILE and line is the text
   of HALO2_PORT_WINDOW_MAP (NULL if unset). menu_setting supplies
   HALO2_PORT_WINDOW_MENU_MAP. The messages are in said and their
   number is in notes. */
static void start(const char *file, const char *line)
{
	file_setting = file;
	setting = line;
	notes = 0;
	said[0] = 0;
	memset(&map, 0, sizeof(map));
	port_window_map_read(&map, &menu, F11);
}

static int keys(const struct port_window_map *of, int element)
{
	int i, count = 0;
	for (i = 0; i < of->count; i++)
		count += of->bindings[i].element == element;
	return count;
}

static int has(const struct port_window_map *of, int element, const struct port_window_input *input)
{
	int i;
	for (i = 0; i < of->count; i++)
		if (of->bindings[i].element == element && memcmp(&of->bindings[i].input, input, sizeof(*input)) == 0)
			return 1;
	return 0;
}

/* Return true if the button has exactly the listed inputs. Separate the
   names with spaces. Each name must select a different input. */
static int just_in(const struct port_window_map *of, int element, const char *names)
{
	int count = 0;
	while (*names)
	{
		struct port_window_input input = {0};
		const size_t length = strcspn(names, " ");
		if (!port_window_input_named(names, length, &input) || !has(of, element, &input))
			return 0;
		names += length + (names[length] == ' ');
		count++;
	}
	return keys(of, element) == count;
}

static int just(int element, const char *names)
{
	return just_in(&map, element, names);
}

/* whether every button but these (-1 for none) has the keys of the port's own map */
static int rest(int first, int second, int third)
{
	int element, i;
	for (element = 0; element < PORT_WINDOW_ELEMENTS; element++)
	{
		if (element == first || element == second || element == third)
			continue;
		if (keys(&map, element) != keys(&default_map, element))
			return 0;
		for (i = 0; i < default_map.count; i++)
			if (default_map.bindings[i].element == element && !has(&map, element, &default_map.bindings[i].input))
				return 0;
	}
	return 1;
}

static void names(void)
{
	/* the USB key numbers, numbered keys and mouse inputs */
	static const struct { const char *name; int kind, code; } known[] = {
		{"a", PORT_WINDOW_KEY, 4}, {"Z", PORT_WINDOW_KEY, 29}, {"1", PORT_WINDOW_KEY, 30}, {"0", PORT_WINDOW_KEY, 39},
		{"f1", PORT_WINDOW_KEY, 58}, {"F12", PORT_WINDOW_KEY, 69}, {"kp1", PORT_WINDOW_KEY, 89}, {"kp0", PORT_WINDOW_KEY, 98},
		{"enter", PORT_WINDOW_KEY, 40}, {"Space", PORT_WINDOW_KEY, 44}, {"kp_enter", PORT_WINDOW_KEY, 88},
		{"lshift", PORT_WINDOW_KEY, 225}, {"key0", PORT_WINDOW_KEY, 0}, {"key511", PORT_WINDOW_KEY, 511},
		{"mouseleft", PORT_WINDOW_BUTTON, 1}, {"MouseRight", PORT_WINDOW_BUTTON, 3}, {"mouse5", PORT_WINDOW_BUTTON, 5},
		{"wheelup", PORT_WINDOW_WHEEL, 1}, {"wheeldown", PORT_WINDOW_WHEEL, 2}, {"mousex", PORT_WINDOW_MOTION, 0}};
	static const char *const none[] = {"", "f0", "f13", "kp", "kp10", "key", "key512", "key-1", "shift", "mouse6", "space~",
		"a~", "~", "spac", "spaces"};
	struct port_window_input input;
	size_t i;
	int good = 1;
	for (i = 0; i < sizeof(known) / sizeof(known[0]); i++)
		good &= port_window_input_named(known[i].name, strlen(known[i].name), &input) && input.kind == known[i].kind &&
			input.code == known[i].code && !input.reversed;
	for (i = 0; i < sizeof(none) / sizeof(none[0]); i++)
		good &= !port_window_input_named(none[i], strlen(none[i]), &input);
	good &= port_window_input_named("mousey~", 7, &input) && input.kind == PORT_WINDOW_MOTION && input.code == 1 &&
		input.reversed;
	check(good, "a key by its name has its number, and what is no name is none");
}

/* Return true if the left trigger, white and the right stick's button have
   just the keys that changes gives them. Both spellings of the setting must
   replace the same three bindings. */
static int has_three_replacements(void)
{
	return just(PORT_WINDOW_LEFT_TRIGGER, "f") && just(PORT_WINDOW_WHITE, "v") &&
		just(PORT_WINDOW_RIGHT_THUMB, "mouseright");
}

/* Return true if every button but those three has the keys of the default map.
   This is separate so a failure identifies which part changed. */
static int other_bindings_unchanged(void)
{
	return rest(PORT_WINDOW_LEFT_TRIGGER, PORT_WINDOW_WHITE, PORT_WINDOW_RIGHT_THUMB);
}

static void changes(void)
{
	/* Mouse motion controls both directions of the axis. */
	enum { RIGHT_STICK_VERTICAL = PORT_WINDOW_RIGHT_STICK + 1 };

	start(NULL, NULL);
	default_map = map;
	check(default_map.count == 34 && strcmp(default_map.name, "default") == 0 && !notes,
		"with nothing set the port's own map stands");

	start(NULL, "lefttrigger:f, white:v, rightstick:mouseright");
	check(has_three_replacements(), "three changes: each button has just the key it was given, which another button had");
	check(other_bindings_unchanged(), "and all other buttons have their own");
	check(!notes && strcmp(map.name, "default, changed") == 0, "the map says that it was changed, and nothing is wrong with it");

	start(NULL, " LEFTTRIGGER:F  ,LeftShoulder : V ,\tRightStick:  MouseRight , ");
	check(has_three_replacements() && other_bindings_unchanged() && !notes,
		"spaces and capital letters change nothing, and a gamepad line's name for white is as good");

	start(NULL, "x:e,x:e,x:mouse4,b:e");
	check(just(PORT_WINDOW_X, "e mouse4") && just(PORT_WINDOW_B, "e") && !notes,
		"a button can have several keys, and one key two buttons, where the line says so");

	start(NULL, "leftstickup:up,leftstickdown:down,leftstickleft:left,leftstickright:right");
	check(just(PORT_WINDOW_LEFT_STICK_UP, "up") && just(PORT_WINDOW_LEFT_STICK_DOWN, "down") &&
		just(PORT_WINDOW_LEFT_STICK_LEFT, "left") && just(PORT_WINDOW_LEFT_STICK_RIGHT, "right"),
		"the left stick in plain words: up is up");
	check(notes == 1 && strstr(said, "map: no key is left for dpup, dpdown, dpleft, dpright, since"),
		"one line names the buttons that have no key any more");

	start(NULL, "b:k,white:l");
	check(just(PORT_WINDOW_B, "k") && !keys(&map, PORT_WINDOW_RIGHT_STICK_DOWN) && !notes,
		"a key of the right stick given away is nothing to tell: the mouse moves that stick");

	start(NULL, "righty:mousey~");
	check(!notes && keys(&map, RIGHT_STICK_VERTICAL) == 1 && rest(RIGHT_STICK_VERTICAL, -1, -1),
		"the mouse's motion turned round takes the place of the motion");
}

static void write_file(const char *name, const char *text)
{
	FILE *file = fopen(name, "wb");
	if (file)
	{
		fputs(text, file);
		fclose(file);
	}
}

/* Write the ASCII test text as UTF-16 with a byte order mark, as an editor
   might save it. Write the high byte first if high_first is true and the
   low byte first otherwise. */
static void write_wide_file(const char *name, const char *text, int high_first)
{
	FILE *file = fopen(name, "wb");
	if (!file)
		return;
	fputs(high_first ? "\xfe\xff" : "\xff\xfe", file);
	for (; *text; text++)
	{
		fputc(high_first ? 0 : *text, file);
		fputc(high_first ? *text : 0, file);
	}
	fclose(file);
}

/* Check the word none, for a button that is to be out of reach. The test
   overwrites and removes the map file. */
static void no_key(const char *file)
{
	start(NULL, "back:none");
	check(!keys(&map, PORT_WINDOW_BACK) && rest(PORT_WINDOW_BACK, -1, -1) && !notes &&
		strcmp(map.name, "default, changed") == 0,
		"back:none: the button has no key, all others keep theirs, and there is nothing to tell");

	start(NULL, "Back : NONE, walk:none, a:tab");
	check(!keys(&map, PORT_WINDOW_BACK) && !keys(&map, PORT_WINDOW_WALK) && just(PORT_WINDOW_A, "tab") &&
		rest(PORT_WINDOW_BACK, PORT_WINDOW_WALK, PORT_WINDOW_A) && !notes,
		"beside other changes, in capital letters and for the walk key: the key that is free now can be another button's");

	start(NULL, "rightx:none, rightstickup:none");
	check(!keys(&map, PORT_WINDOW_RIGHT_STICK) && !keys(&map, PORT_WINDOW_RIGHT_STICK_UP) &&
		rest(PORT_WINDOW_RIGHT_STICK, PORT_WINDOW_RIGHT_STICK_UP, -1) && !notes,
		"the mouse taken off a stick's way across, and the key off one of its sides");

	start(NULL, "back:none, dpup:q, b:up");
	check(!keys(&map, PORT_WINDOW_BACK) && just(PORT_WINDOW_DPAD_UP, "q") && just(PORT_WINDOW_B, "up") && !notes,
		"two buttons that change their keys beside it");

	start(NULL, "back:none, x:enter, x:space");
	check(notes == 1 && strstr(said, "map: no key is left for a, since"),
		"a button that lost its keys to another is told all the same, and the one with none is not");

	write_file(file, "back:none\nback:t\nstart:none\n");
	start(file, NULL);
	check(just(PORT_WINDOW_BACK, "t") && !keys(&map, PORT_WINDOW_START) &&
		rest(PORT_WINDOW_BACK, PORT_WINDOW_START, -1) && !notes,
		"a later line gives the button a key again");
	remove(file);

	start(NULL, "keyboard,Mine,a:k,b:none");
	check(just(PORT_WINDOW_A, "k") && map.count == 1 && strcmp(map.name, "Mine") == 0 && !notes,
		"in a whole map it says what leaving the button out says");
}

/* Check that the reader rejects one invalid pair and logs one message
   that names the pair and contains the expected advice in right.
   The valid pair beside it must take effect and all other bindings
   must stay the same. */
static void slip(const char *part, const char *right)
{
	char line[200], what[300];
	snprintf(line, sizeof(line), "%s, black:b", part);
	start(NULL, line);
	snprintf(line, sizeof(line), "map: \"%s\" is left out: ", part);
	snprintf(what, sizeof(what), "\"%s\": one line names it and what would be right, the button keeps its keys, and the "
		"line's other part counts", part);
	check(notes == 1 && strncmp(said, line, strlen(line)) == 0 && strstr(said, right) && just(PORT_WINDOW_BLACK, "b") &&
		just(PORT_WINDOW_B, "q backspace") && rest(PORT_WINDOW_BLACK, -1, -1), what);
}

static void slips(void)
{
	slip("lefttriger:f", "is no button of the gamepad. The buttons are a, b, x, y, black, white, lefttrigger, ");
	slip("leftwepon:f", "leftweapon");
	slip("zoom:mousey", "the mouse's motion moves a stick alone");
	slip("white:mousright", "The name after the colon is not a valid key. "
		"The keys are a to z, 0 to 9, f1 to f12, mouseleft, ");
	slip("white:shift", "lshift, rshift, ");
	slip("white:nokey", "and none for no key\n");
	slip("none:v", "is no button of the gamepad. ");
	slip("white:", "The name after the colon is not a valid key. ");
	slip("white", "it has no colon. Write button:key, as in a:space");
	slip(":v", "is no button of the gamepad. ");
	slip("f:lefttrigger", "write lefttrigger:f\n");
	slip("white:v lefttrigger:f", "A comma goes between two pairs");
	slip("rightx:l", "A key pushes a stick to one side: ");
	slip("a:mousex", "the mouse's motion moves a stick alone: ");
	slip("start:f11", "f11 switches the full screen. HALO2_PORT_WINDOW_FULLSCREEN_KEY gives that another key");
}

static void lines(const char *file)
{
	start(NULL, "keyboard,Mine,a:k,b : l,guide:h,");
	check(just(PORT_WINDOW_A, "k") && just(PORT_WINDOW_B, "l") && map.count == 2 && strcmp(map.name, "Mine") == 0,
		"a line that begins with the word keyboard is a whole map: what it leaves out does nothing");
	check(notes == 1 && strstr(said, "map: \"guide:h\" is left out: "), "and what the console's pad has not is told");

	start(NULL, "keybord,Mine,a:k");
	check(notes == 2 && strstr(said, "map: \"keybord\" is left out: it has no colon.") &&
		strstr(said, "a whole map begins with the word keyboard") && just(PORT_WINDOW_A, "k"),
		"the word keyboard misspelt: the log says how a whole map begins");

	start(NULL, "a:k, platform:" ELSEWHERE);
	check(rest(-1, -1, -1) && notes == 1 && strstr(said, "HALO2_PORT_WINDOW_MAP has no line for the keyboard on this system"),
		"a line for the other system changes nothing here, and the log says that there was none for this one");
	start(NULL, "a:k, platform : " HERE);
	check(just(PORT_WINDOW_A, "k") && !notes, "and one for this system counts");
	start(NULL, "03000000de2800000112000001000000,Some pad,a:b0,b:b1");
	check(rest(-1, -1, -1) && notes == 1, "a gamepad's line is none for the keyboard");

	write_file(file, "\xef\xbb\xbf# my keys\r\n03000000de2800000112000001000000,Some pad,a:b0,b:b1,\r\n\r\n"
		"lefttrigger:f\r\nwhite:v\r\n");
	start(file, NULL);
	check(just(PORT_WINDOW_LEFT_TRIGGER, "f") && just(PORT_WINDOW_WHITE, "v") &&
		rest(PORT_WINDOW_LEFT_TRIGGER, PORT_WINDOW_WHITE, -1),
		"a file with a change on each line, beside a remark and a gamepad's line");
	check(notes == 1 && strstr(said, "no key is left for white"),
		"(between the two, white had none, and that is all that is said)");
	for (int high_first = 0; high_first < 2; high_first++)
	{
		write_wide_file(file, "# my keys\r\nlefttrigger:f, white:v\r\nback:none\r\n", high_first);
		start(file, NULL);
		check(just(PORT_WINDOW_LEFT_TRIGGER, "f") && just(PORT_WINDOW_WHITE, "v") && !keys(&map, PORT_WINDOW_BACK) &&
			rest(PORT_WINDOW_LEFT_TRIGGER, PORT_WINDOW_WHITE, PORT_WINDOW_BACK) && !notes,
			high_first ? "and with the two halves of a letter the other way round" :
			"a file saved as UTF-16, as some editors of Windows do");
	}
	write_file(file, "keyboard,first,a:space,\nkeyboard,Mine,a:k,b:l\n");
	start(file, "a:j");
	check(just(PORT_WINDOW_A, "j") && just(PORT_WINDOW_B, "l") && map.count == 2 &&
		strcmp(map.name, "Mine, changed") == 0 && !notes,
		"the last whole map of a file rules, and the setting's change is made to that");
	write_file(file, "# nothing yet\n");
	start(file, NULL);
	check(rest(-1, -1, -1) && notes == 1 && strstr(said, "has no line for the keyboard on this system"),
		"a file with no line: the log says so, and the port's own map stands");
	remove(file);
	start(file, "a:k");
	check(just(PORT_WINDOW_A, "k") && notes == 1 && strstr(said, "cannot be read"),
		"a file that is not there: the setting's line still counts");
}

/* Request the given number of distinct keys for A in one line. The keys count
   up from key300, so the 129th is key428, one more than a map holds. */
static void start_with_numbered_keys(const char *prefix, int count)
{
	static char line[4000];
	int i;
	snprintf(line, sizeof(line), "%s", prefix);
	for (i = 0; i < count; i++)
		snprintf(line + strlen(line), sizeof(line) - strlen(line), "a:key%d,", 300 + i);
	start(NULL, line);
}

/* more pairs than a map has room for, in one line and beside the keys that stay */
static void full(void)
{
	start_with_numbered_keys("", PORT_WINDOW_BINDINGS + 1);
	check(notes == 2 && strstr(said, "map: \"a:key428\" is left out: a map holds 128 pairs at most") &&
		map.count == PORT_WINDOW_BINDINGS, "a line of more pairs than a map holds: the last one is told");

	start_with_numbered_keys("", 100);
	check(notes == 1 && strstr(said, "map: \"a\" is left out in part: a map holds 128 pairs at most") &&
		map.count == PORT_WINDOW_BINDINGS,
		"a hundred keys for one button beside the port's own map: the log names the button that did not get them all");

	start_with_numbered_keys("keyboard,full,", PORT_WINDOW_BINDINGS);
	check(keys(&menu, PORT_WINDOW_A) == PORT_WINDOW_BINDINGS && notes == 1 &&
		strstr(said, "no room for all the usual menu keys"),
		"a full play map keeps every assigned key and warns once about missing menu defaults");
}

static int default_menu_matches(void)
{
	return menu.count == 19 &&
		just_in(&menu, PORT_WINDOW_DPAD_UP, "w up") && just_in(&menu, PORT_WINDOW_DPAD_DOWN, "s down") &&
		just_in(&menu, PORT_WINDOW_DPAD_LEFT, "a left") && just_in(&menu, PORT_WINDOW_DPAD_RIGHT, "d right") &&
		just_in(&menu, PORT_WINDOW_A, "space enter mouseleft") && just_in(&menu, PORT_WINDOW_B, "escape backspace b") &&
		just_in(&menu, PORT_WINDOW_Y, "tab y") && just_in(&menu, PORT_WINDOW_X, "x") &&
		just_in(&menu, PORT_WINDOW_WHITE, "q") && just_in(&menu, PORT_WINDOW_BLACK, "e");
}

static void menus(const char *file)
{
	start(NULL, NULL);
	check(default_menu_matches() && !notes, "every menu key and no play bindings");

	start(NULL, "a:none");
	check(!keys(&map, PORT_WINDOW_A) && default_menu_matches() && !notes,
		"removing a play button leaves its menu defaults available");

	start(NULL, "a:f");
	check(just(PORT_WINDOW_A, "f"), "only F jumps");
	check(just_in(&menu, PORT_WINDOW_A, "space enter mouseleft f"), "F still chooses beside the three menu keys");

	write_file(file, "keyboard,old,a:k,b:e\n");
	start(file, "a:q");
	remove(file);
	check(just_in(&menu, PORT_WINDOW_A, "space enter mouseleft q") && just_in(&menu, PORT_WINDOW_B, "escape backspace b e") &&
		!keys(&menu, PORT_WINDOW_WHITE) && !keys(&menu, PORT_WINDOW_BLACK), "the player's last use of each key wins");

	menu_setting = "a:k, white:shift, b:f";
	start(NULL, "a:f, y:r");
	check(just(PORT_WINDOW_A, "f") && just(PORT_WINDOW_Y, "r"), "the menu line leaves play alone");
	check(just_in(&menu, PORT_WINDOW_A, "k") && just_in(&menu, PORT_WINDOW_B, "f") &&
		just_in(&menu, PORT_WINDOW_Y, "tab y") && just_in(&menu, PORT_WINDOW_WHITE, "q"),
		"a separate menu line changes just its own buttons");
	check(strstr(said, "map: \"white:shift\" is left out: ") && strstr(said, "lshift, rshift"),
		"a bad menu key is named with the keys that work");

	menu_setting = "keyboard,short,a:j,b:none";
	start(NULL, NULL);
	check(menu.count == 1 && just_in(&menu, PORT_WINDOW_A, "j") && !notes,
		"a whole menu map replaces all the menu keys");
	menu_setting = NULL;
}

static void actions(void)
{
	static const char line[] = "zoom:w,grenade:g,leftweapon:w,boost:f,brake:q,handbrake:j,secondary:r,trick:wheelup";
	start(NULL, line);
	check(just(PORT_WINDOW_FIRST_ACTION + PORT_WINDOW_ZOOM, "w") &&
		just(PORT_WINDOW_FIRST_ACTION + PORT_WINDOW_LEFT_WEAPON, "w") && !keys(&map, PORT_WINDOW_LEFT_STICK_UP),
		"two actions share W and take it from the stick");
	check(default_menu_matches(), "actions leave the usual menu keys alone");
	menu_setting = "zoon:w";
	start(NULL, NULL);
	check(notes == 1 && strstr(said, "zoon:w") && !strstr(said, "zoom"),
		"a misspelt menu button gets only names valid in menus");
	menu_setting = line;
	start(NULL, NULL);
	check(default_menu_matches(), "rejected actions leave every menu binding in place");
	check(notes == PORT_WINDOW_ACTION_COUNT &&
		strstr(said, "map: \"zoom:w\" is left out: ") && strstr(said, "HALO2_PORT_WINDOW_MENU_MAP"),
		"the menu line refuses and names each action");
	menu_setting = NULL;
}

/* every input's name, as the settings window writes it, is read as that input */
static void input_names(void)
{
	static const unsigned short codes[][2] = {[PORT_WINDOW_KEY] = {0, PORT_WINDOW_KEYS}, [PORT_WINDOW_BUTTON] = {1, 6},
		[PORT_WINDOW_WHEEL] = {PORT_WINDOW_WHEEL_UP, PORT_WINDOW_WHEEL_DOWN + 1}, [PORT_WINDOW_MOTION] = {0, 2}};
	unsigned kind, code, wrong = 0;
	int reversed;
	char name[32];
	for (kind = 0; kind <= PORT_WINDOW_MOTION; kind++)
		for (code = codes[kind][0]; code < codes[kind][1]; code++)
			for (reversed = 0; reversed <= (kind == PORT_WINDOW_MOTION); reversed++)
			{
				const struct port_window_input input = {(unsigned char)kind, (unsigned char)reversed, (unsigned short)code};
				struct port_window_input read;
				port_window_input_name(&input, name, sizeof(name));
				wrong += !port_window_input_named(name, strlen(name), &read) || read.kind != kind || read.code != code ||
					read.reversed != reversed;
			}
	check(!wrong, "every input has a name that is read as that input");
	port_window_input_name(&(const struct port_window_input){PORT_WINDOW_KEY, 0, F11}, name, sizeof(name));
	check(strcmp(name, "f11") == 0, "the name of F11 is f11");
}

int main(int argc, char **argv)
{
	const char *file = argc > 1 ? argv[1] : "window_test_map.txt";
	names();
	input_names();
	changes();
	no_key(file);
	slips();
	lines(file);
	full();
	menus(file);
	actions();
	printf("done %d\n", failed);
	return failed != 0;
}
