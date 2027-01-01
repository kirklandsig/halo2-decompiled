/* port/runtime/windows/settings_key_page.h connects the two key pages to the settings window.
   Each row shows up to 16 keys for one action as pills. Click a pill to change its key or its cross to remove it.
   Each pill is a Windows button so Tab and screen readers can find it. */
#ifndef PORT_RUNTIME_SETTINGS_KEY_PAGE_H
#define PORT_RUNTIME_SETTINGS_KEY_PAGE_H

#include "settings_key_lists.h"
#include "settings_window_calls.h"

/* A control's number is PORT_KEY_ID + list * PORT_KEY_ID_LIST + row * PORT_KEY_ID_ROW + place.
   Places below PORT_KEY_PILLS are pills. The remaining controls are "+", Reset and "No key". */
enum { PORT_KEY_ID = 4000, PORT_KEY_ID_LIST = 1000, PORT_KEY_ID_ROW = 20, PORT_KEY_PILLS = 16, PORT_KEY_ADD = 16,
	PORT_KEY_RESET = 17, PORT_KEY_NONE = 18 };

struct port_look
{
	void *instance, *plain_font, *bold_font;
};

/* Create the row controls on PAGE. */
void port_key_page_make(enum port_key_list list, void *page, const struct port_look *look);

/* Show the current keys on both pages that have been created and call port_key_page_changed. */
void port_key_pages_show(void);

/* Lay out the rows from TOP and LEFT within WIDTH and return the position after the last gap. */
int port_key_page_arrange(enum port_key_list list, int top, int left, int width);

/* Load TEXT from the file, cancel any wait for a key and clear this page's undo history. */
void port_key_page_put(enum port_key_list list, const char *text);

/* Return 1 if the page has an edit to undo. */
int port_key_page_can_undo(enum port_key_list list);

/* Undo the last change on this page, including a reset. */
void port_key_page_undo(enum port_key_list list);

/* Clear the whole list to restore the keys the game uses without it. */
void port_key_page_reset(enum port_key_list list);

/* Handle a page's WM_COMMAND. ID and WHAT are the control number and notification in the low and high
   halves of wparam. CONTROL is the window in lparam. All three handlers return 1 if they consumed the
   message or 0 for the window to handle it. */
int port_key_page_command(unsigned id, unsigned what, void *control);

/* Draw the control requested by the page's WM_DRAWITEM. */
int port_key_page_draw(const struct drawn_control *item);

/* Check each message for keyboard and mouse input before the window handles it. */
int port_key_page_message(const struct window_message *message);

/* The key pages call these functions in settings_window.c. */

/* Show WORDS above the rows or restore the usual line for an empty string. */
void port_key_page_said(const char *words);

/* Update the Undo button and arrange the rows on the visible key page. */
void port_key_page_changed(void);

/* Hide CONTROL and direct its keyboard focus to INSTEAD. */
void port_settings_hide(void *control, void *instead);

/* Scale a size for the display's resolution. */
int scaled(int size);

/* Set a control's text from UTF-8. */
void show_text(void *window, const char *text);

/* Return a copy of TEXT. The caller frees it. */
char *copied(const char *text);

#endif
