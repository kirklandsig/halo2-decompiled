/* Messages for the log of the PC port, each written once per run. They report what the console's game passes over
   in silence, such as a level that asks for more than there is room for or a file that cannot be read. Nothing here is
   in the original game or in its matching build. */

#ifndef GAME_NOTES_H
#define GAME_NOTES_H

#if GAME_BUILD

/* Writes the text to the log as one line, the first time it is given. The caller passes a string literal, because
   the address of the text identifies the message. Any thread may call it. The function is in port/runtime/console.c.
   In a program without the port it does nothing. */
#ifdef PORT_GAME_NOTES
extern "C" void __cdecl port_game_note(char const *text) PORT_C_LABEL("port_game_note");
#else
inline void port_game_note(char const *) {}
#endif

#endif

#endif
