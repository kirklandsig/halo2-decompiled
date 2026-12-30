/* Test settings_key_lists.c with the game's own reader of the lists (port/window/window_map.c): what the rows show, the list
   that a change makes, and that the game takes every such list for the keys that were chosen. On a 64-bit Linux:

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
	printf("FAIL %s\n  play: %s\n  menu: %s\n", what, texts[PORT_KEYS_PLAY], texts[PORT_KEYS_MENU]);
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
		if (map->bindings[i].element == element && same(&map->bindings[i].input, input))
			return 1;
	return 0;
}

/* whether a row has these keys, with a space behind each */
static int row_is(enum port_key_list list, int element, const char *keys)
{
	const struct port_window_input *input;
	char all[256] = "", name[32];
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
	const struct port_window_input old = input_of(before ? before : "a"), new_one = input_of(input);
	int from;
	port_key_give(list, element, before ? &old : NULL, &new_one, &from);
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
	check("the usual keys show", row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "space enter ") && row_is(PORT_KEYS_PLAY,
		PORT_WINDOW_LEFT_TRIGGER, "mouseright ") && !port_key_row_changed(PORT_KEYS_PLAY, PORT_WINDOW_A));
	take(PORT_KEYS_PLAY, PORT_WINDOW_A, "enter");
	check("one key is removed", list_is(PORT_KEYS_PLAY, "a:space") && row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "space "));
	check("the row is changed", port_key_row_changed(PORT_KEYS_PLAY, PORT_WINDOW_A));
	take(PORT_KEYS_PLAY, PORT_WINDOW_A, "space");
	check("and the last", list_is(PORT_KEYS_PLAY, "a:none") && row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, ""));
	check("a free key comes from nowhere", give(PORT_KEYS_PLAY, PORT_WINDOW_A, NULL, "space") == -1);
	give(PORT_KEYS_PLAY, PORT_WINDOW_A, NULL, "enter");
	check("the usual keys are no list", list_is(PORT_KEYS_PLAY, ""));
	check("a key moves from the part that had it", give(PORT_KEYS_PLAY, PORT_WINDOW_A, "enter", "r") == PORT_WINDOW_X &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "space r ") && row_is(PORT_KEYS_PLAY, PORT_WINDOW_X, "e "));
	check("which the list need not say", list_is(PORT_KEYS_PLAY, "a:space, a:r"));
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
	check("another at another moment shares it", give(PORT_KEYS_PLAY, ACTION(LEFT_WEAPON), NULL, "mouseright") == -1 &&
		row_is(PORT_KEYS_PLAY, ACTION(ZOOM), "mouseright ") && row_is(PORT_KEYS_PLAY, ACTION(LEFT_WEAPON), "mouseright "));
	check("which makes the list of the game's page", give(PORT_KEYS_PLAY, ACTION(GRENADE), NULL, "g") == PORT_WINDOW_BLACK &&
		list_is(PORT_KEYS_PLAY, "zoom:mouseright, leftweapon:mouseright, grenade:g"));
	check("one at the same moment does not", give(PORT_KEYS_PLAY, ACTION(GRENADE), "g", "mouseright") == ACTION(ZOOM) &&
		row_is(PORT_KEYS_PLAY, ACTION(ZOOM), "") && row_is(PORT_KEYS_PLAY, ACTION(LEFT_WEAPON), "mouseright "));
}

static void test_menus(void)
{
	put("a:f", "");
	check("a play key counts in menus", row_is(PORT_KEYS_MENU, PORT_WINDOW_A, "f space enter mouseleft "));
	take(PORT_KEYS_MENU, PORT_WINDOW_A, "f");
	check("until it is removed there, by a list of the menus' own", *port_key_list(PORT_KEYS_MENU) &&
		row_is(PORT_KEYS_MENU, PORT_WINDOW_A, "space enter mouseleft ") && list_is(PORT_KEYS_PLAY, "a:f"));
	give(PORT_KEYS_MENU, PORT_WINDOW_B, "escape", "f");
	check("the menus' keys are apart then", row_is(PORT_KEYS_MENU, PORT_WINDOW_B, "f backspace b ") &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "f "));
	port_key_list_put(PORT_KEYS_MENU, "");
	check("without a list they follow the play keys again", row_is(PORT_KEYS_MENU, PORT_WINDOW_A, "f space enter mouseleft "));
}

static void test_by_hand(void)
{
	put("keyboard,mine,a:space,b:q,-lefty:w,rightx:mousex~", "");
	check("a whole map shows", row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "space ") && row_is(PORT_KEYS_PLAY, PORT_WINDOW_X, "") &&
		!port_key_list_unread(PORT_KEYS_PLAY));
	{
		const struct port_window_map before = maps[PORT_KEYS_PLAY];
		give(PORT_KEYS_PLAY, PORT_WINDOW_X, NULL, "e");
		take(PORT_KEYS_PLAY, PORT_WINDOW_X, "e");
		check("and stays the same as a list of changes", same_map(&before, &maps[PORT_KEYS_PLAY]) &&
			strstr(port_key_list(PORT_KEYS_PLAY), "rightx:mousex~"));
	}
	put("a:f, b:f, y:nothing", "");
	check("a part that the game leaves out is said", port_key_list_unread(PORT_KEYS_PLAY) &&
		!port_key_list_unread(PORT_KEYS_MENU));
	check("a key that a list gives to two parts is in both", row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "f ") &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_B, "f "));
	take(PORT_KEYS_PLAY, PORT_WINDOW_X, "r");
	check("and stays so, but the part left out goes", row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "f ") &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_B, "f ") && !port_key_list_unread(PORT_KEYS_PLAY));
	put("", "a:f, zoom:g");
	check("so is an action in the menus' list", port_key_list_unread(PORT_KEYS_MENU) && !port_key_list_unread(PORT_KEYS_PLAY));
}

static void test_beside(const char *file)
{
	FILE *out = fopen(file, "w");
	const struct port_window_input space = input_of("space");
	if (!out)
		exit(2);
	fputs("a:h\n", out);
	fclose(out);
	put("", "");
	port_key_lists_beside("f11", file);
	check("the keys of a file show", row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "h ") &&
		!port_key_row_changed(PORT_KEYS_PLAY, PORT_WINDOW_A));
	give(PORT_KEYS_PLAY, PORT_WINDOW_A, NULL, "space");
	check("and the list changes them", list_is(PORT_KEYS_PLAY, "a:h, a:space"));
	remove(file);
	put("", "");
	port_key_lists_beside("space", NULL);
	check("the key for full screen is no part's", port_key_is_full_screen(&space) &&
		row_is(PORT_KEYS_PLAY, PORT_WINDOW_A, "enter "));
	give(PORT_KEYS_PLAY, PORT_WINDOW_A, NULL, "h");
	check("nor in a list", list_is(PORT_KEYS_PLAY, "a:enter, a:h"));
	port_key_lists_beside("f11", NULL);
}

/* many changes by chance: after each the game reads the keys that were meant */
static void test_chance(void)
{
	static unsigned chance = 1;
	int round, wrong = 0, longest = 0;
	put("", "");
	for (round = 0; round < 20000; round++)
	{
		enum port_key_list list = round / 7 % 3 == 0 ? PORT_KEYS_MENU : PORT_KEYS_PLAY;
		size_t count, index = 0;
		const struct port_key_row *rows = port_key_rows(list, &count);
		const struct port_window_input *old;
		struct port_window_input input = {PORT_WINDOW_KEY, 0, 0}, before;
		int element, from, k, had = 0;
		chance = chance * 1103515245u + 12345u;
		element = rows[(chance >> 16) % count].element;
		input.code = (unsigned short)(4 + (chance >> 8) % 80);
		if (is_own_key(&input))
			continue;
		if (round % 400 == 0)
			put("", "");
		while (port_key_of_row(list, element, index))
			index++;
		old = index ? port_key_of_row(list, element, (chance >> 5) % index) : NULL;
		if (old)
			before = *old;
		for (k = 0; k < maps[list].count; k++)
			had += maps[list].bindings[k].input.kind == PORT_WINDOW_MOTION;
		switch ((chance >> 24) % 4)
		{
		case 0:
			if (old)
				port_key_take(list, element, &before);
			wrong += old && has(&maps[list], element, &before);
			break;
		case 1:
			port_key_row_reset(list, element);
			wrong += port_key_row_changed(list, element);
			break;
		default:
			port_key_give(list, element, old ? &before : NULL, &input, &from);
			wrong += !has(&maps[list], element, &input) || (old && !same(&before, &input) && has(&maps[list], element, &before)) ||
				(from >= 0 && has(&maps[list], from, &input));
		}
		for (k = 0; k < maps[list].count; k++)
			had -= maps[list].bindings[k].input.kind == PORT_WINDOW_MOTION;
		wrong += had != 0 || port_key_list_unread(list);
		if ((int)strlen(port_key_list(list)) > longest)
			longest = (int)strlen(port_key_list(list));
	}
	check("20,000 changes by chance are read as they were meant", !wrong && longest > 200 && longest < LIST_ROOM / 2);
}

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
			check("a part has one row", times <= 1);
			check("and one that has a key, or takes one in play, has it", times || (element >= PORT_WINDOW_AXES &&
				element < PORT_WINDOW_WALK) || (list == PORT_KEYS_MENU && !port_key_of_row(PORT_KEYS_MENU, element, 0)));
		}
	}
}

int main(void)
{
	port_key_lists_beside("f11", NULL);
	test_rows();
	test_play();
	test_actions();
	test_menus();
	test_by_hand();
	test_beside("settings_key_lists_test.txt");
	test_chance();
	printf("the lists of keys: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
