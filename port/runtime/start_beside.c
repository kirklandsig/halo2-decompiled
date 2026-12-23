/* port/runtime/start_beside.c: a start of the game's program with no
   settings, on Linux.

   A player's folder (port/runtime/linux/folder.py) holds the program and
   its start file, play.sh, which finds the player's own files and asks for
   the window, the graphics card and the sound. A file manager opens play.sh
   as a text at a double click, and starts the program at one: so the program
   itself is what most players start. Started that way it had no folder of
   files, no window and no sound.

   So where the environment has no setting of the port's at all and play.sh
   lies beside the program, the program becomes play.sh, with the words it
   was started with. play.sh starts the program again with its settings, and
   that start stays the program.

   memory.c's start-up function calls it before anything else, and it is no
   start-up function of its own: two of the same number run in the order the
   files were linked, and behind player.c's part play.sh would get a standard
   error that is a file in memory. It would then take the player for somebody
   who reads its lines, and show no message window. */
#ifdef __linux__
#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "runtime.h"

void port_start_beside(int argc, char **argv, char **envp)
{
	char place[4096], *name;
	char **words;
	ssize_t length;
	int i;
	for (; *envp; envp++)
		if (!strncmp(*envp, "HALO2_PORT_", 11))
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
