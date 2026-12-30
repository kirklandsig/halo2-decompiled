/* port/runtime/windows/settings_key_page.h: a page of keys in the settings window. Each row is a thing to do in the game,
   and each of its keys a pill: a click on it waits for another key, and the cross in it takes the key away.

   settings_key_lists.h has what the rows say. Each pill is a button of Windows's own that is drawn here, so the Tab key
   and a screen reader find it. */
#ifndef PORT_RUNTIME_SETTINGS_KEY_PAGE_H
#define PORT_RUNTIME_SETTINGS_KEY_PAGE_H

#include "settings_key_lists.h"
#include "settings_window_calls.h"

/* A control's number: the first, its list, its row, and its place there: a pill, "+" or Reset */
enum { PORT_KEY_ID = 4000, PORT_KEY_ID_LIST = 1000, PORT_KEY_ID_ROW = 20, PORT_KEY_PILLS = 16, PORT_KEY_ADD = 16,
	PORT_KEY_RESET = 17, PORT_KEY_NONE = 18 };

struct port_look
{
	void *instance, *plain_font, *bold_font;
	int dots; /* of the display, to an inch */
};

/* makes the rows' controls on PAGE */
void port_key_page_make(enum port_key_list list, void *page, const struct port_look *look);
/* what the lists have now, on every page that is made */
void port_key_pages_show(void);
/* puts the rows from TOP on into WIDTH, and returns where they end */
int port_key_page_arrange(enum port_key_list list, int top, int left, int width);

/* The player's list from the file: there is nothing to undo then. */
void port_key_page_put(enum port_key_list list, const char *text);
int port_key_page_can_undo(enum port_key_list list);
void port_key_page_undo(enum port_key_list list);
void port_key_page_reset(enum port_key_list list);

/* messages: a page's WM_COMMAND and WM_DRAWITEM, and every message before the window has it. 1 where it is done with */
int port_key_page_command(unsigned id, unsigned what, void *control);
int port_key_page_draw(const struct drawn_control *item);
int port_key_page_message(const struct window_message *message);

/* The window's side (settings_window.c): words on what a change did, and that rows need their places anew */
void port_key_page_said(const char *words);
void port_key_page_changed(void);

#endif
