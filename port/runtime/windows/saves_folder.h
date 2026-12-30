/* port/runtime/windows/saves_folder.h: where the game keeps its saves and settings when a player starts it, for the
   programs beside it: check-pc.exe and halo2-settings.exe.

   Linking saves_folder.c is enough for settings.txt: it has port_settings_place (../runtime.h), which the runtime asks for
   the file. So both programs read the game's own, in a folder "drives" beside the program too. */
#ifndef PORT_WINDOWS_SAVES_FOLDER_H
#define PORT_WINDOWS_SAVES_FOLDER_H

#include <stddef.h>

#define PATH_ROOM 1200

/* The folder containing this program, in the character encoding the game uses.
   Returns 0 on success or -1 if the path cannot be read, does not fit or contains
   a character the encoding cannot represent. */
int own_folder(char *folder, size_t size);
int is_folder(const char *path);

/* saves_folder writes the path for saves, settings and map copies.
   It follows the launcher's rule and then the runtime's (port/runtime/paths.c).
   It returns SAVES_NAMED for HALO2_PORT_ROOT, SAVES_BESIDE for the drives
   folder beside the program or SAVES_USERS for the runtime's default folder,
   in that order of preference. The default is halo2-port under the user's local
   application data folder or, if that is unavailable, under the program folder
   or the current folder. It returns -1 if it cannot get the
   path, fit it in the buffer or represent its characters. */
enum { SAVES_NAMED, SAVES_BESIDE, SAVES_USERS };
int saves_folder(char *folder, size_t size);

#endif
