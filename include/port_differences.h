/* The small differences between the PC version and the console's code, each in one line of the source.

   Most stand where the console trusts a number too far: it reads or writes past its data, takes what a variable happened
   to hold, or never leaves a loop. PORT_ lines are nothing at all in the matching build, and CONSOLE_ONLY is nothing in
   the PC version. */

#ifndef PORT_DIFFERENCES_H
#define PORT_DIFFERENCES_H

#include "game_notes.h"

#if GAME_BUILD

#define PORT_ONLY(code) code
#define CONSOLE_ONLY(code)
#define PORT_OR_CONSOLE(port_form, console_form) port_form
#define PORT_ALSO(parameter) , parameter

/* Leaves the function, with a result or without one. A note goes to the log once and says what the player will miss
   (port_game_note). */
#define PORT_RETURN_IF(condition, result) if (condition) return result
#define PORT_RETURN_WITH_NOTE_IF(condition, result, note) if (condition) { port_game_note(note); return result; }
#define PORT_LEAVE_IF(condition) if (condition) return

/* Leaves the loop, or goes on with its next turn. */
#define PORT_BREAK_IF(condition) if (condition) break
#define PORT_CONTINUE_IF(condition) if (condition) continue
#define PORT_BREAK_WITH_NOTE_IF(condition, note) if (condition) { port_game_note(note); break; }

/* Gives a value to a variable that the console leaves unset or takes unchecked. */
#define PORT_SET(variable, value) variable = value
#define PORT_SET_IF(condition, variable, value) if (condition) variable = value
#define PORT_SET_WITH_NOTE_IF(condition, variable, value, note) if (condition) { port_game_note(note); variable = value; }

/* A further condition: behind a test, in front of one, or as the test of an else that has none on the console. */
#define PORT_AND(condition) && (condition)
#define PORT_AND_FIRST(condition) (condition) &&
#define PORT_OR_FIRST(condition) (condition) ||
#define PORT_IF(condition) if (condition)

#else

#define PORT_ONLY(code)
#define CONSOLE_ONLY(code) code
#define PORT_OR_CONSOLE(port_form, console_form) console_form
#define PORT_ALSO(parameter)
#define PORT_RETURN_IF(condition, result)
#define PORT_RETURN_WITH_NOTE_IF(condition, result, note)
#define PORT_LEAVE_IF(condition)
#define PORT_BREAK_IF(condition)
#define PORT_CONTINUE_IF(condition)
#define PORT_BREAK_WITH_NOTE_IF(condition, note)
#define PORT_SET(variable, value)
#define PORT_SET_IF(condition, variable, value)
#define PORT_SET_WITH_NOTE_IF(condition, variable, value, note)
#define PORT_AND(condition)
#define PORT_AND_FIRST(condition)
#define PORT_OR_FIRST(condition)
#define PORT_IF(condition)

#endif

#endif
