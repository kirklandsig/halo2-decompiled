/* port/runtime/windows/settings_pages.c: makes the pages of a settings window from settings_table.h (settings_pages.h).

   Begin at port_settings_pages, at the end. It goes through the table once, and setting_fill makes each setting. The
   tables before them are the window's own words. A setting gets its words by a line in known, and by one in choices for
   each value that needs a name. settings_pages_test.c checks these lines against the table. */

#ifdef _WIN32
#include "../host_windows.h" /* the same calls on Windows */
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

#include "../settings_rows.h"
#include "settings_pages.h"

/* ---- the window's own words ---- */

static const struct
{
	const char *group, *title;
} titles[] = {
	{"Your files", "Game files"},
	{"The window and the graphics card", "Display"},
	{"The sound device and the headset", "Sound"},
	{"The network", "Network"},
	{"The mouse, the keys and the gamepads", "Controls"},
	{"The campaign on one screen", "Co-op campaign"},
	{"The log", "Troubleshooting"},
};

static const struct
{
	const char *name, *label, *help;
	const char *start; /* what the start of the game chooses where the file has no line (launch_windows.c), or NULL */
} known[] = {
	{"HALO2_PORT_DRIVE_D", "Halo 2 game files",
		"Your disc image, or the folder that has the maps folder in it. Leave empty to be asked when the game starts.", NULL},
	{"HALO2_PORT_COPY_IMAGE", "If you use a disc image",
		"Copying takes 4 to 5 GB. It is better if the image is on a slow drive, or one you unplug.", NULL},
	{"HALO2_PORT_CONTENT", "Map packs folder", "Only needed if you play straight from a disc image.", NULL},
	{"HALO2_PORT_ROOT", "Saves folder", "Leave empty for the usual place.", NULL},
	{"HALO2_PORT_DRIVE_U", "Profiles folder",
		"Keeps your profiles and saved games in a folder of their own. Most people leave this empty.", NULL},
	{"HALO2_PORT_DRIVE_Z", "Map copies folder",
		"Where the game puts its working copies of the maps, about 2 GB. Most people leave this empty.", NULL},
	{"HALO2_PORT_WINDOW_FULLSCREEN", "Start in full screen", "Alt+Enter switches while you play.", NULL},
	{"HALO2_PORT_WIDESCREEN", "Widescreen (16:9)", "Shows more at the sides. Menus and films look wider.", NULL},
	{"HALO2_PORT_WINDOW_FIT", "Picture size", "", NULL},
	{"HALO2_PORT_SPLIT_SCREEN_DETAIL", "Full detail in split screen",
		"Distant walls and vehicles look better. Slightly slower.", NULL},
	{"HALO2_PORT_MODEL_DETAIL", "Model detail",
		"Simpler models are faster on a slow PC, but leave out shadows and some small scenery.", NULL},
	{"HALO2_PORT_GRAPHICS", "Draw with", "", "vulkan"},
	{"HALO2_PORT_VULKAN_DEVICE", "Which graphics card",
		"Only matters if your PC has more than one.", NULL},
	{"HALO2_PORT_VULKAN_LIGHT", "Simpler graphics", "Try turning this on if the game is jerky. It looks almost the same.", NULL},
	{"HALO2_PORT_SOUND_OUTPUT", "Sound", "", "auto"},
	{"PORT_ONLINE_HEADSET", "Player with the headset",
		"For voice chat. Automatic is whoever presses a button first at the title screen.", NULL},
	{"PORT_ONLINE_HEADSET_MICROPHONE", "Microphone",
		"Uses the microphone chosen in Windows. To talk and to hear, turn on the headphones too.", NULL},
	{"PORT_ONLINE_HEADSET_EARPIECE", "Headphones", "The other players' voices, where Windows plays its sound.", NULL},
	{"PORT_ONLINE_ADDRESS", "This PC's address",
		"Only needed if other PCs can't find you, for example over a VPN. Type off to turn network play off.", NULL},
	{"PORT_ONLINE_BROADCAST", "Other PCs' addresses",
		"Only needed if you can't find the other PCs. Put commas between addresses.", NULL},
	{"HALO2_PORT_WINDOW_MOUSE", "Mouse speed", "From 0 to 100. Higher is faster.", NULL},
	{"HALO2_PORT_WINDOW_MOUSE_ZOOM", "Mouse speed when zoomed in", "From 0.1 to 10. For example, 0.5 is half as fast.", NULL},
	{"HALO2_PORT_WINDOW_MOUSE_AIM", "Direct mouse aiming",
		"The mouse aims directly, not like a thumbstick. This turns off aim assist and the game's own look sensitivity.", NULL},
	{"HALO2_PORT_WINDOW_FULLSCREEN_KEY", "Full screen key",
		"Click, then press the key you want. Alt+Enter always works too.", NULL},
	{"HALO2_PORT_WINDOW_PLAYER", "Keyboard and first gamepad", "", NULL},
	{"HALO2_PORT_GAMEPADS", "Use gamepads", "", NULL},
	{"HALO2_PORT_GAMEPAD_SWAP_XY", "Swap X and Y", "Change this if the X and Y buttons are the wrong way round.", NULL},
	{"HALO2_PORT_GAMEPAD_KIND", "Controller shown in menus", "Only changes the picture.", NULL},
	{"HALO2_PORT_GAMEPAD_MAP", "Custom gamepad layout",
		"If your gamepad's buttons are mixed up, paste its line from SDL's game controller list.", NULL},
	{"HALO2_PORT_GAMEPAD_MAP_FILE", "Gamepad layouts from a file", "", NULL},
	{"HALO2_PORT_CAMPAIGN_PLAYERS", "Players on one screen",
		"The levels are made for two. With three or four, someone may have to wait in places.", NULL},
	{"HALO2_PORT_LOG", "Show error messages", "Tells you in a window when something goes wrong.", NULL},
	{"HALO2_PORT_LOG_MB", "Largest log file, in MB", "Up to 2000, or 0 for no limit.", NULL},
};

/* The values that a window offers of a setting that takes more. It leaves out a file of sound in the place of the headset,
   which is for tests, and a list of several players, which is for a script. Whoever has one in the file keeps it, as with
   every value that a list lacks. */
static const struct
{
	const char *name, *takes;
} offered[] = {
	{"PORT_ONLINE_HEADSET", "0|1|2|3"},
	{"PORT_ONLINE_HEADSET_MICROPHONE", "host"},
	{"PORT_ONLINE_HEADSET_EARPIECE", "host"},
};

/* The words for a choice's value. A line without a name is for every setting that has no words of its own for the value. The
   first line that fits counts, so those without a name stand last. "" is the game's own choice, where that is no value of
   the table's. */
static const struct
{
	const char *name, *value, *words;
} choices[] = {
	{"HALO2_PORT_COPY_IMAGE", "", "Ask me"},
	{"HALO2_PORT_COPY_IMAGE", "0", "Play from the image"},
	{"HALO2_PORT_COPY_IMAGE", "1", "Copy the files to this PC"},
	{"HALO2_PORT_WINDOW_FIT", "any", "Fit the window"},
	{"HALO2_PORT_WINDOW_FIT", "whole", "Whole steps only, for even pixels"},
	{"HALO2_PORT_WINDOW_FIT", "stretch", "Stretch to fill the window"},
	{"HALO2_PORT_MODEL_DETAIL", "full", "Full"},
	{"HALO2_PORT_MODEL_DETAIL", "three", "Simpler"},
	{"HALO2_PORT_MODEL_DETAIL", "four", "Simplest"},
	{"HALO2_PORT_GRAPHICS", "vulkan", "Graphics card (Vulkan)"},
	{"HALO2_PORT_GRAPHICS", "software", "Processor (very slow)"},
	{"HALO2_PORT_SOUND_OUTPUT", "windows", "Windows sound"},
	{"HALO2_PORT_SOUND_OUTPUT", "off", "No sound"},
	{"PORT_ONLINE_HEADSET", "0", "Player 1"},
	{"PORT_ONLINE_HEADSET", "1", "Player 2"},
	{"PORT_ONLINE_HEADSET", "2", "Player 3"},
	{"PORT_ONLINE_HEADSET", "3", "Player 4"},
	{"PORT_ONLINE_HEADSET_MICROPHONE", "", "Off"},
	{"PORT_ONLINE_HEADSET_MICROPHONE", "host", "This PC's microphone"},
	{"PORT_ONLINE_HEADSET_EARPIECE", "", "Off"},
	{"PORT_ONLINE_HEADSET_EARPIECE", "host", "This PC's sound"},
	{"HALO2_PORT_WINDOW_PLAYER", "", "Two players"},
	{"HALO2_PORT_WINDOW_PLAYER", "first", "The same player"},
	{"HALO2_PORT_GAMEPAD_KIND", "big", "Original Xbox controller"},
	{"HALO2_PORT_GAMEPAD_KIND", "slim", "Smaller Controller S"},
	{"HALO2_PORT_CAMPAIGN_PLAYERS", "3", "3 (experimental)"},
	{"HALO2_PORT_CAMPAIGN_PLAYERS", "4", "4 (experimental)"},
	{NULL, "", "Automatic"},
	{NULL, "auto", "Automatic"},
	{NULL, "0", "Off"},
	{NULL, "1", "On"},
};

/* settings that stay in the file alone: a phone's, Linux's, one that nearly nobody needs, and a file of
   keys, whose lines count beside the lists that the window has. A * at the end stands for any more letters */
static const char *const left_out[] = {"HALO2_PORT_TILT_AIM*", "HALO2_PORT_SOUND_ALSA_DEVICE", "HALO2_PORT_XBE",
	"HALO2_PORT_WINDOW_MAP_FILE"};
/* The settings that have a page of their own in the window, with its title. */
static const struct
{
	const char *name, *title;
} own_pages[] = {{"HALO2_PORT_WINDOW_MAP", "Keys"}, {"HALO2_PORT_WINDOW_MENU_MAP", "Keys in menus"}};
/* Choices that are for Linux alone. port_page_choice leaves them out. */
static const char *const other_systems[] = {"pulse", "alsa"};

static int is_left_out(const char *name)
{
	size_t i;
	for (i = 0; i < sizeof(left_out) / sizeof(left_out[0]); i++)
	{
		const size_t length = strcspn(left_out[i], "*");
		if (strncmp(name, left_out[i], length) == 0 && (left_out[i][length] || !name[length]))
			return 1;
	}
	return 0;
}

static const char *own_page(const char *name)
{
	size_t i;
	for (i = 0; i < sizeof(own_pages) / sizeof(own_pages[0]); i++)
		if (strcmp(name, own_pages[i].name) == 0)
			return own_pages[i].title;
	return NULL;
}

/* a label from the setting's own name: WINDOW_FIT is "Window fit" */
static const char *label_of(const char *name)
{
	static const char *const beginnings[] = {"HALO2_PORT_", "PORT_"};
	char *label, *at;
	size_t i;
	for (i = 0; i < sizeof(beginnings) / sizeof(beginnings[0]); i++)
		if (strncmp(name, beginnings[i], strlen(beginnings[i])) == 0)
		{
			name += strlen(beginnings[i]);
			break;
		}
	label = strdup(name);
	if (!label)
		return name;
	for (at = label; *at; at++)
		if (*at == '_')
			*at = ' ';
		else if (at != label && *at >= 'A' && *at <= 'Z')
			*at += 'a' - 'A';
	return label;
}

/* ---- the control for what a setting takes ---- */

static int is_form(const char *takes, const char *form)
{
	const size_t length = strcspn(takes, "|");
	return strlen(form) == length && strncmp(takes, form, length) == 0;
}

static enum port_page_control control_of(const struct port_setting_row *row)
{
	const char *at;
	int file = 0, folder = 0, text = 0;
	if (strcmp(row->text, "HALO2_PORT_DRIVE_D") == 0)
		return PORT_CONTROL_COPY; /* (the table says folder, and its words add the image) */
	if (strcmp(row->text, "HALO2_PORT_VULKAN_DEVICE") == 0)
		return PORT_CONTROL_CARD; /* (a part of a name in the table, so a whole one is as good) */
	if (strcmp(row->text, "HALO2_PORT_WINDOW_FULLSCREEN_KEY") == 0)
		return PORT_CONTROL_KEY;
	if (own_page(row->text))
		return PORT_CONTROL_KEYS;
	if (strcmp(row->takes, "0|1") == 0 && *row->usual)
		return PORT_CONTROL_CHECK;
	for (at = row->takes; *at; at += strcspn(at, "|"), at += *at == '|')
	{
		const char *const range = strstr(at, "..");
		file |= is_form(at, "file");
		folder |= is_form(at, "folder");
		text |= is_form(at, "*") || is_form(at, "address") || is_form(at, "addresses") ||
			(range && range < at + strcspn(at, "|"));
	}
	return folder ? PORT_CONTROL_FOLDER : file ? PORT_CONTROL_FILE : text ? PORT_CONTROL_TEXT : PORT_CONTROL_CHOICE;
}

static int is_of_another_system(const char *takes)
{
	size_t i;
	for (i = 0; i < sizeof(other_systems) / sizeof(other_systems[0]); i++)
		if (is_form(takes, other_systems[i]))
			return 1;
	return 0;
}

const char *port_page_choice(const struct port_page_setting *setting, size_t index, char *value, size_t size)
{
	const int own_choice_first = !*setting->usual; /* the game's own, with the value "" */
	size_t i;
	*value = 0;
	if (!own_choice_first || index > 0)
	{
		const char *at = setting->takes;
		size_t before = own_choice_first ? index - 1 : index; /* how many of the table's values come before it */
		while (is_of_another_system(at) || before-- > 0)
		{
			at += strcspn(at, "|");
			if (!*at++)
				return NULL;
		}
		snprintf(value, size, "%.*s", (int)strcspn(at, "|"), at);
	}
	for (i = 0; i < sizeof(choices) / sizeof(choices[0]); i++)
		if (strcmp(choices[i].value, value) == 0 && (!choices[i].name || strcmp(choices[i].name, setting->name) == 0))
			return choices[i].words;
	return value;
}

/* ---- the pages ---- */

/* the table's words without its backquotes, for a setting that has none of the window's */
static const char *help_of(const char *words)
{
	char *help = strdup(words ? words : ""), *to = help;
	const char *at;
	if (!help)
		return "";
	for (at = help; *at; at++)
		if (*at != '`')
			*to++ = *at;
	*to = 0;
	if (*help >= 'a' && *help <= 'z')
		*help -= 'a' - 'A';
	return help;
}

static void setting_fill(struct port_page_setting *setting, const struct port_setting_row *row, const char *words)
{
	struct port_setting_row shown = *row;
	size_t i;
	for (i = 0; i < sizeof(offered) / sizeof(offered[0]); i++)
		if (strcmp(offered[i].name, row->text) == 0)
			shown.takes = offered[i].takes;
	setting->name = row->text;
	setting->takes = shown.takes;
	setting->usual = row->usual;
	setting->control = control_of(&shown);
	for (i = 0; i < sizeof(known) / sizeof(known[0]); i++)
		if (strcmp(known[i].name, row->text) == 0)
		{
			setting->label = known[i].label;
			setting->help = known[i].help;
			if (known[i].start)
				setting->usual = known[i].start;
			return;
		}
	setting->label = label_of(row->text);
	setting->help = help_of(words);
}

static struct port_page *pages;
static size_t made;

static struct port_page *page_add(const char *title, struct port_page_setting *settings)
{
	pages[made].title = title;
	pages[made].settings = settings;
	return &pages[made++];
}

/* the pages of the table's rows FROM to TO that have one each; the answer is where the next setting goes */
static struct port_page_setting *own_pages_make(size_t from, size_t to, struct port_page_setting *setting)
{
	for (; from < to; from++)
		if (port_setting_rows[from].kind == PORT_ROW_SETTING && own_page(port_setting_rows[from].text))
		{
			page_add(own_page(port_setting_rows[from].text), setting)->count = 1;
			setting_fill(setting++, &port_setting_rows[from], "");
		}
	return setting;
}

const struct port_page *port_settings_pages(size_t *count)
{
	const char *group = NULL, *words = NULL;
	struct port_page_setting *settings, *setting;
	size_t i, k, from = 0;
	*count = made;
	if (made)
		return pages;
	/* (there are fewer of each than rows) */
	pages = (struct port_page *)calloc(PORT_SETTING_ROWS, sizeof(*pages));
	settings = setting = (struct port_page_setting *)calloc(PORT_SETTING_ROWS, sizeof(*settings));
	if (!pages || !settings)
	{
		free(pages);
		free(settings);
		return NULL;
	}
	for (i = 0; i < PORT_SETTING_ROWS; i++)
	{
		const struct port_setting_row *row = &port_setting_rows[i];
		if (row->kind == PORT_ROW_VARIABLES || row->kind == PORT_ROW_OUTSIDE)
			break; /* the player's groups come first */
		if (row->kind == PORT_ROW_GROUP)
		{
			setting = own_pages_make(from, i, setting);
			group = row->text;
			from = i;
		}
		else if (row->kind == PORT_ROW_WORDS)
			words = row->text;
		else if (!is_left_out(row->text) && !own_page(row->text))
		{
			if (group)
			{
				struct port_page *page = page_add(group, setting);
				for (k = 0; k < sizeof(titles) / sizeof(titles[0]); k++)
					if (strcmp(titles[k].group, group) == 0)
						page->title = titles[k].title;
				group = NULL;
			}
			setting_fill(setting++, row, words);
			pages[made - 1].count++;
		}
	}
	own_pages_make(from, i, setting);
	*count = made;
	return pages;
}
