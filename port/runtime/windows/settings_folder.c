/* port/runtime/windows/settings_folder.c: The settings window checks for halo2-port.exe and update.cmd beside it.
   This file reads the game's build name and starts the game or the update. See settings_folder.h. */

#ifdef _WIN32

#include "../host_windows.h"
#include "new_process.h"
#include "saves_folder.h"
#include "settings_folder.h"

#define IMPORT __declspec(dllimport)
IMPORT unsigned long __stdcall GetModuleFileNameW(void *module, unsigned short *name, unsigned long size);
IMPORT unsigned __stdcall GetSystemDirectoryW(unsigned short *folder, unsigned size);
IMPORT long __stdcall NtClose(void *handle);

#define GAME "halo2-port.exe"
#define UPDATE "update.cmd"
#define SHELL "\\cmd.exe"
/* the longest path of a file beside this program: GAME and UPDATE are the two names, and GAME is the longer one */
enum { BESIDE_ROOM = PATH_ROOM + sizeof("\\" GAME) };
enum { NAME_ROOM = 1024, CREATE_NEW_CONSOLE = 0x10 };

/* Puts the path of NAME beside this program in PATH. Returns 1 on success, or 0 if it does not fit
   or the folder cannot be told. */
static int beside(const char *name, char *path, size_t size)
{
	char folder[PATH_ROOM];
	return port_host_program_folder(folder, sizeof(folder)) == 0 && snprintf(path, size, "%s\\%s", folder, name) < (int)size;
}

static int is_beside(const char *name)
{
	char path[BESIDE_ROOM];
	const int file = beside(name, path, sizeof(path)) ? open(path, O_RDONLY | O_CLOEXEC) : -1;
	if (file < 0)
		return 0;
	close(file);
	return 1;
}

int port_version_words(char *words, size_t size)
{
	char path[BESIDE_ROOM], name[PORT_BUILD_NAME_SIZE] = "";
	if (beside(GAME, path, sizeof(path)))
		port_build_named(path, name);
	snprintf(words, size, "Version: %s", name);
	return *name != 0;
}

int port_play_there(void)
{
	return is_beside(GAME);
}

int port_update_there(void)
{
	return is_beside(UPDATE);
}

/* Remove the HALO2_PORT_ and PORT_ settings listed in HALO2_PORT_FILE_FIRST, then remove the list.
   The list includes settings from settings.txt (settings.c) and defaults from the launcher (launch_windows.c).
   Otherwise the game could inherit a setting that the player just removed from the file. */
static void forget_file(void)
{
	static const char list[] = "HALO2_PORT_FILE_FIRST", letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_";
	const char *names = getenv(list);
	char *copy = names ? strdup(names) : NULL, *at = copy;
	while (at && *at)
	{
		const size_t length = strspn(at, letters);
		const char behind = at[length];
		at[length] = 0;
		if (strncmp(at, "HALO2_PORT_", 11) == 0 || strncmp(at, "PORT_", 5) == 0)
			unsetenv(at);
		at += length + (behind != 0);
	}
	free(copy);
	unsetenv(list);
}

/* Append the ASCII text in TEXT to the wide string of LENGTH in LINE. Write a final zero.
   The caller supplies room for both the text and the zero. */
static void append(unsigned short *line, size_t length, const char *text)
{
	while (*text)
		line[length++] = (unsigned char)*text++;
	line[length] = 0;
}

/* Start PROGRAM with command line WORDS in FOLDER and in a new text window.
   WORDS must be ASCII and shorter than 200 characters.
   Return 1 if Windows creates the process or 0 if it fails. */
static int start_in_folder(const unsigned short *program, const char *words, const unsigned short *folder)
{
	unsigned short line[200];
	struct port_start_up start;
	struct port_process process;
	append(line, 0, words);
	memset(&start, 0, sizeof(start));
	start.size = sizeof(start);
	if (!CreateProcessW(program, line, NULL, NULL, 0, CREATE_NEW_CONSOLE, NULL, folder, &start, &process))
		return 0;
	NtClose(process.process);
	NtClose(process.thread);
	return 1;
}

/* Puts this program's folder in FOLDER, with the \ at its end. Returns its length or 0 if it cannot be told. */
static size_t own_folder(unsigned short folder[NAME_ROOM])
{
	size_t length = GetModuleFileNameW(NULL, folder, NAME_ROOM);
	if (length >= NAME_ROOM)
		return 0;
	while (length && folder[length - 1] != '\\')
		length--;
	folder[length] = 0;
	return length;
}

int port_play_start(void)
{
	unsigned short folder[NAME_ROOM], program[NAME_ROOM + sizeof(GAME)];
	const size_t length = own_folder(folder);
	if (!length)
		return 0;
	memcpy(program, folder, length * sizeof(*program));
	append(program, length, GAME);
	forget_file();
	return start_in_folder(program, GAME, folder);
}

int port_update_start(void)
{
	unsigned short folder[NAME_ROOM], shell[NAME_ROOM + sizeof(SHELL)];
	const unsigned length = GetSystemDirectoryW(shell, NAME_ROOM);
	if (!length || length >= NAME_ROOM || !own_folder(folder))
		return 0;
	append(shell, length, SHELL);
	/* Under RecompLauncher, update.cmd says that it changes nothing and ends without a pause. Leave time to read that. */
	return start_in_folder(shell, "cmd.exe /d /s /c \"call .\\" UPDATE " & if defined RECOMPLAUNCHER pause\"", folder);
}

#endif
