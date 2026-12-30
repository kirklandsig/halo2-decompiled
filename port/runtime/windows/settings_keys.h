/* port/runtime/windows/settings_keys.h: the keys of the keyboard, for a field of the settings window that takes the key which
   the player presses. A key's name is the game's own (port/window/window_map.c), and its words are what Windows calls the
   key on the player's keyboard. */
#ifndef PORT_RUNTIME_SETTINGS_KEYS_H
#define PORT_RUNTIME_SETTINGS_KEYS_H

#include "settings_window_calls.h"

enum { PORT_KEY_ROOM = 64 };

/* How a field waiting for a key handles a message. */
enum port_key
{
	PORT_KEY_OTHER,   /* Leave a non-keyboard message to the window. */
	PORT_KEY_IGNORED, /* Discard a release, repeat or unusable key and keep waiting. */
	PORT_KEY_TAKEN,   /* Accept the key. Only this result puts its name in NAME. */
	PORT_KEY_ESCAPE,  /* Stop waiting. */
	PORT_KEY_ALT      /* Stop waiting and let the window handle the shortcut. */
};
enum port_key port_key_of(const struct window_message *message, char name[PORT_KEY_ROOM]);

/* Puts Windows's label for NAME in WORDS. "none" gives "No key". If NAME is unknown or Windows has no label,
   the button shows NAME itself. */
void port_key_words(const char *name, wide words[PORT_KEY_ROOM]);

#endif
