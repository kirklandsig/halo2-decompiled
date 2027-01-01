/* port/runtime/launch_windows.h: declares the Windows launcher in launch_windows.c.
   With argv[0] and the launcher present, windows/start.c calls port_launch
   before loading settings. PORT_LAUNCH_NOT lets startup continue here.
   The settings pass the build name and command line text from play.cmd. */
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
   PORT_LAUNCH_NOT means the launcher did not recognize a player's start.
   The program is to go on as the game. */
#define PORT_LAUNCH_NOT (-1)
#define PORT_LAUNCH_TOLD_WRONG 1
#define PORT_LAUNCH_OTHER_BUILD 2
int __cdecl port_launch(int argc, char **argv);

#endif
