/* port/link/ask_player.h: asks the player for something before the game
   starts, and shows how far a copy is (ask_player.c). Host code on both sides:
   no platform type appears. */
#ifndef PORT_LINK_ASK_PLAYER_H
#define PORT_LINK_ASK_PLAYER_H

#include <stddef.h>

enum port_answer
{
	PORT_ANSWER_NAME,  /* a name was given */
	PORT_ANSWER_END,   /* the player wants none */
	PORT_ANSWER_NO_WAY /* nobody can be asked */
};

/* Shows the text and asks for the name of a file, a disc image or
   default.xbe. The name goes to NAME. */
enum port_answer port_ask_for_copy(const char *text, char *name, size_t size);

/* Shows the text and has the player choose between copying an image's files (1) and not (0). Who closes the window wants
   no copy. -1 where nobody can be asked. */
int port_ask_to_copy(const char *text);

/* Takes the marks off a name that a player gave, in place: white space and one
   pair of quotation marks around it. Except on Windows it also takes off the
   backslashes a terminal puts in for a file that is dropped into it, and
   "file://" at the start. */
void port_bare_name(char *name);

/* The window that shows how far a copy is, where the desktop has one. say
   takes hundredths and returns 1 when the player wants the copy to stop. */
void port_progress_begin(const char *text);
int port_progress_say(int hundredths);
void port_progress_end(void);

#endif
