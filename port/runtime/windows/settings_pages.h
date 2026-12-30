/* port/runtime/windows/settings_pages.h: the pages of a settings window, made from settings_table.h.

   Each GROUP of the table is a page. The table's words are for a reader of settings.txt, who wants all of it. A window
   needs few and plain ones: settings_pages.c has those for the known settings, and the names of their choices. A setting
   that is new in the table is on its page by itself, with a name made from its own and the table's words. The few that are
   left out stay in the file alone.

   As settings_change.h beside it, nothing here belongs to one system or one kind of window. */
#ifndef PORT_RUNTIME_SETTINGS_PAGES_H
#define PORT_RUNTIME_SETTINGS_PAGES_H

#include <stddef.h>

enum port_page_control
{
	PORT_CONTROL_CHECK,  /* 0 or 1, and the table says which is usual */
	PORT_CONTROL_CHOICE, /* one word of a list */
	PORT_CONTROL_CARD,   /* one of the PC's graphics cards, by its name */
	PORT_CONTROL_KEY,    /* the key that the player presses */
	PORT_CONTROL_FILE,   /* text, with a button that chooses a file, */
	PORT_CONTROL_FOLDER, /* a folder, */
	PORT_CONTROL_COPY,   /* or either: the player's copy of the game */
	PORT_CONTROL_TEXT
};

struct port_page_setting
{
	const char *name;  /* as settings.txt has it */
	const char *label, *help; /* for the player */
	const char *takes; /* the table's, or those of it that a window offers */
	const char *usual; /* what counts without a line in the file, or "" where the game works it out */
	enum port_page_control control;
};

struct port_page
{
	const char *title;
	const struct port_page_setting *settings;
	size_t count;
};

/* The pages, in the table's order, and their number. They stay. NULL without the memory for them. */
const struct port_page *port_settings_pages(size_t *count);

/* The choice INDEX of a setting with PORT_CONTROL_CHOICE: its VALUE for the file, and its words for the player as the
   answer. NULL behind the last. Choices of another system are left out. Where the game works out the usual value, the
   first choice is that, with the value "". */
const char *port_page_choice(const struct port_page_setting *setting, size_t index, char *value, size_t size);

#endif
