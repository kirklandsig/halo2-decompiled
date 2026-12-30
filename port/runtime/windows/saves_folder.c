/* port/runtime/windows/saves_folder.c: where the game keeps its saves and settings when a player starts it, for the
   programs beside it (saves_folder.h). */

#ifdef _WIN32

#include "../host_windows.h"
#include "../host_settings.h"
#include "../disc_files.h"
#include "saves_folder.h"

__declspec(dllimport) unsigned long __stdcall GetModuleFileNameW(void *module, unsigned short *name, unsigned long size);
__declspec(dllimport) int __stdcall WideCharToMultiByte(unsigned int code_page, unsigned long flags,
	const unsigned short *from, int from_size, char *to, int to_size, const char *instead, int *lost);
__declspec(dllimport) unsigned int __stdcall GetACP(void);
int port_root_folder(char *folder, size_t size); /* port/runtime/paths.c */

/* (The startup manifest selects UTF-8 on Windows 10 version 1903 and later.) */
int own_folder(char *folder, size_t size)
{
	unsigned short wide[1024];
	unsigned long length = GetModuleFileNameW(NULL, wide, 1024);
	char *end;
	int lost = 0;
	if (!length || length >= 1024 ||
		!WideCharToMultiByte(0, 0, wide, -1, folder, (int)size, NULL, GetACP() == 65001 ? NULL : &lost) || lost)
		return -1;
	for (end = folder + strlen(folder); end > folder && *end != '\\' && *end != '/'; end--)
		;
	*end = 0;
	return 0;
}

/* Asks port_disc_look, which also knows paths inside the image of a disc,
   since the player's copy can be one (port/runtime/disc_files.h). */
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
	if (set && *set)
		return snprintf(folder, size, "%s", set) < (int)size ? SAVES_NAMED : -1;
	if (own_folder(own, sizeof(own)) != 0 || snprintf(folder, size, "%s\\drives", own) >= (int)size)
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

/* The runtime (settings.c) asks for the path of settings.txt before main: the one in the
   saves folder that the game uses when a player starts it. NULL if HALO2_PORT_ROOT is
   set or the path cannot be built: the runtime then chooses the path itself. */
const char *__cdecl port_settings_place(void)
{
	static char path[PATH_ROOM + 32];
	char folder[PATH_ROOM];
	return !port_setting("HALO2_PORT_ROOT") && saves_folder(folder, sizeof(folder)) >= 0 &&
		snprintf(path, sizeof(path), "%s\\settings.txt", folder) < (int)sizeof(path) ? path : NULL;
}

#endif
