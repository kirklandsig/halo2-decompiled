/* Test settings_pages.c: that each setting a player's file may have is on one page or left out on purpose, with the
   control that fits what it takes, and that the words for known settings are for settings that are there. On a 64-bit Linux:

   clang -std=c99 -O1 -Wall -Wextra -D_GNU_SOURCE port/runtime/windows/settings_pages_test.c \
       -o build/settings_pages_test && build/settings_pages_test
*/

#include "settings_pages.c"

static int checks, failed;

static void check(const char *what, const char *name, int good)
{
	checks++;
	if (good)
		return;
	failed++;
	printf("FAIL %s: %s\n", what, name);
}

static const struct port_page_setting *find(const char *name, int *times)
{
	const struct port_page_setting *found = NULL;
	size_t count, i, k;
	const struct port_page *pages = port_settings_pages(&count);
	if (times)
		*times = 0;
	for (i = 0; i < count; i++)
		for (k = 0; k < pages[i].count; k++)
			if (strcmp(pages[i].settings[k].name, name) == 0)
			{
				found = &pages[i].settings[k];
				if (times)
					++*times;
			}
	return found;
}

static void test_table(void)
{
	int in_file, times;
	size_t i, count, k;
	char value[32];
	const struct port_page *pages = port_settings_pages(&count);
	check("there are pages", "all", pages && count > 1);
	for (i = 0; i < PORT_SETTING_ROWS; i++)
	{
		const struct port_setting_row *row = &port_setting_rows[i];
		if (row->kind != PORT_ROW_SETTING)
			continue;
		port_setting_row(row->text, &in_file);
		find(row->text, &times);
		check("it is on one page, or left out", row->text, times == (in_file && !is_left_out(row->text)));
	}
	for (i = 0; i < count; i++)
	{
		check("a page has a title and something on it", pages[i].title, *pages[i].title && pages[i].count);
	}
	for (i = 0; i < sizeof(known) / sizeof(known[0]); i++)
	{
		find(known[i].name, &times);
		check("the words are for a setting on a page", known[i].name, times == 1);
		check("the label has at most 30 letters and the help at most 120", known[i].name,
			strlen(known[i].help) <= 120 && strlen(known[i].label) <= 30);
	}
	for (i = 0; i < sizeof(titles) / sizeof(titles[0]); i++)
	{
		for (k = 0; k < PORT_SETTING_ROWS && strcmp(port_setting_rows[k].text, titles[i].group) != 0; k++)
			;
		check("the title is for a group of the table", titles[i].group, k < PORT_SETTING_ROWS);
	}
	for (i = 0; i < sizeof(choices) / sizeof(choices[0]); i++)
	{
		const struct port_page_setting *setting;
		const char *words;
		if (!choices[i].name)
			continue; /* Shared wording for all settings with this choice. */
		setting = find(choices[i].name, NULL);
		if (!setting)
		{
			check("the choice is for a setting on a page", choices[i].name, 0);
			continue;
		}
		for (k = 0; (words = port_page_choice(setting, k, value, sizeof(value))) != NULL && strcmp(value, choices[i].value) != 0;
			k++)
			;
		check("the words are for a choice that the setting has", choices[i].words, words && strcmp(words, choices[i].words) == 0);
	}
}

static void test_controls(void)
{
	static const struct
	{
		const char *takes, *usual;
		enum port_page_control control;
	} cases[] = {
		{"0|1", "0", PORT_CONTROL_CHECK}, {"0|1", "", PORT_CONTROL_CHOICE}, {"any|whole|stretch", "any", PORT_CONTROL_CHOICE},
		{"2|3|4", "2", PORT_CONTROL_CHOICE}, {"first", "", PORT_CONTROL_CHOICE}, {"0.0..100.0", "1", PORT_CONTROL_TEXT},
		{"0..2000", "8", PORT_CONTROL_TEXT}, {"off|1..3", "off", PORT_CONTROL_TEXT}, {"*", "", PORT_CONTROL_TEXT},
		{"off|address", "", PORT_CONTROL_TEXT}, {"addresses", "", PORT_CONTROL_TEXT}, {"host|file", "", PORT_CONTROL_FILE},
		{"file", "", PORT_CONTROL_FILE}, {"folder", "", PORT_CONTROL_FOLDER}};
	size_t i;
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		struct port_setting_row row = {PORT_ROW_SETTING, "HALO2_PORT_NEW_ONE", cases[i].takes, cases[i].usual};
		struct port_page_setting setting = {0};
		setting_fill(&setting, &row, "some `words`");
		check("the control fits", cases[i].takes, setting.control == cases[i].control);
		check("a new setting has a name", cases[i].takes, strcmp(setting.label, "New one") == 0);
		check("a new setting has the table's words as its help", cases[i].takes, strcmp(setting.help, "Some words") == 0);
	}
}

static void test_choices(void)
{
	char word[32], all[256] = "";
	size_t i;
	const struct port_page_setting *sound = find("HALO2_PORT_SOUND_OUTPUT", NULL);
	for (i = 0; port_page_choice(sound, i, word, sizeof(word)); i++)
	{
		strcat(all, word);
		strcat(all, " ");
	}
	check("the choices of the sound are Windows's", all, strcmp(all, "auto windows off ") == 0);
	check("where the game works out the usual value, that is the first choice", "",
		strcmp(port_page_choice(find("HALO2_PORT_VULKAN_LIGHT", NULL), 0, word, sizeof(word)), "Automatic") == 0 && !*word);
	check("the graphics card is chosen from the PC's", "", find("HALO2_PORT_VULKAN_DEVICE", NULL)->control == PORT_CONTROL_CARD);
	check("a list of keys has a page", "", find("HALO2_PORT_WINDOW_MAP", NULL)->control == PORT_CONTROL_KEYS);
	check("the key for full screen is pressed", "", find("HALO2_PORT_WINDOW_FULLSCREEN_KEY", NULL)->control == PORT_CONTROL_KEY);
	for (i = 0; i < sizeof(offered) / sizeof(offered[0]); i++)
	{
		const struct port_page_setting *setting = find(offered[i].name, NULL);
		check("what the window offers is for a setting on a page, as a list", offered[i].name,
			setting && setting->control == PORT_CONTROL_CHOICE);
	}
	check("what counts without a line is what the game's start chooses", sound->usual, strcmp(sound->usual, "auto") == 0);
}

int main(void)
{
	test_table();
	test_controls();
	test_choices();
	printf("the pages of the settings: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
