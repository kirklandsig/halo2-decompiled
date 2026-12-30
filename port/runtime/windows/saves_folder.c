/* port/runtime/windows/saves_folder.c: where the game keeps its saves and settings when a player starts it, for the
   programs beside it (saves_folder.h). */

#ifdef _WIN32

#include "../host_windows.h"
#include "../host_settings.h"
#include "../disc_files.h"
#include "saves_folder.h"

int port_root_folder(char *folder, size_t size); /* port/runtime/paths.c */

/* Whether a path names a folder. The player's copy of the game can be the image of a disc, so this asks port_disc_look,
   which knows the paths inside one too (port/runtime/disc_files.h). */
int is_folder(const char *path)
{
	struct port_disc_status status;
	return port_disc_look(path, &status) == 0 && status.is_folder;
}

int saves_folder(char *folder, size_t size)
{
	const char *set = port_setting("HALO2_PORT_ROOT");
	char own[PATH_ROOM];
	int i;
	if (set)
		return snprintf(folder, size, "%s", set) < (int)size ? SAVES_NAMED : -1;
	if (port_host_program_folder(own, sizeof(own)) != 0 || snprintf(folder, size, "%s\\drives", own) >= (int)size)
		return -1;
	if (is_folder(folder))
		return SAVES_BESIDE;
	if (port_root_folder(folder, size) != 0)
		return -1;
	for (i = 0; folder[i]; i++)
		if (folder[i] == '/')
			folder[i] = '\\';
	return SAVES_USERS;
}

/* Returns the path of settings.txt in the saves folder the game uses at startup.
   Returns NULL if HALO2_PORT_ROOT has a nonempty value or the path cannot be built.
   Before main, the runtime (settings.c) asks for this path if HALO2_PORT_SETTINGS_FILE
   is missing or empty. It chooses the path itself if this function returns NULL. */
const char *__cdecl port_settings_place(void)
{
	static char path[PATH_ROOM + 32];
	char folder[PATH_ROOM];
	return !port_setting("HALO2_PORT_ROOT") && saves_folder(folder, sizeof(folder)) >= 0 &&
		snprintf(path, sizeof(path), "%s\\settings.txt", folder) < (int)sizeof(path) ? path : NULL;
}

#endif
