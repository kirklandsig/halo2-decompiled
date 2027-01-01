/* port/runtime/start_beside.c: lets the game's Linux start-up run play.sh
   beside the program when HALO2_PORT_DRIVE_D is unset or empty. That
   setting names the player's copy of the game: a folder with the disc's
   files, or the image of the disc.

   A player's folder (port/link/player_folder.py) holds the program and its
   start file, play.sh, which asks the program to find the player's copy of
   the game and asks for the window, the graphics card and the sound. A file
   manager may open play.sh as text and start the program itself, which then
   lacks the settings the script would supply. So where play.sh lies beside
   the program and HALO2_PORT_DRIVE_D is unset or empty, the program tries to
   run play.sh in its place. A normal launch restarts it with that setting.

   Only that setting is checked. A player may have another one of the port's
   in the whole desktop's environment (the window's size, say), and play.sh
   leaves those as they are. */
#ifdef __linux__
#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "runtime.h"

/* Replace this process with /bin/sh running the neighboring play.sh
   if HALO2_PORT_DRIVE_D is unset or empty. Pass on the arguments after
   the program name. Return if the setting has any nonempty value or
   the script cannot be started. The value "ask" tells the program to use
   the last copy or ask the player for one. Even that counts because
   play.sh can set it before it starts the program again.

   The startup function in memory.c must call this first. A separate
   constructor of the same priority leaves the order up to the linker.
   If port_player_start redirects standard error to a file in memory,
   play.sh inherits that file, assumes somebody reads it and shows no
   message window. */
void port_start_beside(int argc, char **argv, char **envp)
{
	static const char prefix[] = "HALO2_PORT_DRIVE_D=";
	char place[4096], *name;
	char **words;
	ssize_t length;
	int i;
	/* (an empty name is no folder: play.sh reads it so too) */
	for (; *envp; envp++)
		if (!strncmp(*envp, prefix, sizeof(prefix) - 1) && (*envp)[sizeof(prefix) - 1])
			return;
	length = readlink("/proc/self/exe", place, sizeof(place) - sizeof("play.sh"));
	if (argc < 1 || length <= 0 || (size_t)length >= sizeof(place) - sizeof("play.sh"))
		return;
	place[length] = 0;
	name = strrchr(place, '/');
	if (!name)
		return;
	strcpy(name + 1, "play.sh");
	if (access(place, R_OK))
		return;
	words = calloc((size_t)argc + 3, sizeof(*words));
	if (!words)
		return;
	words[0] = (char *)"sh";
	words[1] = place;
	for (i = 1; i < argc; i++)
		words[i + 1] = argv[i];
	execv("/bin/sh", words);
	/* no shell: the program goes on as it always did */
	free(words);
}
#endif
