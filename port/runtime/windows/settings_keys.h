/* port/runtime/windows/settings_keys.h: the keys of the keyboard, for a field of the settings window that takes the key which
   the player presses. A key's name is the game's own (port/window/window_map.c), and its words are what Windows calls the
   key on the player's keyboard. */
#ifndef PORT_RUNTIME_SETTINGS_KEYS_H
#define PORT_RUNTIME_SETTINGS_KEYS_H

#include "settings_window_calls.h"

enum { PORT_KEY_ROOM = 64 };

/* What a message is for a field that waits for a key. A key's NAME comes with TAKEN. Escape stops the waiting. So does
   Alt, which is for the window's own shortcuts; that message is still the window's, as every OTHER one is. MORE is part of a key
   that says nothing yet: the end of a press, a key held down, or one that the game has no use for. */
enum port_key { PORT_KEY_OTHER, PORT_KEY_MORE, PORT_KEY_TAKEN, PORT_KEY_ESCAPE, PORT_KEY_ALT };
enum port_key port_key_of(const struct window_message *message, char name[PORT_KEY_ROOM]);

/* the words for a key's name: "No key" for none, and the name itself where it is no key's */
void port_key_words(const char *name, wide words[PORT_KEY_ROOM]);

#endif
