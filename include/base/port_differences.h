/* These macros select small differences between the PC and console versions where they occur in the source.

   Most guard against cases where the console reads or writes past its data, uses an unset variable or never leaves
   a loop. When GAME_BUILD is nonzero the macros give the PC version. When it is zero or undefined they give
   the matching build, whose machine code is compared with the console's. PORT_OR_CONSOLE selects the PC or
   console form. The other PORT_ macros
   expand to nothing in the matching build. CONSOLE_ONLY expands to nothing in the PC version. */

#ifndef PORT_DIFFERENCES_H
#define PORT_DIFFERENCES_H

#include "game_notes.h"

#if GAME_BUILD

#define PORT_ONLY(code) code
#define CONSOLE_ONLY(code)
#define PORT_OR_CONSOLE(port_form, console_form) port_form
#define PORT_ALSO(parameter) , parameter

/* Leaves the function when the condition is true, with a result or without one.
   PORT_RETURN_WITH_NOTE_IF also calls port_game_note to report what the player will miss.
   Each run logs up to 64 messages, counting each string address only once. */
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

/* Gives this value when the condition is true, and otherwise the expression that follows, which is all that the
   console has: index = PORT_VALUE_IF(slot < 0, NONE) indices[slot];
   It must stand at the start of an expression, as after =, a comma or an opening bracket. An operator in front of it
   would join the condition. */
#define PORT_VALUE_IF(condition, value) (condition) ? (value) :

/* Adds a condition before or after an existing test. PORT_IF makes a statement conditional on the PC.
   After else, it turns the console's else into an else if. */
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
#define PORT_VALUE_IF(condition, value)
#define PORT_AND(condition)
#define PORT_AND_FIRST(condition)
#define PORT_OR_FIRST(condition)
#define PORT_IF(condition)

#endif

#endif
