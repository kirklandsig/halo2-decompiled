/* The PC port logs up to 64 messages per run, one per string address. They report such problems
   as a level that asks for more than there is room for or a file that cannot be read.
   The matching build omits these messages. */

#ifndef GAME_NOTES_H
#define GAME_NOTES_H

#if GAME_BUILD

/* Logs one line per string address until the table fills. Pass text with a permanent address.
   Any thread may call it. The function is in port/runtime/console.c.
   Without PORT_GAME_NOTES it does nothing. */
#ifdef PORT_GAME_NOTES
extern "C" void __cdecl port_game_note(char const *text) PORT_C_LABEL("port_game_note");
#else
inline void port_game_note(char const *) {}
#endif

#endif

#endif
