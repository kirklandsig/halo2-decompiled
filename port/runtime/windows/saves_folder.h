/* port/runtime/windows/saves_folder.h: where the game keeps its saves and settings when a player starts it, for the
   programs beside it: check-pc.exe and halo2-settings.exe.

   Linking saves_folder.c lets both programs read the game's settings.txt,
   including one in a folder named "drives" beside the program. It supplies
   port_settings_place (../runtime.h), which the runtime calls to find the file.
   HALO2_PORT_SETTINGS_FILE overrides this lookup. A value of "0" disables
   loading. Any other nonempty value names the file to read. */
#ifndef PORT_WINDOWS_SAVES_FOLDER_H
#define PORT_WINDOWS_SAVES_FOLDER_H

#include <stddef.h>

#define PATH_ROOM 1200

/* whether a path names a folder, inside the image of a disc too */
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
