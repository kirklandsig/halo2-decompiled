/* Test the rows and edits in settings_key_lists.c with the game's own reader in port/window/window_map.c.

   Start at main. Most tests set both lists with put, change keys by name with give and take, then use row_is
   to check the keys and list_is to check the text. Exit status 0 means every check passed, 1 means a failure,
   and 2 means the test used an unknown key name or could not prepare its file.

   Run on 64-bit Linux with the following command.

   clang -std=c99 -O1 -Wall -Wextra -D_GNU_SOURCE port/runtime/windows/settings_key_lists_test.c port/window/window_map.c \
       -o build/settings_key_lists_test && build/settings_key_lists_test
*/

#include "settings_key_lists.c"

static int checks, failed;

static void check(const char *what, int good)
{
	checks++;
	if (good)
		return;
	failed++;
	printf("FAIL %s\n  play: %s\n  menu: %s\n", what, port_key_list(PORT_KEYS_PLAY), port_key_list(PORT_KEYS_MENU));
}

static struct port_window_input input_of(const char *name)
{
	struct port_window_input input;
	if (!port_window_input_named(name, strlen(name), &input))
		exit(2);
	return input;
}

static int has(const struct port_window_map *map, int element, const struct port_window_input *input)
{
	int i;
	for (i = 0; i < map->count; i++)
		if (map->bindings[i].element == element && same_input(&map->bindings[i].input, input))
			return 1;
	return 0;
}

/* Return 1 if the row has exactly KEYS in order, with a space after each name. */
static int row_is(enum port_key_list list, int element, const char *keys)
{
	const struct port_window_input *input;
	char all[LIST_ROOM] = "", name[32];
	size_t i;
	for (i = 0; (input = port_key_of_row(list, element, i)) != NULL; i++)
	{
		port_window_input_name(input, name, sizeof(name));
		strcat(strcat(all, name), " ");
	}
	if (strcmp(all, keys) != 0)
		printf("  the row has: %s\n", all);
	return strcmp(all, keys) == 0;
}

static int list_is(enum port_key_list list, const char *text)
{
	return strcmp(port_key_list(list), text) == 0;
}

static int give(enum port_key_list list, int element, const char *before, const char *input)
{
	const struct port_window_input new_one = input_of(input);
	struct port_window_input old;
	int from;
	if (before)
		old = input_of(before);
	check("the requested key fits in the map", port_key_give(list, element, before ? &old : NULL, &new_one, &from));
	return from;
}

static void take(enum port_key_list list, int element, const char *input)
{
	const struct port_window_input old = input_of(input);
	port_key_take(list, element, &old);
}

static void put(const char *play, const char *menu)
{
	port_key_list_put(PORT_KEYS_PLAY, play);
	port_key_list_put(PORT_KEYS_MENU, menu);
}

static void test_play(void)
{
	put("", "");
	check("Jump and the left trigger show their usual keys",
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "space enter ") &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_LEFT_TRIGGER, "mouseright ") && !port_key_row_changed(PORT_KEYS_PLAY, PORT_WINDOW_A));
	take(PORT_KEYS_PLAY, PORT_WINDOW_A, "enter");
	check("removing Enter leaves Space for Jump",
		list_is(PORT_KEYS_PLAY, "a:space") && row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "space "));
	check("removing Enter marks Jump as changed", port_key_row_changed(PORT_KEYS_PLAY, PORT_WINDOW_A));
	take(PORT_KEYS_PLAY, PORT_WINDOW_A, "space");
	check("removing the last Jump key writes a:none",
		list_is(PORT_KEYS_PLAY, "a:none") && row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, ""));
	check("assigning a free key takes it from no other row", give(PORT_KEYS_PLAY, PORT_WINDOW_A, NULL, "space") == -1);
	give(PORT_KEYS_PLAY, PORT_WINDOW_A, NULL, "enter");
	check("restoring the usual keys clears the list", list_is(PORT_KEYS_PLAY, ""));
	check("a key moves from the part that had it", give(PORT_KEYS_PLAY, PORT_WINDOW_A, "enter", "r") == PORT_WINDOW_X &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "space r ") && row_is(PORT_KEYS_PLAY, PORT_WINDOW_X, "e "));
	check("moving R to Jump needs no entry for Reload", list_is(PORT_KEYS_PLAY, "a:space, a:r"));
	port_key_row_reset(PORT_KEYS_PLAY, PORT_WINDOW_X);
	check("a row gets its usual keys back from another", row_is(PORT_KEYS_PLAY, PORT_WINDOW_X, "e r ") &&
		list_is(PORT_KEYS_PLAY, "a:space"));
	put("", "");
	give(PORT_KEYS_PLAY, PORT_WINDOW_A, "space", "enter");
	check("a key that the part has already is there once", row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "enter "));
	put("", "");
	give(PORT_KEYS_PLAY, PORT_WINDOW_A, "space", "space");
	check("the same key again is no change", list_is(PORT_KEYS_PLAY, ""));
}

static void test_actions(void)
{
	put("", "");
	check("an action takes a button's key", give(PORT_KEYS_PLAY, ACTION(ZOOM), NULL, "mouseright") == PORT_WINDOW_LEFT_TRIGGER);
	check("zoom and the left weapon share the right mouse button",
		give(PORT_KEYS_PLAY, ACTION(LEFT_WEAPON), NULL, "mouseright") == -1 &&
		row_is(PORT_KEYS_PLAY, ACTION(ZOOM), "mouseright ") && row_is(PORT_KEYS_PLAY, ACTION(LEFT_WEAPON), "mouseright "));
	check("assigning G to grenades keeps both mouse bindings",
		give(PORT_KEYS_PLAY, ACTION(GRENADE), NULL, "g") == PORT_WINDOW_BLACK &&
		list_is(PORT_KEYS_PLAY, "zoom:mouseright, leftweapon:mouseright, grenade:g"));
	check("throwing a grenade takes the mouse button from zoom only",
		give(PORT_KEYS_PLAY, ACTION(GRENADE), "g", "mouseright") == ACTION(ZOOM) &&
		row_is(PORT_KEYS_PLAY, ACTION(ZOOM), "") && row_is(PORT_KEYS_PLAY, ACTION(LEFT_WEAPON), "mouseright "));
}

static void test_menus(void)
{
	put("a:f", "");
	check("a play key counts in menus", row_is(PORT_KEYS_MENU, PORT_WINDOW_A, "f space enter mouseleft "));
	take(PORT_KEYS_MENU, PORT_WINDOW_A, "f");
	check("removing F in menus creates a separate list and keeps F in play", *port_key_list(PORT_KEYS_MENU) &&
		row_is(PORT_KEYS_MENU, PORT_WINDOW_A, "space enter mouseleft ") && list_is(PORT_KEYS_PLAY, "a:f"));
	give(PORT_KEYS_MENU, PORT_WINDOW_B, "escape", "f");
	check("assigning F to Back in menus leaves Jump on F in play", row_is(PORT_KEYS_MENU, PORT_WINDOW_B, "f backspace b ") &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "f "));
	port_key_list_put(PORT_KEYS_MENU, "");
	check("clearing the menu list restores inheritance from play",
		row_is(PORT_KEYS_MENU, PORT_WINDOW_A, "f space enter mouseleft "));
}

static void test_by_hand(void)
{
	put("keyboard,mine,a:space,b:q,-lefty:w,rightx:mousex~", "");
	check("a whole map shows", row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "space ") && row_is(PORT_KEYS_PLAY, PORT_WINDOW_X, "") &&
		!port_key_list_has_unusable(PORT_KEYS_PLAY));
	{
		const struct port_window_map before = maps[PORT_KEYS_PLAY];
		give(PORT_KEYS_PLAY, PORT_WINDOW_X, NULL, "e");
		take(PORT_KEYS_PLAY, PORT_WINDOW_X, "e");
		check("adding and removing E preserves the map and reversed mouse motion", same_map(&before, &maps[PORT_KEYS_PLAY]) &&
			strstr(port_key_list(PORT_KEYS_PLAY), "rightx:mousex~"));
	}
	put("a:f, b:f, y:nothing", "");
	check("an unknown play key marks only the play list as unusable", port_key_list_has_unusable(PORT_KEYS_PLAY) &&
		!port_key_list_has_unusable(PORT_KEYS_MENU));
	check("a key that a list gives to two parts is in both", row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "f ") &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_B, "f "));
	take(PORT_KEYS_PLAY, PORT_WINDOW_X, "r");
	check("an edit keeps both uses of F and removes the unusable pair", row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "f ") &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_B, "f ") && !port_key_list_has_unusable(PORT_KEYS_PLAY));
	put("", "a:f, zoom:g");
	check("an action is unusable in menus",
		port_key_list_has_unusable(PORT_KEYS_MENU) && !port_key_list_has_unusable(PORT_KEYS_PLAY));
}

static void test_file_and_full_screen(const char *file)
{
	FILE *out = fopen(file, "w");
	const struct port_window_input space = input_of("space");
	if (!out || fputs("a:h,b:unknown,x:unknown\n", out) < 0 || fclose(out))
		exit(2);
	put("", "");
	port_key_lists_set_full_screen_and_file("f11", file);
	check("the keys of a file show", row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "h ") &&
		!port_key_row_changed(PORT_KEYS_PLAY, PORT_WINDOW_A));
	give(PORT_KEYS_PLAY, PORT_WINDOW_A, NULL, "space");
	check("a list can add a key to the keys from the file", list_is(PORT_KEYS_PLAY, "a:h, a:space"));
	check("a file's bad pairs do not count against an edit", !port_key_list_has_unusable(PORT_KEYS_PLAY));
	put("a:f", "b:r");
	check("a file's bad pairs do not count against either list",
		!port_key_list_has_unusable(PORT_KEYS_PLAY) && !port_key_list_has_unusable(PORT_KEYS_MENU));
	put("a:unknown", "b:r");
	check("a bad play pair adds to the file's notes only for play",
		port_key_list_has_unusable(PORT_KEYS_PLAY) && !port_key_list_has_unusable(PORT_KEYS_MENU));
	put("a:f", "b:unknown");
	check("a bad menu pair adds to the file's notes only for menus",
		!port_key_list_has_unusable(PORT_KEYS_PLAY) && port_key_list_has_unusable(PORT_KEYS_MENU));
	out = fopen(file, "w");
	if (!out || fputs("platform:other,a:f\n", out) < 0 || fclose(out))
		exit(2);
	put("a:f", "b:r");
	check("a file with no matching platform does not spoil either list",
		!port_key_list_has_unusable(PORT_KEYS_PLAY) && !port_key_list_has_unusable(PORT_KEYS_MENU));
	remove(file);
	put("", "");
	port_key_lists_set_full_screen_and_file("space", NULL);
	check("reserving Space for full screen leaves Jump with Enter", port_key_is_full_screen(&space) &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "enter "));
	give(PORT_KEYS_PLAY, PORT_WINDOW_A, NULL, "h");
	check("the generated list leaves out the full screen key", list_is(PORT_KEYS_PLAY, "a:enter, a:h"));
	port_key_lists_set_full_screen_and_file("f11", NULL);
}

/* Check that both lists stay whole past 4,095 bytes, with a UTF-8 letter across that place. */
static void test_long_lists(void)
{
	char text[5000];
	memset(text, 'a', sizeof(text));
	memcpy(text, "keyboard,", 9);
	strcpy(text + 4094, "\xc3\xa9,a:f");
	put(text, text);
	check("a long play list keeps every byte and its last key", list_is(PORT_KEYS_PLAY, text) &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "f "));
	check("a long menu list keeps every byte and its last key", list_is(PORT_KEYS_MENU, text) &&
		row_is(PORT_KEYS_MENU, PORT_WINDOW_A, "f "));
}

/* Add COUNT distinct keys starting at key100, outside the range of the usual letter keys. */
static void add_keys(char text[LIST_ROOM], int count)
{
	int i;
	for (i = 0; i < count; i++)
		snprintf(text + strlen(text), LIST_ROOM - strlen(text), ",a:key%d", 100 + i);
}

/* Check moves, resets and refused edits when the map has no free places. */
static void test_full_map(void)
{
	char text[LIST_ROOM] = "keyboard,mine,b:e,x:r";
	const struct port_window_input f = input_of("f");
	int from;
	add_keys(text, PORT_WINDOW_BINDINGS - 2);
	put(text, "");
	check("a full map moves R from Reload to Switch weapon", give(PORT_KEYS_PLAY, PORT_WINDOW_Y, NULL, "r") == PORT_WINDOW_X &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_Y, "r ") && row_is(PORT_KEYS_PLAY, PORT_WINDOW_X, "") &&
		maps[PORT_KEYS_PLAY].count == PORT_WINDOW_BINDINGS);
	port_key_row_reset(PORT_KEYS_PLAY, PORT_WINDOW_X);
	check("resetting Reload takes back both keys in a full map", row_is(PORT_KEYS_PLAY, PORT_WINDOW_X, "e r ") &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_B, "") && row_is(PORT_KEYS_PLAY, PORT_WINDOW_Y, "") &&
		maps[PORT_KEYS_PLAY].count == PORT_WINDOW_BINDINGS);
	put(text, "");
	check("a key that cannot fit leaves the original list intact",
		!port_key_give(PORT_KEYS_PLAY, PORT_WINDOW_Y, NULL, &f, &from) && from == -1 && list_is(PORT_KEYS_PLAY, text));
	check("a reset that can fit only one of two keys leaves the list intact",
		!port_key_row_reset(PORT_KEYS_PLAY, PORT_WINDOW_B) && list_is(PORT_KEYS_PLAY, text));
	/* R is the second key to restore. Its two holders must make room for E as well. */
	strcpy(text, "keyboard,mine,b:r,y:r");
	add_keys(text, PORT_WINDOW_BINDINGS - 2);
	put(text, "");
	check("resetting Reload frees space for E before taking R back",
		port_key_row_reset(PORT_KEYS_PLAY, PORT_WINDOW_X) && row_is(PORT_KEYS_PLAY, PORT_WINDOW_X, "e r ") &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_B, "") && row_is(PORT_KEYS_PLAY, PORT_WINDOW_Y, ""));
}

/* Check every binding after an edit that needs more than 128 pairs if written with :none. */
static void test_whole_map(void)
{
	char text[LIST_ROOM] = "keyboard,mine,rightx:mousex~";
	struct port_window_map expected;
	add_keys(text, 110);
	put(text, "");
	expected = maps[PORT_KEYS_PLAY];
	expected.count--;
	take(PORT_KEYS_PLAY, PORT_WINDOW_A, "key209");
	check("a whole map keeps the remaining keys, reversed motion and unbound rows",
		!port_key_list_has_unusable(PORT_KEYS_PLAY) && same_map(&expected, &maps[PORT_KEYS_PLAY]));
	strcpy(text, "keyboard,mine");
	add_keys(text, PORT_WINDOW_BINDINGS);
	put("", text);
	expected = maps[PORT_KEYS_MENU];
	expected.count--;
	take(PORT_KEYS_MENU, PORT_WINDOW_A, "key227");
	check("a large menu edit preserves every remaining binding without restoring defaults",
		!port_key_list_has_unusable(PORT_KEYS_MENU) && same_map(&expected, &maps[PORT_KEYS_MENU]));

	/* As a list of changes this map takes 129 pairs. The one left out changes nothing, but the game would still log it. */
	strcpy(text, "keyboard,mine,a:d,a:a,a:left");
	add_keys(text, 119);
	strcat(text, ",dpright:right");
	put("", text);
	expected = maps[PORT_KEYS_MENU];
	take(PORT_KEYS_MENU, PORT_WINDOW_A, "key218");
	check("a list of changes with a pair too many is written as a whole map",
		!port_key_list_has_unusable(PORT_KEYS_MENU) && maps[PORT_KEYS_MENU].count == expected.count - 1);
}

/* Try 20,000 repeatable rounds with keys 4 to 83. One group of seven in three edits the menus.
   Start afresh every 400 rounds. After each edit check the affected keys, the number of mouse motions
   and the reader's notes. Require a list longer than 200 bytes to exercise long edits, with the longest
   still using less than half the space for generated text. */
static void test_chance(void)
{
	enum { FIRST_KEY = 4, KEYS = 80, GROUP = 7, ROUNDS_PER_START = 400 };
	unsigned chance = 1;
	int round, wrong = 0, longest = 0;
	put("", "");
	for (round = 0; round < 20000; round++)
	{
		enum port_key_list list = round / GROUP % 3 == 0 ? PORT_KEYS_MENU : PORT_KEYS_PLAY;
		size_t count, index = 0;
		const struct port_key_row *rows = port_key_rows(list, &count);
		const struct port_window_input *old;
		struct port_window_input input = {PORT_WINDOW_KEY, 0, 0}, before;
		int element, from, k, motions_lost = 0;
		chance = chance * 1103515245u + 12345u;
		element = rows[(chance >> 16) % count].element;
		input.code = (unsigned short)(FIRST_KEY + (chance >> 8) % KEYS);
		if (round % ROUNDS_PER_START == 0)
			put("", "");
		if (port_key_is_full_screen(&input))
			continue;
		while (port_key_of_row(list, element, index))
			index++;
		old = index ? port_key_of_row(list, element, (chance >> 5) % index) : NULL;
		if (old)
			before = *old;
		for (k = 0; k < maps[list].count; k++)
			motions_lost += maps[list].bindings[k].input.kind == PORT_WINDOW_MOTION;
		switch ((chance >> 24) % 4)
		{
		case 0:
			if (old)
				port_key_take(list, element, &before);
			wrong += old && has(&maps[list], element, &before);
			break;
		case 1:
			wrong += !port_key_row_reset(list, element) || port_key_row_changed(list, element);
			break;
		default:
			wrong += !port_key_give(list, element, old ? &before : NULL, &input, &from);
			wrong += !has(&maps[list], element, &input) ||
				(old && !same_input(&before, &input) && has(&maps[list], element, &before)) ||
				(from >= 0 && has(&maps[list], from, &input));
		}
		for (k = 0; k < maps[list].count; k++)
			motions_lost -= maps[list].bindings[k].input.kind == PORT_WINDOW_MOTION;
		wrong += motions_lost != 0 || port_key_list_has_unusable(list);
		if ((int)strlen(port_key_list(list)) > longest)
			longest = (int)strlen(port_key_list(list));
	}
	check("20,000 changes by chance are read as they were meant", !wrong && longest > 200 && longest < LIST_ROOM / 2);
}

/* Check that each part has at most one row. Only mouse axes and menu parts without a usual key
   may have no row. */
static void test_rows(void)
{
	size_t count, i;
	int element, list, times;
	for (list = 0; list < PORT_KEY_LISTS; list++)
	{
		const struct port_key_row *rows = port_key_rows((enum port_key_list)list, &count);
		put("", "");
		for (element = 0; element < PORT_WINDOW_ELEMENTS; element++)
		{
			for (i = 0, times = 0; i < count; i++)
				times += rows[i].element == element;
			check("no part has two rows", times <= 1);
			if (element >= PORT_WINDOW_AXES && element < PORT_WINDOW_WALK)
				continue;
			if (list == PORT_KEYS_MENU && !port_key_of_row(PORT_KEYS_MENU, element, 0))
				continue;
			check("each bindable play part and each menu part with a key has a row", times == 1);
		}
	}
}

int main(void)
{
	port_key_lists_set_full_screen_and_file("f11", NULL);
	test_rows();
	test_play();
	test_actions();
	test_menus();
	test_by_hand();
	test_file_and_full_screen("build/settings_key_lists_test.txt");
	test_long_lists();
	test_full_map();
	test_whole_map();
	test_chance();
	printf("the lists of keys: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
