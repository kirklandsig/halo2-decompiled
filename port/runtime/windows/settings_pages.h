/* port/runtime/windows/settings_pages.h: the pages of a settings window, made from settings_table.h.

   Each GROUP of the table is a page, except one whose settings are all left out. The table's words are for a reader of
   settings.txt, who wants all of it. A window needs few and plain ones: settings_pages.c has those for the known settings,
   and the names of their choices. A setting that is new in the table is on its page by itself, with a name made from its
   own and the table's words. The few that are left out stay in the file alone.

   As with settings_change.h beside it, nothing here opens a window, and the test runs on Linux. The words and the choices
   are for a player on Windows. */
#ifndef PORT_RUNTIME_SETTINGS_PAGES_H
#define PORT_RUNTIME_SETTINGS_PAGES_H

#include <stddef.h>

enum port_page_control
{
	PORT_CONTROL_CHECK,  /* 0 or 1, and the table says which is usual */
	PORT_CONTROL_CHOICE, /* one word of a list */
	PORT_CONTROL_CARD,   /* one of the PC's graphics cards, by its name */
	PORT_CONTROL_KEY,    /* the key that the player presses */
	PORT_CONTROL_KEYS,   /* a list of keys, on a page of its own (settings_key_page.c) */
	PORT_CONTROL_FILE,   /* text, with a button that chooses a file */
	PORT_CONTROL_FOLDER, /* text, with a button that chooses a folder */
	PORT_CONTROL_COPY,   /* the player's copy of the game: text, with a button for a disc image and one for a folder */
	PORT_CONTROL_TEXT    /* text alone */
};

struct port_page_setting
{
	const char *name;  /* as settings.txt has it */
	const char *label, *help; /* for the player */
	const char *takes; /* the values it takes, in the form of settings_table.h; fewer where a window offers fewer */
	const char *usual; /* what counts without a line in the file, or "" where the game works it out */
	enum port_page_control control;
};

struct port_page
{
	const char *title;
	const struct port_page_setting *settings;
	size_t count;
};

/* Returns the pages in the table's order, a list of keys behind the page of its group, and puts their number into *COUNT.
   Each call returns the same ones, and the caller frees nothing. Returns NULL, with 0 in *COUNT, without the memory for
   them. */
const struct port_page *port_settings_pages(size_t *count);

/* Returns the words for the player of choice INDEX, counted from 0, of a setting with PORT_CONTROL_CHOICE, or NULL behind
   the last. Puts the choice's value for the file into VALUE, which has room for SIZE bytes. A value without words of its
   own is its words too: the answer is VALUE then. Choices of another system are left out. Where the game works out the
   usual value, the first choice is that, with the value "". */
const char *port_page_choice(const struct port_page_setting *setting, size_t index, char *value, size_t size);

#endif
