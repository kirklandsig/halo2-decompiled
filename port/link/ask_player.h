/* port/link/ask_player.h: asks the player for something before the game
   starts, and shows how far a copy is (ask_player.c). Host code on both sides:
   no platform type appears. */
#ifndef PORT_LINK_ASK_PLAYER_H
#define PORT_LINK_ASK_PLAYER_H

#include <stddef.h>

enum port_answer
{
	PORT_ANSWER_NAME,  /* a file was chosen, the dialog answer is yes, or the terminal reply is nonempty */
	PORT_ANSWER_END,   /* the player wants none */
	PORT_ANSWER_NO_WAY /* nobody can be asked */
};

/* Shows the text and asks for the name of a file, a disc image or
   default.xbe. The name goes to NAME. */
enum port_answer port_ask_for_copy(const char *text, char *name, size_t size);

/* A question with two answers, yes and no */
struct port_question
{
	const char *text;     /* ends in a question for yes or no, the words on Windows's buttons */
	const char *yes, *no; /* the words on a Linux desktop's buttons */
	int usual;            /* the answer that Enter gives: 1 for yes */
	const char *word;     /* what the player types in a terminal for the other answer */
	const char *prompt;   /* the terminal's last line, which says what the word and an empty line mean */
};

/* Asks the question and returns 1 for yes or 0 for no. Who closes the window says no. -1 where nobody can be asked. */
int port_ask_yes_or_no(const struct port_question *question);

/* Cleans up a file name in place. Removes spaces and tabs from both ends
   and carriage returns and newlines from the end. Then it removes
   one matching pair of quotation marks.
   Outside Windows, a terminal can add marks when the player drops a file
   into it. The function removes backslash escapes from unquoted names
   and restores apostrophes in single-quoted names. It also removes a
   leading "file://" when a name follows it. */
void port_bare_name(char *name);

/* The window that shows how far a copy is, where the desktop has one. say
   takes hundredths and returns 1 when the player wants the copy to stop. */
void port_progress_begin(const char *text);
int port_progress_say(int hundredths);
void port_progress_end(void);

#endif
