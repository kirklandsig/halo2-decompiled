/* port/runtime/windows/settings_cards.h: the PC's graphics cards by name, for the settings window.

   To list them, Vulkan loads the drivers of all cards, and a bad driver can crash or never answer. So the window does not
   ask: it starts its own program once more with PORT_CARDS_OPTION, and that copy, which shows no window, writes the names
   into a pipe and ends. Whatever happens to it, the window goes on. */
#ifndef PORT_RUNTIME_SETTINGS_CARDS_H
#define PORT_RUNTIME_SETTINGS_CARDS_H

#include <stddef.h>

#define PORT_CARDS_OPTION "--list-cards"

/* all that the copy does. It does not return */
void port_cards_write(void);

/* starts the copy. port_cards_answer then says how far it is, and the names are there from READY on: "" behind the last */
void port_cards_ask(void);
enum port_cards { PORT_CARDS_NONE, PORT_CARDS_ASKED, PORT_CARDS_READY };
enum port_cards port_cards_answer(void);
const char *port_cards_name(size_t index);

/* ends a copy that still runs */
void port_cards_stop(void);

#endif
