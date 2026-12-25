/* port/runtime/launch_windows.h: the game started by a player
   (launch_windows.c), for the start-up (windows/start.c), which asks it first,
   and what play.cmd and it have between them. */
#ifndef PORT_LAUNCH_WINDOWS_H
#define PORT_LAUNCH_WINDOWS_H

#define PORT_START_FILE "play.cmd"
/* play.cmd's two notes: that it is the one who starts the program, and of
   which build it is ("port build: NAME"); and what was dropped on it */
#define PORT_START_FILE_SETTING "HALO2_PORT_START_FILE"
#define PORT_DROPPED_SETTING "HALO2_PORT_DROPPED"

/* Plays the game for a player who started the program, and returns the status
   the program ends with: 0, or PORT_LAUNCH_TOLD_WRONG once it has said in the
   text window what went wrong. PORT_LAUNCH_OTHER_BUILD, with nothing said and
   nothing done: play.cmd is another build's, and says so itself.
   PORT_LAUNCH_NOT: no player started the program this way, and it is to go on
   as the game. */
#define PORT_LAUNCH_NOT (-1)
#define PORT_LAUNCH_TOLD_WRONG 1
#define PORT_LAUNCH_OTHER_BUILD 2
int __cdecl port_launch(int argc, char **argv);

#endif
