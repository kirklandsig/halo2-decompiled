/* What the game on a PC says in the port's log, once a run: that a level asks for more than there is room for, or that a
   file cannot be read, where the console's game went wrong without a word. Nothing here is in the original game or in its
   matching build. */

#ifndef GAME_NOTES_H
#define GAME_NOTES_H

#if GAME_BUILD

/* Writes a line of this text the first time it is given. The text is one that stays, a literal: it is known by its place.
   Any thread may call it. port/runtime/console.c has it; a program without the port says nothing. */
#ifdef PORT_GAME_NOTES
extern "C" void __cdecl port_game_note(char const *text) PORT_C_LABEL("port_game_note");
#else
inline void port_game_note(char const *) {}
#endif

#endif

#endif
