/* port/window/window_test_map.c tests how window_map.c reads a player's
   key map. The test supplies both settings and checks the resulting map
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

/* Key directions in the order of PORT_WINDOW_HALVES in window_parts.h. */
enum
{
	LEFT_STICK_RIGHT = PORT_WINDOW_HALVES, LEFT_STICK_LEFT, LEFT_STICK_DOWN, LEFT_STICK_UP,
	RIGHT_STICK_RIGHT, RIGHT_STICK_LEFT, RIGHT_STICK_DOWN, RIGHT_STICK_UP
};

static int failed;
static const char *setting, *file_setting;
static char said[8000];
static int notes;
static struct port_window_map default_map, map;

static void check(int good, const char *what)
{
	printf("%s map %s\n", good ? "PASS" : "FAIL", what);
	failed += !good;
}

const char *port_window_setting(const char *name)
{
	return strcmp(name, "HALO2_PORT_WINDOW_MAP") == 0 ? setting :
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

/* Read the map as the window does when it opens, with these two settings
   (NULL: not set). file is the path in HALO2_PORT_WINDOW_MAP_FILE and line
   is the text of HALO2_PORT_WINDOW_MAP. The result is in map, the messages
   are in said and their number is in notes. */
static void start(const char *file, const char *line)
{
	file_setting = file;
	setting = line;
	notes = 0;
	said[0] = 0;
	memset(&map, 0, sizeof(map));
	port_window_map_read(&map, F11);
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
static int just(int element, const char *names)
{
	int count = 0;
	while (*names)
	{
		struct port_window_input input = {0};
		const size_t length = strcspn(names, " ");
		if (!port_window_input_named(names, length, &input) || !has(&map, element, &input))
			return 0;
		names += length + (names[length] == ' ');
		count++;
	}
	return keys(&map, element) == count;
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
	check(just(LEFT_STICK_UP, "up") && just(LEFT_STICK_DOWN, "down") && just(LEFT_STICK_LEFT, "left") &&
		just(LEFT_STICK_RIGHT, "right"), "the left stick in plain words: up is up");
	check(notes == 1 && strstr(said, "map: no key is left for dpup, dpdown, dpleft, dpright, since"),
		"one line names the buttons that have no key any more");

	start(NULL, "b:k,white:l");
	check(just(PORT_WINDOW_B, "k") && !keys(&map, RIGHT_STICK_DOWN) && !notes,
		"a key of the right stick given away is nothing to tell: the mouse moves that stick");

	start(NULL, "righty:mousey~");
	check(!notes && keys(&map, PORT_WINDOW_RIGHT_STICK + 1) == 1 && rest(PORT_WINDOW_RIGHT_STICK + 1, -1, -1),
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

/* Check the word none, for a button that is to be out of reach. name is the
   path of a file that the test overwrites and removes. */
static void no_key(const char *name)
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
	check(!keys(&map, PORT_WINDOW_RIGHT_STICK) && !keys(&map, RIGHT_STICK_UP) &&
		rest(PORT_WINDOW_RIGHT_STICK, RIGHT_STICK_UP, -1) && !notes,
		"the mouse taken off a stick's way across, and the key off one of its sides");

	start(NULL, "back:none, dpup:q, b:up");
	check(!keys(&map, PORT_WINDOW_BACK) && just(PORT_WINDOW_DPAD_UP, "q") && just(PORT_WINDOW_B, "up") && !notes,
		"two buttons that change their keys beside it");

	start(NULL, "back:none, x:enter, x:space");
	check(notes == 1 && strstr(said, "map: no key is left for a, since"),
		"a button that lost its keys to another is told all the same, and the one with none is not");

	write_file(name, "back:none\nback:t\nstart:none\n");
	start(name, NULL);
	check(just(PORT_WINDOW_BACK, "t") && !keys(&map, PORT_WINDOW_START) &&
		rest(PORT_WINDOW_BACK, PORT_WINDOW_START, -1) && !notes,
		"a later line gives the button a key again");
	remove(name);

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
	slip("white:mousright", "is no key. The keys are a to z, 0 to 9, f1 to f12, mouseleft, ");
	slip("white:shift", "lshift, rshift, ");
	slip("white:nokey", "and none for no key\n");
	slip("none:v", "is no button of the gamepad. ");
	slip("white:", "is no key. ");
	slip("white", "it has no colon. Write button:key, as in a:space");
	slip(":v", "is no button of the gamepad. ");
	slip("f:lefttrigger", "write lefttrigger:f\n");
	slip("white:v lefttrigger:f", "A comma goes between two pairs");
	slip("rightx:l", "A key pushes a stick to one side: ");
	slip("a:mousex", "the mouse's motion moves a stick alone: ");
	slip("start:f11", "f11 switches the full screen. HALO2_PORT_WINDOW_FULLSCREEN_KEY gives that another key");
}

static void lines(const char *name)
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

	write_file(name, "\xef\xbb\xbf# my keys\r\n03000000de2800000112000001000000,Some pad,a:b0,b:b1,\r\n\r\n"
		"lefttrigger:f\r\nwhite:v\r\n");
	start(name, NULL);
	check(just(PORT_WINDOW_LEFT_TRIGGER, "f") && just(PORT_WINDOW_WHITE, "v") &&
		rest(PORT_WINDOW_LEFT_TRIGGER, PORT_WINDOW_WHITE, -1),
		"a file with a change on each line, beside a remark and a gamepad's line");
	check(notes == 1 && strstr(said, "no key is left for white"),
		"(between the two, white had none, and that is all that is said)");
	for (int high_first = 0; high_first < 2; high_first++)
	{
		write_wide_file(name, "# my keys\r\nlefttrigger:f, white:v\r\nback:none\r\n", high_first);
		start(name, NULL);
		check(just(PORT_WINDOW_LEFT_TRIGGER, "f") && just(PORT_WINDOW_WHITE, "v") && !keys(&map, PORT_WINDOW_BACK) &&
			rest(PORT_WINDOW_LEFT_TRIGGER, PORT_WINDOW_WHITE, PORT_WINDOW_BACK) && !notes,
			high_first ? "and with the two halves of a letter the other way round" :
			"a file saved as UTF-16, as some editors of Windows do");
	}
	write_file(name, "keyboard,first,a:space,\nkeyboard,Mine,a:k,b:l\n");
	start(name, "a:j");
	check(just(PORT_WINDOW_A, "j") && just(PORT_WINDOW_B, "l") && map.count == 2 &&
		strcmp(map.name, "Mine, changed") == 0 && !notes,
		"the last whole map of a file rules, and the setting's change is made to that");
	write_file(name, "# nothing yet\n");
	start(name, NULL);
	check(rest(-1, -1, -1) && notes == 1 && strstr(said, "has no line for the keyboard on this system"),
		"a file with no line: the log says so, and the port's own map stands");
	remove(name);
	start(name, "a:k");
	check(just(PORT_WINDOW_A, "k") && notes == 1 && strstr(said, "cannot be read"),
		"a file that is not there: the setting's line still counts");
}

/* Bind the requested number of distinct keys to A in one line. The keys count
   up from key300, so the 129th is key428, one more than a map holds. */
static void start_with_numbered_keys(int count)
{
	static char line[4000];
	int i;
	line[0] = 0;
	for (i = 0; i < count; i++)
		snprintf(line + strlen(line), sizeof(line) - strlen(line), "a:key%d,", 300 + i);
	start(NULL, line);
}

/* more pairs than a map has room for, in one line and beside the keys that stay */
static void full(void)
{
	start_with_numbered_keys(PORT_WINDOW_BINDINGS + 1);
	check(notes == 2 && strstr(said, "map: \"a:key428\" is left out: a map holds 128 pairs at most") &&
		map.count == PORT_WINDOW_BINDINGS, "a line of more pairs than a map holds: the last one is told");

	start_with_numbered_keys(100);
	check(notes == 1 && strstr(said, "map: \"a\" is left out in part: a map holds 128 pairs at most") &&
		map.count == PORT_WINDOW_BINDINGS,
		"a hundred keys for one button beside the port's own map: the log names the button that did not get them all");
}

int main(int argc, char **argv)
{
	const char *file = argc > 1 ? argv[1] : "window_test_map.txt";
	names();
	changes();
	no_key(file);
	slips();
	lines(file);
	full();
	printf("done %d\n", failed);
	return failed != 0;
}
