/* port/runtime/windows/settings_cards.h: the PC's graphics cards by name, for the settings window.

   To list them, Vulkan loads the drivers of all cards, and a bad driver can crash or never answer. So the window does not
   ask: it starts its own program once more with PORT_CARDS_OPTION, and that copy, which shows no window, writes the names
   into a pipe and ends. Whatever happens to it, the window goes on. */
#ifndef PORT_RUNTIME_SETTINGS_CARDS_H
#define PORT_RUNTIME_SETTINGS_CARDS_H

#include <stddef.h>

#define PORT_CARDS_OPTION "--list-cards"

/* Write the PC's non-CPU graphics card names to standard output, one per line,
   and end the process. This is all that the copy does. It does not return. */
void port_cards_write(void);

/* Start the copy. If it cannot start, port_cards_answer returns PORT_CARDS_NONE. */
void port_cards_ask(void);

enum port_cards_state
{
	PORT_CARDS_NONE,  /* No request, or the copy failed, timed out, was stopped or found no cards. */
	PORT_CARDS_ASKED, /* Still waiting for the copy. */
	PORT_CARDS_READY  /* The names are ready to read. */
};

/* Poll without waiting. Call again while the result is PORT_CARDS_ASKED.
   This call collects the names or stops the copy if it takes too long. */
enum port_cards_state port_cards_answer(void);

/* Returns the name at INDEX, counting from 0, or "" before the names arrive or past the last card. */
const char *port_cards_name(size_t index);

/* ends a copy that still runs */
void port_cards_stop(void);

#endif
