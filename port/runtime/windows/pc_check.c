/* port/runtime/windows/pc_check.c: check-pc.exe, the first thing a player
   starts on a Windows PC. It looks at what the port needs from the PC and
   could not be seen under Wine (port/README.md, "What only a Windows PC
   can show"), says in plain words on the screen what passed and what did
   not, and leaves the same words in one short text file, pc-check.txt,
   beside itself, which the player can send. port/runtime/pc_check.py
   builds it and tests it.

       check-pc.exe             with a double click, or
       check-pc.exe C:\copy     with the folder that holds the game's own
                                maps folder (or drag it onto the file)

   What the text file may hold. No user name, computer name, address or
   folder, and nothing out of the game's files: every line is a text of
   this file with numbers in it. Only three kinds of word come from
   outside, a graphics card's name, a drive's kind of file system and the
   file name of a library that sits in the game's memory, and each goes
   through outside_words, which lets plain letters and digits through and
   leaves out a name with a user's or the computer's name, a folder or an
   address in it.

   How it runs. Each part runs in a process of its own: the program starts
   itself again with "--part NAME", and the part writes its results to a
   pipe. So a driver that crashes ends its own part only, and the text
   says so. A part that does not come back in its time ends itself, by a
   thread it started first; nothing is ended from outside. The parts use
   the port's own code where the question is about it: the runtime's
   reservation of the game's memory, made before main as in the game, the
   two views of the graphics memory, the host layer's files, folder lock
   and clocks, the system's sound calls and the network's host part.

   What it does to the PC: a folder "drives" beside the program (or
   HALO2_PORT_ROOT's), where play.cmd has the game's saves, gets some files
   for a moment, and goes again when it was not there before; half a second
   of silence is played; sockets are opened for this PC alone, so no
   firewall asks; a microphone is counted, never opened; the game's files
   are opened, and not one byte of them is read.

   Settings for the test (pc_check.py): HALO2_PORT_SOUND_WINDOWS_LIBRARY and
   HALO2_PORT_GAMEPAD_LIBRARY name other libraries, as for the game;
   PORT_PC_CHECK_GRAPHICS names another graphics loader;
   PORT_PC_CHECK_NETWORK is "none" (no network) or "refused" (no socket);
   PORT_PC_CHECK_SECONDS sets every part's time. A text file made with one
   of them says so. With PORT_PC_CHECK_STAND_IN defined this source is the
   test's graphics loader instead (at the end). */

#include "../host_windows.h"

#include "../../graphics/vulkan_api.h"

#ifndef PORT_PC_CHECK_STAND_IN

#include "../host_memory.h"
#include "../host_wave.h"
#include "../../online/online_host.h"
#include "../../online/online_host_system.h"

#define PORT_IMPORT __declspec(dllimport)

typedef unsigned short port_wide;

/* ---- the system's calls (kernel32.dll, ntdll.dll; none is a name the game
   uses, host_windows.h) ---- */

struct port_start_up
{
	unsigned long size;
	port_wide *reserved, *desktop, *title;
	unsigned long x, y, width, height, columns, rows, colours, flags;
	unsigned short show, more_size;
	void *more, *input, *output, *errors;
};

struct port_process
{
	void *process, *thread;
	unsigned long process_id, thread_id;
};

struct port_place
{
	void *base, *allocation;
	unsigned long first_protection;
	size_t size;
	unsigned long state, protection, kind;
};

struct port_version
{
	unsigned long size, major, minor, build, platform;
	port_wide words[128];
};

PORT_IMPORT int __stdcall CreateProcessW(const port_wide *program, port_wide *line, void *process_rules,
	void *thread_rules, int inherit, unsigned long flags, void *environment, const port_wide *folder,
	struct port_start_up *start, struct port_process *process);
PORT_IMPORT int __stdcall SetHandleInformation(void *handle, unsigned long mask, unsigned long flags);
PORT_IMPORT int __stdcall GetExitCodeProcess(void *process, unsigned long *status);
PORT_IMPORT int __stdcall PeekNamedPipe(void *pipe, void *data, unsigned long size, unsigned long *got,
	unsigned long *there, unsigned long *left);
PORT_IMPORT unsigned long __stdcall GetModuleFileNameW(void *module, port_wide *name, unsigned long size);
PORT_IMPORT int __stdcall WideCharToMultiByte(unsigned int letters, unsigned long flags, const port_wide *from,
	int from_size, char *to, int to_size, const char *instead, int *lost);
PORT_IMPORT int __stdcall TerminateProcess(void *process, unsigned int status);
PORT_IMPORT void *__stdcall GetCurrentProcess(void);
PORT_IMPORT size_t __stdcall VirtualQueryEx(void *process, const void *address, struct port_place *place, size_t size);
PORT_IMPORT unsigned long __stdcall K32GetMappedFileNameW(void *process, void *address, port_wide *name,
	unsigned long size);
PORT_IMPORT int __stdcall GetVolumePathNameW(const port_wide *path, port_wide *volume, unsigned long size);
PORT_IMPORT int __stdcall GetVolumeInformationW(const port_wide *volume, port_wide *label, unsigned long label_size,
	unsigned long *serial, unsigned long *longest, unsigned long *flags, port_wide *kind, unsigned long kind_size);
PORT_IMPORT unsigned int __stdcall GetDriveTypeW(const port_wide *volume);
PORT_IMPORT unsigned long __stdcall GetFileAttributesW(const port_wide *path);
PORT_IMPORT unsigned long __stdcall GetEnvironmentVariableW(const port_wide *name, port_wide *value, unsigned long size);
PORT_IMPORT unsigned long __stdcall GetLongPathNameW(const port_wide *path, port_wide *whole, unsigned long size);
PORT_IMPORT unsigned int __stdcall GetACP(void);
PORT_IMPORT int __stdcall IsWow64Process(void *process, int *answer);
PORT_IMPORT int __stdcall GetComputerNameW(port_wide *name, unsigned long *size);
PORT_IMPORT unsigned long __stdcall GetConsoleProcessList(unsigned long *list, unsigned long size);
PORT_IMPORT int __stdcall IsProcessorFeaturePresent(unsigned long feature);
PORT_IMPORT long __stdcall NtClose(void *handle);

int __cdecl _pipe(int *ends, unsigned int size, int mode);
intptr_t __cdecl _get_osfhandle(int file);
int __cdecl _putenv(const char *setting);
struct port_file_times
{
	int64_t read, written;
};
int __cdecl _futime64(int file, struct port_file_times *times);

#define START_USES_HANDLES 0x100
#define HANDLE_INHERITED 1
#define STILL_RUNNING 259
#define NOT_THERE 0xffffffffu

/* ---- results ---- */

/* how a part ended when it was not by itself */
#define STATUS_TOO_LONG 75
#define STATUS_LET_GO 76

#define PASSED 'P'
#define FAILED 'F'
#define TO_KNOW 'N'
#define NOT_CHECKED 'S'

/* a result's line starts with this, so a library that prints does not make
   one */
#define RESULT_MARK "pc-check:"

/* a part's result, on its pipe */
static void result(char kind, const char *format, ...) __attribute__((format(printf, 2, 3)));
int __cdecl _vsnprintf(char *buffer, size_t size, const char *format, va_list values);

static void result(char kind, const char *format, ...)
{
	char line[640];
	int length = snprintf(line, sizeof(line), RESULT_MARK "%c ", kind), more;
	va_list values;
	va_start(values, format);
	more = _vsnprintf(line + length, sizeof(line) - 2 - (size_t)length, format, values);
	va_end(values);
	if (more < 0 || more > (int)sizeof(line) - 2 - length)
		more = (int)sizeof(line) - 2 - length;
	line[length + more] = '\n';
	_write(1, line, (unsigned int)(length + more + 1));
}

static long milliseconds_since(const struct timespec *start)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long)((now.tv_sec - start->tv_sec) * 1000 + (now.tv_nsec - start->tv_nsec) / 1000000);
}

static void pause_ms(long milliseconds)
{
	struct timespec wait;
	wait.tv_sec = milliseconds / 1000;
	wait.tv_nsec = milliseconds % 1000 * 1000000;
	nanosleep(&wait, NULL);
}

/* ---- names from outside ---- */

/* wide text's plain letters; another letter becomes 0x7f, which
   outside_words turns into a space */
static void narrow(char *to, size_t size, const port_wide *from)
{
	size_t i;
	for (i = 0; from[i] && i + 1 < size; i++)
		to[i] = from[i] < 0x7f ? (char)from[i] : 0x7f;
	to[i] = 0;
}

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

/* whether text holds a name, large and small letters alike */
static int holds(const char *text, const char *name)
{
	size_t length = strlen(name), i;
	if (!length)
		return 0;
	for (; *text; text++)
	{
		for (i = 0; i < length && text[i] && lower(text[i]) == lower(name[i]); i++)
			;
		if (i == length)
			return 1;
	}
	return 0;
}

/* four numbers with dots between them */
static int holds_address(const char *text)
{
	for (; *text; text++)
	{
		const char *at = text;
		int numbers = 0;
		while (*at >= '0' && *at <= '9')
		{
			while (*at >= '0' && *at <= '9')
				at++;
			if (++numbers == 4)
				return 1;
			if (*at++ != '.')
				break;
		}
	}
	return 0;
}

/* a name from outside as the text file may hold it: plain letters, digits
   and a few signs, 60 at most; or the words for one left out, when a
   user's or the computer's name, a folder or an address is in it */
static const char *outside_words(char *to, size_t size, const char *from)
{
	static const char *const settings[] = {"USERNAME", "COMPUTERNAME", "USERDOMAIN"};
	const char *profile = getenv("USERPROFILE"), *last;
	port_wide wide[64];
	unsigned long length = 64;
	char computer[64];
	size_t i, out = 0;
	int bad = strchr(from, '\\') || strchr(from, '/') || strchr(from, ':') || strchr(from, '@') || holds_address(from);
	for (i = 0; i < sizeof(settings) / sizeof(settings[0]); i++)
		if (getenv(settings[i]) && holds(from, getenv(settings[i])))
			bad = 1;
	if (GetComputerNameW(wide, &length))
	{
		narrow(computer, sizeof(computer), wide);
		bad |= holds(from, computer);
	}
	if (profile)
	{
		for (last = profile; *profile; profile++)
			if ((*profile == '\\' || *profile == '/') && profile[1])
				last = profile + 1;
		bad |= holds(from, last);
	}
	if (bad)
	{
		snprintf(to, size, "(its name is left out)");
		return to;
	}
	for (; *from && out + 1 < size && out < 60; from++)
	{
		char c = *from;
		int plain = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || strchr("()+-_.,", c);
		if (!plain)
			c = ' ';
		if (c == ' ' && (!out || to[out - 1] == ' '))
			continue;
		to[out++] = c;
	}
	while (out && to[out - 1] == ' ')
		out--;
	to[out] = 0;
	if (!out)
		snprintf(to, size, "(no name)");
	return to;
}

/* ---- folders ---- */

#define PATH_ROOM 1200

/* the folder this program is in, in the process's own letters (UTF-8 with
   the start-up's manifest on Windows 10 version 1903 and later); 0, or -1
   when they lack one of its letters, as for the game */
static int own_folder(char *folder, size_t size)
{
	port_wide wide[1024];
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

static port_wide small_letter(port_wide letter)
{
	return letter == '/' ? '\\' : letter >= 'A' && letter <= 'Z' ? (port_wide)(letter + 32) : letter;
}

/* whether this program is somewhere inside the folder a variable of the
   environment names. Both names are made whole first: the system may give
   either with a short form of a long folder's name in it */
static int inside_folder_of(const port_wide *variable)
{
	port_wide given[1024], outer[1024], program[1024];
	unsigned long length = GetEnvironmentVariableW(variable, given, 1024), i;
	if (!length || length >= 1024)
		return 0;
	length = GetLongPathNameW(given, outer, 1024);
	if (!length || length >= 1024)
		return 0;
	i = GetModuleFileNameW(NULL, given, 1024);
	if (!i || i >= 1024)
		return 0;
	i = GetLongPathNameW(given, program, 1024);
	if (!i || i >= 1024)
		return 0;
	while (length && small_letter(outer[length - 1]) == '\\')
		length--;
	for (i = 0; i < length; i++)
		if (small_letter(outer[i]) != small_letter(program[i]))
			return 0;
	return length && small_letter(program[length]) == '\\';
}

/* where play.cmd has the game's drives: HALO2_PORT_ROOT, else the folder
   drives beside the program */
static int drives_folder(char *folder, size_t size)
{
	const char *set = getenv("HALO2_PORT_ROOT");
	char own[PATH_ROOM];
	if (set && *set)
		return snprintf(folder, size, "%s", set) < (int)size ? 0 : -1;
	if (own_folder(own, sizeof(own)) != 0)
		return -1;
	return snprintf(folder, size, "%s\\drives", own) < (int)size ? 0 : -1;
}

static int is_folder(const char *path)
{
	struct stat status;
	return stat(path, &status) == 0 && S_ISDIR(status.st_mode);
}

static int is_file(const char *path)
{
	struct stat status;
	return stat(path, &status) == 0 && S_ISREG(status.st_mode);
}

static unsigned long attributes(const char *path)
{
	port_wide wide[PORT_HOST_WIDE_SIZE];
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return NOT_THERE;
	return GetFileAttributesW(wide);
}

/* a file whose bytes are on the net until they are read (a synced
   folder's): the system's marks for recalled at the open, recalled at the
   read, and off line */
static int on_the_net(unsigned long marks) { return marks != NOT_THERE && (marks & 0x441000) != 0; }

/* ---- the parts ---- */

static void part_system(void)
{
	void *ntdll = dlopen("ntdll.dll", RTLD_NOW);
	long (__stdcall *version_of)(struct port_version *) = NULL;
	struct port_version version;
	int sixty_four = 0;
	memset(&version, 0, sizeof(version));
	version.size = sizeof(version);
	if (ntdll)
		*(void **)&version_of = dlsym(ntdll, "RtlGetVersion");
	if (version_of)
		version_of(&version);
	if (ntdll && dlsym(ntdll, "wine_get_version"))
		result(TO_KNOW, "This is Wine, not Windows: what follows says nothing of a real Windows PC.");
	IsWow64Process(GetCurrentProcess(), &sixty_four);
	if (sixty_four)
		result(PASSED, "A 64-bit Windows, version %lu.%lu, build %lu.", version.major, version.minor, version.build);
	else
		result(FAILED, "A 32-bit Windows, version %lu.%lu, build %lu. The game needs a 64-bit one: only that gives a "
			"32-bit program the addresses the game's memory is at.", version.major, version.minor, version.build);
	if (version.major < 10)
		result(TO_KNOW, "The port is written for Windows 10 and 11, and this one is older.");
	if (GetACP() == 65001)
		result(PASSED, "Folders with letters of any language in their names can be used.");
	else
		result(TO_KNOW, "Only folders with the letters of this Windows's own language can be used (Windows 10 version "
			"1903 and later take them all): keep the game in a folder with plain letters.");
	if (IsProcessorFeaturePresent(10))
		result(PASSED, "The processor has what the game asks of it (%ld processors, %lu MB of memory free).",
			sysconf(_SC_NPROCESSORS_ONLN), (unsigned long)(port_host_free_memory() >> 20));
	else
		result(FAILED, "The processor lacks the SSE2 instructions, without which the game cannot run.");
}

/* what sits at an address, for a range that is not the game's */
static void say_who(uintptr_t address, const char *what)
{
	struct port_place place;
	port_wide wide[600];
	char name[600], plain[80], *last = name, *at;
	memset(&place, 0, sizeof(place));
	VirtualQueryEx(GetCurrentProcess(), (const void *)address, &place, sizeof(place));
	if (place.kind != 0x20000 && K32GetMappedFileNameW(GetCurrentProcess(), (void *)address, wide, 600))
	{
		wide[599] = 0;
		narrow(name, sizeof(name), wide);
		for (at = name; *at; at++)
			if (*at == '\\')
				last = at + 1;
		result(FAILED, "%s could not be had: a library sits there, %s. It may belong to a program that puts itself into "
			"others (an overlay, a screen recorder, a virus scanner): end that program and try again.", what,
			outside_words(plain, sizeof(plain), last));
	}
	else
		result(FAILED, "%s could not be had: something else of this process sits there (kind %lx).", what, place.kind);
}

/* the game's own memory, reserved before main by the runtime as in the
   game, then the graphics memory's two views, where the graphics device
   puts them; says what is wrong and gives 1, or 0 */
static int look_at_memory(void)
{
	/* the runtime reserves the range in two pieces, the second from the last
	   64 KB boundary in it (memory.c) */
	const uintptr_t start = 0x80061000u, end = 0x83145000u, tail = 0x83140000u;
	const size_t length = 0x4000000u - 0x3145000u;
	struct port_place place;
	uintptr_t at;
	int twin;
	if (port_host_highest_address() < end)
	{
		result(FAILED, "The game's fixed memory lies past the highest address this Windows gives a program. It needs a "
			"64-bit Windows.");
		return 1;
	}
	for (at = start; at < end; at = (uintptr_t)place.base + place.size)
	{
		if (!VirtualQueryEx(GetCurrentProcess(), (const void *)at, &place, sizeof(place)) || !place.size)
			break;
		if (place.state != PORT_HOST_MEM_RESERVE || (uintptr_t)place.allocation != (at < tail ? start & ~0xffffu : tail))
		{
			if (place.state == 0x10000)
				result(FAILED, "The game's fixed memory could not be had, though nothing sits there now.");
			else
				say_who(at, "The game's fixed memory");
			return 1;
		}
	}
	twin = port_host_map_twin((void *)0x83145000u, (void *)0xf3145000u, length);
	if (twin != 0)
	{
		if (twin != PORT_HOST_TWIN_TAKEN)
			result(FAILED, "The graphics memory could not be made (error %d): the PC may be out of memory.", errno);
		else
		{
			for (at = 0xf3140000u; at < 0xf4000000u; at = (uintptr_t)place.base + place.size)
				if (!VirtualQueryEx(GetCurrentProcess(), (const void *)at, &place, sizeof(place)) || !place.size ||
					place.state != 0x10000)
					break;
			say_who(at < 0xf4000000u ? at : 0x83145000u, "The graphics memory's fixed place");
		}
		return 1;
	}
	*(volatile unsigned long *)0x83145000u = 0x68616c6fu;
	if (*(volatile unsigned long *)0xf3145000u != 0x68616c6fu)
	{
		result(FAILED, "The graphics memory's two views do not show the same bytes.");
		return 1;
	}
	return 0;
}

static void part_memory(void) { exit(look_at_memory()); }

/* a program's file from the net carries the system's mark, a second stream
   of the file with this name */
static int marked_as_downloaded(const char *path)
{
	char stream[PATH_ROOM + 32];
	port_wide wide[PORT_HOST_WIDE_SIZE];
	snprintf(stream, sizeof(stream), "%s:Zone.Identifier", path);
	if (port_host_wide_name(stream, wide, PORT_HOST_WIDE_SIZE) != 0)
		return 0;
	return GetFileAttributesW(wide) != NOT_THERE;
}

static void part_program(void)
{
	char own[PATH_ROOM], path[PATH_ROOM + 300], image[PATH_ROOM + 300] = "";
	DIR *folder;
	struct dirent *entry;
	int file;
	unsigned char start[2] = {0, 0};
	if (inside_folder_of(L"TEMP"))
	{
		/* a program opened inside a ZIP file runs from there, alone */
		result(FAILED, "This program runs from Windows's temporary folder, as one opened inside a ZIP file does. Unpack the "
			"whole ZIP file into a folder of your own first, and start check-pc.exe there.");
		return;
	}
	if (own_folder(own, sizeof(own)) != 0 || !(folder = opendir(own)))
	{
		result(FAILED, "This program's own folder cannot be listed (error %d).", errno);
		return;
	}
	while ((entry = readdir(folder)) != NULL)
	{
		size_t length = strlen(entry->d_name);
		if (length < 240 && length > 10 && strncmp(entry->d_name, "image-", 6) == 0 &&
			strcasecmp(entry->d_name + length - 4, ".exe") == 0)
			snprintf(image, sizeof(image), "%s\\%s", own, entry->d_name);
	}
	closedir(folder);
	snprintf(path, sizeof(path), "%s\\play.cmd", own);
	if (!*image && !is_file(path))
	{
		result(NOT_CHECKED, "The game's program is not beside this one, so nothing was said of it. Put this file into the "
			"game's folder, beside play.cmd.");
		return;
	}
	if (!*image)
	{
		result(FAILED, "play.cmd is here and the game's program is not: a virus scanner may have taken it away. Look at the "
			"scanner's list, and allow the file.");
		return;
	}
	file = open(image, O_RDONLY);
	if (file < 0 || read(file, start, 2) != 2 || start[0] != 'M' || start[1] != 'Z')
		result(FAILED, "The game's program cannot be opened (error %d): a virus scanner may hold it back, or its copy is cut "
			"short.", file < 0 ? errno : 0);
	else if (marked_as_downloaded(image))
		result(TO_KNOW, "Windows has marked the game's program as downloaded, and may ask before its first start: choose "
			"\"More info\", then \"Run anyway\".");
	else
		result(PASSED, "The game's program is here and can be opened.");
	if (file >= 0)
		close(file);
}

/* whether one of a folder's own folders holds a maps folder: the player
   gave the folder around the right one */
static int maps_one_further_in(const char *folder)
{
	char path[PATH_ROOM + 800];
	struct dirent *entry;
	DIR *list = opendir(folder);
	int found = 0, looked = 0;
	while (list && !found && looked++ < 2000 && (entry = readdir(list)) != NULL)
	{
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		snprintf(path, sizeof(path), "%s\\%s\\maps", folder, entry->d_name);
		found = is_folder(path);
	}
	if (list)
		closedir(list);
	return found;
}

static void part_data(void)
{
	const char *set = getenv("HALO2_PORT_DRIVE_D");
	char own[PATH_ROOM], folder[PATH_ROOM], path[PATH_ROOM + 800];
	DIR *maps;
	struct dirent *entry;
	unsigned long away = 0, shut = 0, files = 0, map_files = 0, empty = 0;
	size_t length;
	if (set && *set)
	{
		if (snprintf(folder, sizeof(folder), "%s", set) >= (int)sizeof(folder))
		{
			result(FAILED, "The name of the folder with the game's files is too long.");
			return;
		}
	}
	else
	{
		snprintf(folder, sizeof(folder), "%s", own_folder(own, sizeof(own)) == 0 ? own : ".");
		snprintf(path, sizeof(path), "%s\\maps", folder);
		if (!is_folder(path))
		{
			result(NOT_CHECKED, "No folder with the game's files was given. Drag the folder that holds the game's own maps "
				"folder onto this program to have it looked at.");
			return;
		}
	}
	length = strlen(folder);
	while (length > 3 && (folder[length - 1] == '\\' || folder[length - 1] == '/'))
		folder[--length] = 0;
	if (!is_folder(folder))
	{
		result(FAILED, is_file(folder) ? "What was given as the folder with the game's files is a file. Give the folder that "
			"holds the maps folder; a disc image has to be unpacked into a folder first." : "The folder given for the game's files is not there, or may not be opened.");
		return;
	}
	snprintf(path, sizeof(path), "%s\\maps", folder);
	maps = opendir(path);
	if (!maps)
	{
		result(FAILED, is_folder(path) ? "The maps folder may not be opened by this user." : maps_one_further_in(folder) ?
			"The folder given for the game's files holds no maps folder, but a folder in it does. Give that one." :
			"The folder given for the game's files holds no maps folder. Give the folder that holds it, not the maps folder "
			"itself.");
		return;
	}
	while ((entry = readdir(maps)) != NULL)
	{
		int file;
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		snprintf(path, sizeof(path), "%s\\maps\\%s", folder, entry->d_name);
		if (!is_file(path))
			continue;
		files++;
		length = strlen(entry->d_name);
		if (length > 4 && strcasecmp(entry->d_name + length - 4, ".map") == 0)
		{
			struct stat status;
			map_files++;
			empty += stat(path, &status) == 0 && status.st_size == 0;
		}
		if (on_the_net(attributes(path)))
		{
			away++;
			continue;
		}
		file = open(path, O_RDONLY);
		if (file < 0)
			shut++;
		else
			close(file);
	}
	closedir(maps);
	if (!files)
		result(FAILED, "The maps folder is empty.");
	else if (!map_files)
		result(FAILED, "The maps folder holds files, but no map file. Copy the game's own maps folder again, whole.");
	else if (empty)
		result(FAILED, "%lu of the map files are empty: a copy may have stopped half way. Copy the maps folder again, whole.",
			empty);
	else if (shut)
		result(FAILED, "%lu of the files in the maps folder may not be opened by this user, or another program holds them.",
			shut);
	else
		result(PASSED, "The game's folder and its maps folder are there%s.", away ? "" : ", and every file can be opened");
	if (away)
		result(FAILED, "%lu of the files in the maps folder are on the net until they are opened (a synced folder): the game "
			"would stand still while each is fetched. Copy the game's folder to a place that is not synced.", away);
	snprintf(path, sizeof(path), "%s\\maps\\fonts", folder);
	if (files && !is_folder(path))
		result(FAILED, "The fonts folder is missing from the maps folder: the game would show no text. Copy the maps folder again, "
			"whole.");
	snprintf(path, sizeof(path), "%s\\default.xbe", folder);
	if (is_file(path))
		result(PASSED, "Your copy of the game's executable is beside the maps folder, for the first level.");
	else if (!getenv("HALO2_PORT_XBE"))
		result(TO_KNOW, "Your copy of the game's executable (default.xbe) is not beside the maps folder. The menus work without "
			"it; the game stops as the first level begins. The game's files must be the console's, not another edition's.");
}

/* the letters of three languages and a space, in UTF-8 */
#define LETTERS "pc-check \xc3\xa9 \xd0\x98\xd0\xb3\xd1\x80\xd1\x8b \xe6\x97\xa5\xe6\x9c\xac"
#define PLAIN_LETTERS "pc-check plain"

static int put_file(const char *path, const char *text)
{
	int file = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666), good;
	if (file < 0)
		return -1;
	good = write(file, text, strlen(text)) == (ssize_t)strlen(text);
	return close(file) == 0 && good ? 0 : -1;
}

/* the names in a folder that start as the host layer's own second names do */
static int second_names(const char *folder)
{
	DIR *list = opendir(folder);
	struct dirent *entry;
	int count = 0;
	while (list && (entry = readdir(list)) != NULL)
		count += strncmp(entry->d_name, "port~", 5) == 0;
	if (list)
		closedir(list);
	return count;
}

static void look_at_files(const char *folder)
{
	char one[PATH_ROOM + 40], two[PATH_ROOM + 40], back[16];
	struct timespec start;
	long slowest = 0, took;
	int held, i, failed = 0;
	snprintf(one, sizeof(one), "%s\\one.bin", folder);
	snprintf(two, sizeof(two), "%s\\two.bin", folder);
	/* a file replaced while it is open, as the game's saves are, and one
	   deleted while it is open */
	memset(back, 0, sizeof(back));
	if (put_file(one, "first") || put_file(two, "second"))
	{
		result(FAILED, "A file could not be written there (error %d).", errno);
		return;
	}
	held = open(one, O_RDONLY);
	if (held < 0 || rename(two, one) != 0 || read(held, back, 5) != 5 || memcmp(back, "first", 5))
		result(FAILED, "A file could not be replaced while it is open (error %d).", errno);
	else
		result(PASSED, "A file can be replaced while it is open.");
	if (held >= 0)
		close(held);
	held = open(one, O_RDONLY);
	if (held < 0 || unlink(one) != 0 || is_file(one))
		result(FAILED, "A file could not be deleted while it is open (error %d).", errno);
	if (held >= 0)
		close(held);
	if (second_names(folder))
		result(FAILED, "The files' second names (port~...) stayed behind.");
	/* many small files: a virus scanner looks at each */
	for (i = 0; i < 200; i++)
	{
		clock_gettime(CLOCK_MONOTONIC, &start);
		if (put_file(two, "a small file") || rename(two, one) != 0 || (i % 2 && unlink(one) != 0))
			failed++;
		took = milliseconds_since(&start);
		if (took > slowest)
			slowest = took;
	}
	if (failed)
		result(FAILED, "%d of 200 small files could not be written, renamed or deleted (the last error %d): another program, "
			"such as a virus scanner, holds them. Allow the game's folder in the scanner.", failed, errno);
	else if (slowest > 250)
		result(TO_KNOW, "200 small files were written, but one took %ld ms: a virus scanner may be looking at each. If the game "
			"stands still when it saves, allow its folder in the scanner.", slowest);
	else
		result(PASSED, "200 small files were written, renamed and deleted, none in more than %ld ms.", slowest);
	unlink(one);
	unlink(two);
}

static void look_at_drive(const char *folder)
{
	port_wide path[PORT_HOST_WIDE_SIZE], volume[300], kind[64];
	char plain[80], word[80], file_name[PATH_ROOM + 40];
	struct statvfs room;
	struct port_file_times times = {1700000001, 1700000001}; /* an odd second */
	struct stat status;
	unsigned int drive;
	int file, coarse = 0;
	kind[0] = 0;
	if (port_host_wide_name(folder, path, PORT_HOST_WIDE_SIZE) != 0 || !GetVolumePathNameW(path, volume, 300))
	{
		result(TO_KNOW, "The kind of drive could not be told.");
		return;
	}
	GetVolumeInformationW(volume, NULL, 0, NULL, NULL, NULL, kind, 64);
	narrow(word, sizeof(word), kind);
	drive = GetDriveTypeW(volume);
	snprintf(file_name, sizeof(file_name), "%s\\time.bin", folder);
	if (put_file(file_name, "x") == 0 && (file = open(file_name, O_RDWR)) >= 0)
	{
		if (_futime64(file, &times) == 0 && fstat(file, &status) == 0)
			coarse = status.st_mtim.tv_sec != 1700000001;
		close(file);
	}
	unlink(file_name);
	result(TO_KNOW, "The folder is on %s with the file system %s; its files' times are kept to %s.",
		drive == 2 ? "a drive that can be taken out" : drive == 4 ? "a drive on the network" :
		drive == 3 ? "a fixed drive" : "a drive", outside_words(plain, sizeof(plain), word),
		coarse ? "two seconds" : "a second or better");
	if (statvfs(folder, &room) == 0)
	{
		unsigned long free_mb = (unsigned long)(room.f_bavail >> 20);
		if (room.f_bavail >> 20 > 0xffffffffu)
			free_mb = 0xffffffffu;
		if (free_mb < 1600)
			result(FAILED, "Only %lu MB are free there. The game keeps up to about 1,500 MB of copies.", free_mb);
		else
			result(PASSED, "There is room for the game's copies and saves (about 1,500 MB; %lu GB are free).", free_mb >> 10);
	}
}

static void part_drives(void)
{
	char root[PATH_ROOM], folder[PATH_ROOM + 40];
	const char *letters = GetACP() == 65001 ? LETTERS : PLAIN_LETTERS;
	DIR *list;
	struct dirent *entry;
	int was_there, seen = 0;
	if (drives_folder(root, sizeof(root)) != 0)
	{
		result(FAILED, "This folder's name is too long, or has letters this Windows does not give the game. Put the game's folder "
			"nearer to the top of the drive, in a folder with plain letters.");
		return;
	}
	if (!(getenv("HALO2_PORT_ROOT") && *getenv("HALO2_PORT_ROOT")) && (inside_folder_of(L"OneDrive") ||
		inside_folder_of(L"OneDriveConsumer") || inside_folder_of(L"OneDriveCommercial")))
		result(TO_KNOW, "This folder is in a synced one (OneDrive). The game writes up to 1.5 GB into \"drives\" beside play.cmd, "
			"which would all be sent to the net, and it cannot write a file while the sync holds it. Better copy the game's "
			"folder to a place that is not synced.");
	was_there = is_folder(root);
	if (!was_there && mkdir(root, 0777) != 0)
	{
		if (errno == EACCES || errno == EPERM || errno == EROFS)
			result(FAILED, "Windows does not let a program write here (as under Program Files), so the game could keep no saves. "
				"Copy the game's folder to a place of your own, such as Documents.");
		else
			result(FAILED, "The folder for saves and settings could not be made (error %d).", errno);
		return;
	}
	snprintf(folder, sizeof(folder), "%s\\%s", root, letters);
	if (!is_folder(folder) && mkdir(folder, 0777) != 0)
	{
		result(FAILED, errno == EACCES || errno == EPERM || errno == EROFS ?
			"Windows does not let a program write into the folder for saves and settings. Copy the game's folder to a place of "
			"your own, such as Documents. (Error %d.)" : "A folder could not be made there (error %d).", errno);
	}
	else
	{
		list = opendir(root);
		while (list && (entry = readdir(list)) != NULL)
			seen |= strcmp(entry->d_name, letters) == 0;
		if (list)
			closedir(list);
		if (!seen)
			result(FAILED, "A folder with letters of other languages in its name did not come back as it was made. Keep the game in "
				"a folder with plain letters.");
		else if (letters[9] != 'p')
			result(PASSED, "The folder for saves and settings can be written to, and one with a space and letters of other "
				"languages in its name works.");
		else
			result(PASSED, "The folder for saves and settings can be written to.");
		look_at_files(folder);
		look_at_drive(folder);
		if (rmdir(folder) != 0)
			result(TO_KNOW, "The check's own folder in \"drives\", its name beginning with pc-check, could not be taken away "
				"(error %d): delete it by hand.", errno);
	}
	if (!was_there)
		rmdir(root);
}

/* ---- the lock on the saves, between two processes ---- */

static int run_part(const char *name, char *text, size_t size, unsigned long *status, int seconds);

static int lock_folder(char *folder, size_t size)
{
	char root[PATH_ROOM];
	if (drives_folder(root, sizeof(root)) != 0)
		return -1;
	return snprintf(folder, size, "%s\\pc-check lock", root) < (int)size ? 0 : -1;
}

/* the first copy: takes the lock, says so, and is gone half a second later
   without letting go, as a copy ended from the task list is */
static void part_lock_holder(void)
{
	char folder[PATH_ROOM];
	intptr_t lock;
	if (lock_folder(folder, sizeof(folder)) != 0 || port_host_folder_lock(folder, &lock) != 1)
		exit(1);
	_write(1, "held\n", 5);
	pause_ms(500);
	TerminateProcess(GetCurrentProcess(), STATUS_LET_GO);
}

struct holder
{
	char text[64];
	unsigned long status;
	int answer;
};

static void *run_holder(void *argument)
{
	struct holder *holder = argument;
	holder->answer = run_part("lock-holder", holder->text, sizeof(holder->text), &holder->status, 10);
	return NULL;
}

static void part_lock(void)
{
	char root[PATH_ROOM], folder[PATH_ROOM];
	struct holder holder;
	struct timespec start;
	pthread_t thread;
	intptr_t lock = -1;
	int was_there, answer = 0, refused = 0;
	long waited = 0;
	memset(&holder, 0, sizeof(holder));
	if (drives_folder(root, sizeof(root)) != 0 || lock_folder(folder, sizeof(folder)) != 0)
		return;
	was_there = is_folder(root);
	if ((!was_there && mkdir(root, 0777) != 0) || (!is_folder(folder) && mkdir(folder, 0777) != 0))
	{
		result(NOT_CHECKED, "Two copies on one folder were not tried: the folder could not be made.");
		if (!was_there)
			rmdir(root);
		return;
	}
	if (pthread_create(&thread, NULL, run_holder, &holder) != 0)
		return;
	clock_gettime(CLOCK_MONOTONIC, &start);
	/* until the other process has it; then until it is gone */
	while (milliseconds_since(&start) < 10000 && !strstr(holder.text, "held"))
		pause_ms(5);
	clock_gettime(CLOCK_MONOTONIC, &start);
	while (milliseconds_since(&start) < 5000 && (answer = port_host_folder_lock(folder, &lock)) == 0)
	{
		refused = 1;
		pause_ms(1);
	}
	waited = milliseconds_since(&start);
	if (answer == 1)
		port_host_folder_unlock(lock);
	pthread_join(thread, NULL);
	if (!strstr(holder.text, "held"))
		result(FAILED, "The folder for the saves could not be locked (error %d), so two copies on it could make a save twice.",
			errno);
	else if (!refused)
		result(FAILED, "Two copies held the saves at once.");
	else if (answer != 1)
		result(FAILED, "A copy that ended while it saved kept the saves locked for more than 5 s.");
	else if (second_names(folder))
		result(FAILED, "The lock's file (port~saves.lock) stayed behind.");
	else
		result(PASSED, "Two copies on one folder take turns, and one that is ended while it saves lets the other go on (after %ld "
			"ms).", waited > 500 ? waited - 500 : 0);
	rmdir(folder);
	if (!was_there)
		rmdir(root);
}

static void part_clock(void)
{
	struct timespec start;
	long took, worst = 0, one;
	int i;
	struct timespec from;
	clock_gettime(CLOCK_MONOTONIC, &start);
	for (i = 0; i < 200; i++)
	{
		clock_gettime(CLOCK_MONOTONIC, &from);
		pause_ms(1);
		one = milliseconds_since(&from);
		if (one > worst)
			worst = one;
	}
	took = milliseconds_since(&start);
	if (took <= 600)
		result(PASSED, "Short waits are short: 200 waits of a millisecond took %ld ms, the longest %ld ms.", took, worst);
	else
		result(FAILED, "200 waits of a millisecond took %ld ms (up to 600 is right), the longest %ld ms: the game would run "
			"unevenly. End programs that keep the PC busy, take a notebook off its battery saver, and try again.", took, worst);
}

static const char *card_kind(unsigned long type)
{
	switch (type)
	{
	case 1: return "a graphics card in the processor's package";
	case 2: return "a graphics card";
	case 3: return "a virtual machine's graphics card";
	case 4: return "a software driver (the processor draws)";
	default: return "a device of another kind";
	}
}

static void part_graphics(void)
{
	const char *set = getenv("PORT_PC_CHECK_GRAPHICS");
	void *library = dlopen(set && *set ? set : "vulkan-1.dll", RTLD_NOW);
	VkResult (PORT_VKAPI *create)(const VkInstanceCreateInfo *, const void *, VkInstance *);
	VkResult (PORT_VKAPI *list)(VkInstance, uint32_t *, VkPhysicalDevice *);
	void (PORT_VKAPI *properties_of)(VkPhysicalDevice, port_vk_physical_device_properties *);
	static port_vk_physical_device_properties properties;
	VkPhysicalDevice devices[8];
	VkApplicationInfo application;
	VkInstanceCreateInfo info;
	VkInstance instance = NULL;
	uint32_t count = 8, i;
	int cards = 0;
	char plain[80];
	if (!library)
	{
		result(FAILED, "This PC has no Vulkan loader for 32-bit programs, so no graphics card can draw the game: the processor "
			"will, many times slower. The card's current driver, from the card's maker, brings it.");
		return;
	}
	*(void **)&create = dlsym(library, "vkCreateInstance");
	*(void **)&list = dlsym(library, "vkEnumeratePhysicalDevices");
	*(void **)&properties_of = dlsym(library, "vkGetPhysicalDeviceProperties");
	if (!create || !list || !properties_of)
	{
		result(FAILED, "The Vulkan loader lacks a call the game needs. Install the card's current driver, from the card's maker.");
		return;
	}
	memset(&application, 0, sizeof(application));
	application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	application.pApplicationName = "halo2-port";
	application.apiVersion = VK_API_VERSION_1_0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	info.pApplicationInfo = &application;
	if (create(&info, NULL, &instance) != VK_SUCCESS || list(instance, &count, devices) < 0 || !count)
	{
		result(FAILED, "Vulkan is here, but no driver a 32-bit program can use, so the processor will draw the game, many times "
			"slower. Install the card's current driver, from the card's maker.");
		return;
	}
	for (i = 0; i < count && i < 8; i++)
	{
		memset(&properties, 0, sizeof(properties));
		properties_of(devices[i], &properties);
		properties.deviceName[sizeof(properties.deviceName) - 1] = 0;
		cards += properties.deviceType >= 1 && properties.deviceType <= 3;
		result(TO_KNOW, "Vulkan offers %s: %s.", card_kind((unsigned long)properties.deviceType),
			outside_words(plain, sizeof(plain), properties.deviceName));
	}
	if (cards)
		result(PASSED, "A graphics card can draw the game.");
	else
		result(FAILED, "No graphics card draws for a 32-bit program, only the processor, many times slower. Install the card's "
			"current driver, from the card's maker.");
}

#define SOUND_BLOCKS 10
#define SOUND_BLOCK_BYTES 9600 /* 50 ms: 48,000 a second, two channels, 16 bits */

static void part_sound(void)
{
	static char silence[SOUND_BLOCKS][SOUND_BLOCK_BYTES];
	static struct port_wave_block blocks[SOUND_BLOCKS];
	static const struct port_wave_format format = {PORT_WAVE_PLAIN, 2, 48000, 192000, 4, 16, 0};
	const struct port_wave_calls *calls = port_host_wave_calls(getenv("HALO2_PORT_SOUND_WINDOWS_LIBRARY"));
	void *device = NULL;
	struct timespec start;
	unsigned int answer, i, done = 0;
	long opened, took;
	if (!calls || !calls->output)
	{
		result(FAILED, "Windows's sound library cannot be used. The game plays without sound.");
		return;
	}
	clock_gettime(CLOCK_MONOTONIC, &start);
	answer = calls->out_open(&device, PORT_WAVE_DEFAULT_DEVICE, &format, 0, 0, 0);
	opened = milliseconds_since(&start);
	if (answer == 2 || answer == 6)
	{
		result(FAILED, "This PC has no sound device now. The game runs without sound, and sounds within about two seconds once "
			"a speaker or a headset is plugged in or switched on.");
		return;
	}
	if (answer == 4)
	{
		result(FAILED, "Another program has the sound device to itself. The game stays silent until that program lets go.");
		return;
	}
	if (answer || !device)
	{
		result(FAILED, "The sound device does not open for the game's sound (error %u).", answer);
		return;
	}
	clock_gettime(CLOCK_MONOTONIC, &start);
	for (i = 0; i < SOUND_BLOCKS; i++)
	{
		blocks[i].data = silence[i];
		blocks[i].length = SOUND_BLOCK_BYTES;
		answer = calls->out_prepare(device, &blocks[i], sizeof(blocks[i]));
		if (!answer)
			answer = calls->out_write(device, &blocks[i], sizeof(blocks[i]));
		if (answer)
			break;
	}
	while (!answer && done < SOUND_BLOCKS && milliseconds_since(&start) < 5000)
	{
		pause_ms(2);
		for (done = 0; done < SOUND_BLOCKS && (((volatile struct port_wave_block *)&blocks[done])->flags & PORT_WAVE_DONE);)
			done++;
	}
	took = milliseconds_since(&start);
	if (answer)
		result(FAILED, "The sound device opened and then refused the sound (error %u): it may just have been switched off.",
			answer);
	else if (done < SOUND_BLOCKS)
		result(FAILED, "The sound device took half a second of silence and had not played it after 5 s. Choose another device in "
			"Windows's sound settings.");
	else if (took < 300)
		result(TO_KNOW, "The sound device took half a second of silence in %ld ms: it does not play at a real device's pace.",
			took);
	else
		result(PASSED, "The sound device opened in %ld ms and played half a second of silence in %ld ms.", opened, took);
	if (opened > 1000)
		result(TO_KNOW, "The sound device was slow to open (%ld ms): the game may be silent for its first seconds.", opened);
	calls->out_reset(device);
	for (i = 0; i < SOUND_BLOCKS; i++)
		if (blocks[i].flags & PORT_WAVE_PREPARED)
			calls->out_unprepare(device, &blocks[i], sizeof(blocks[i]));
	calls->out_close(device);
}

static void part_microphone(void)
{
	const char *set = getenv("HALO2_PORT_SOUND_WINDOWS_LIBRARY");
	void *library = dlopen(set && *set ? set : "winmm.dll", RTLD_NOW);
	unsigned int (__stdcall *count_of)(void) = NULL;
	if (library)
		*(void **)&count_of = dlsym(library, "waveInGetNumDevs");
	if (count_of)
		result(TO_KNOW, "Microphones: %u (counted, not opened).", count_of());
}

static void part_gamepads(void)
{
	static const char *const names[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"};
	const char *set = getenv("HALO2_PORT_GAMEPAD_LIBRARY");
	unsigned long (__stdcall *state_of)(unsigned long, void *) = NULL;
	void *library = NULL;
	unsigned long state[8], port, found = 0;
	size_t i;
	if (set && *set)
		library = dlopen(set, RTLD_NOW);
	else
		for (i = 0; !library && i < sizeof(names) / sizeof(names[0]); i++)
			library = dlopen(names[i], RTLD_NOW);
	if (library)
		*(void **)&state_of = dlsym(library, "XInputGetState");
	if (!state_of)
	{
		result(FAILED, "Windows's gamepad library is not here: gamepads will not work. The keyboard and the mouse do.");
		return;
	}
	for (port = 0; port < 4; port++)
		found += state_of(port, state) == 0;
	if (found)
		result(PASSED, "Gamepads found: %lu.", found);
	else
		result(NOT_CHECKED, "No gamepad is plugged in or switched on. The keyboard and the mouse play too. To have a gamepad looked "
			"at, plug it in and start this again.");
}

/* ---- the network ---- */

/* the shared part's two calls the host's part makes (online_host.c, which
   needs the voice's files too) */
int port_net_record(int reason, int detail)
{
	port_net_host_set_last(reason, detail ? detail : port_net_host_invalid());
	return -1;
}

int PORT_NET_CALL port_net_fail(int reason) { return port_net_record(reason, 0); }

typedef int (__stdcall *control_call)(uintptr_t socket, unsigned long code, void *in, unsigned long in_size, void *out,
	unsigned long out_size, unsigned long *returned, void *later, void *routine);
static control_call real_control;

/* the test's PC with no network: the list of its networks is empty */
static int __stdcall no_networks(uintptr_t socket, unsigned long code, void *in, unsigned long in_size, void *out,
	unsigned long out_size, unsigned long *returned, void *later, void *routine)
{
	if (code == 0x4004747f)
	{
		*returned = 0;
		return 0;
	}
	return real_control(socket, code, in, in_size, out, out_size, returned, later, routine);
}

static uintptr_t __stdcall no_socket(int family, int type, int protocol)
{
	(void)family;
	(void)type;
	(void)protocol;
	return ~(uintptr_t)0;
}

static void loopback(struct port_net_address *address, unsigned int port)
{
	memset(address, 0, sizeof(*address));
	address->family = PORT_NET_FAMILY_IPV4;
	address->port[0] = (unsigned char)(port >> 8);
	address->port[1] = (unsigned char)port;
	address->address[0] = 127;
	address->address[3] = 1;
}

/* how many of the host's ports first to last another program holds: on any
   of this PC's addresses by the system's own list, which opens nothing, or
   on the address for this PC alone by trying it (the game's own address is
   not tried: the firewall would ask) */
static int ports_held(unsigned int first, unsigned int last)
{
	static unsigned long table[16384];
	void *library = dlopen("iphlpapi.dll", RTLD_NOW);
	unsigned long (__stdcall *table_of)(void *, unsigned long *, int) = NULL, size = sizeof(table), i;
	unsigned int port;
	int held = 0;
	if (library)
		*(void **)&table_of = dlsym(library, "GetUdpTable");
	if (!table_of || table_of(table, &size, 0) != 0)
		table[0] = 0;
	for (port = first; port <= last; port++)
	{
		struct port_net_address address;
		int s, taken = 0;
		for (i = 0; i < table[0] && !taken; i++)
			taken = ((table[2 + i * 2] & 0xff) << 8 | (table[2 + i * 2] >> 8 & 0xff)) == port;
		loopback(&address, port);
		if (!taken && (s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM)) >= 0)
		{
			taken = port_net_bind(s, &address) != 0;
			port_net_host_close(s);
		}
		held += taken;
	}
	return held;
}

static void look_at_packets(void)
{
	struct port_net_address here, there, from;
	struct port_net_frame frame, got;
	char data[16];
	int a = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM), b = -1, second = -1, port, i, n, bad = 0;
	int bound = -1, arrived = 0;
	memset(&frame, 0, sizeof(frame));
	memcpy(frame.magic, "port", 4);
	frame.kind = PORT_NET_FRAME_PLAIN;
	/* two free ports for this PC alone, above the game's own */
	for (port = 41000; port < 41100 && bound; port++)
	{
		loopback(&here, (unsigned int)port);
		bound = port_net_bind(a, &here);
	}
	b = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	second = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	if (a < 0 || b < 0 || second < 0 || bound)
	{
		result(FAILED, "No port for this PC alone could be had (error %d).", port_net_host_last_detail());
		return;
	}
	if (port_net_bind(second, &here) == 0)
		result(FAILED, "Two programs got the same port, so a second copy of the game would take the first one's packets.");
	else
		result(PASSED, "A second copy of the game on this PC is told when the port is taken.");
	port_net_host_close(second);
	for (bound = -1; port < 41200 && bound; port++)
	{
		loopback(&there, (unsigned int)port);
		bound = port_net_bind(b, &there);
	}
	/* the other copy ends in the middle of a game: packets to it come back
	   as refused, and the socket must go on */
	port_net_host_close(b);
	for (i = 0; i < 5; i++)
		port_net_host_send_frame(a, &frame, "gone", 4, &there);
	pause_ms(50);
	for (i = 0; i < 8 && port_net_host_read_frame(a, &got, data, sizeof(data), &from, 1) < 0; i++)
		bad += port_net_host_last_reason() != PORT_NET_ERROR_WOULD_BLOCK;
	/* another program's packet may come first: it is not this one's answer */
	b = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	loopback(&there, 0);
	port_net_bind(b, &there);
	port_net_host_send_frame(b, &frame, "back", 4, &here);
	for (i = 0; i < 200 && !arrived; i++)
	{
		n = port_net_host_read_frame(a, &got, data, sizeof(data), &from, 1);
		arrived = n == 4 && !memcmp(data, "back", 4);
		if (n < 0)
			pause_ms(10);
	}
	if (!arrived)
		result(FAILED, "Packets do not arrive even inside this PC (error %d): a firewall may stop them.",
			port_net_host_last_detail());
	else if (bad)
		result(FAILED, "The system told the game of packets another copy no longer took (%d times): a network game could end when "
			"one copy does.", bad);
	else
		result(PASSED, "Packets arrive inside this PC, also after another copy has gone.");
	port_net_host_close(a);
	port_net_host_close(b);
}

static void part_network(void)
{
	const char *fault = getenv("PORT_PC_CHECK_NETWORK"), *set = getenv("PORT_ONLINE_PORT_BASE");
	unsigned int base = set && *set ? (unsigned int)atoi(set) : PORT_NET_PORT_BASE_DEFAULT;
	unsigned char own[4];
	int s, held;
	if (fault && !strcmp(fault, "none"))
		port_net_host_stand_in("WSAIoctl", (void *)no_networks, &real_control);
	if (fault && !strcmp(fault, "refused"))
		port_net_host_stand_in("socket", (void *)no_socket, NULL);
	s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	if (s < 0)
	{
		result(FAILED, "Windows gives the game no network (error %d), so system link games cannot be played. The rest of the "
			"game does not need it.", port_net_host_last_detail());
		return;
	}
	port_net_host_close(s);
	if (port_net_host_scan(own) != 0)
		result(FAILED, "This PC is on no network now, so no system link game can be found. Plug in the cable or switch the wireless "
			"on. The rest of the game does not need it.");
	else if (own[0] == 169 && own[1] == 254)
		result(FAILED, "This PC is on a network that gave it no address: only PCs in the same state are found. Look at the router "
			"or the cable.");
	else if (own[0] == 10 || (own[0] == 172 && (own[1] & 0xf0) == 16) || (own[0] == 192 && own[1] == 168))
		result(PASSED, "This PC is on a home network.");
	else
		result(TO_KNOW, "This PC is on a network that is not a home network's usual kind (a tunnel, or straight on the net): system "
			"link games on your own network may not be found while it is on.");
	held = ports_held(base + 1000, base + 1006);
	if (held > 0)
		result(FAILED, "%d of the 7 ports the game uses (%u to %u) are held by another program, or a copy of the game is running. End "
			"it, or system link games stay closed.", held, base + 1000, base + 1006);
	else
		result(PASSED, "The game's ports (%u to %u) are free.", base + 1000, base + 1006);
	look_at_packets();
}

/* ---- the displays ---- */

struct port_display
{
	unsigned long size;
	long edges[4], work[4];
	unsigned long flags;
};
static int (__stdcall *display_information)(void *display, struct port_display *information);
static long (__stdcall *display_scale)(void *display, int kind, unsigned int *across, unsigned int *down);
static unsigned int scales[16];
static unsigned int displays;

static int __stdcall one_display(void *display, void *unused, long *edges, intptr_t word)
{
	struct port_display information;
	unsigned int across = 96, down = 96;
	(void)unused;
	(void)edges;
	(void)word;
	memset(&information, 0, sizeof(information));
	information.size = sizeof(information);
	display_information(display, &information);
	if (display_scale && display_scale(display, 0, &across, &down) != 0)
		across = 96;
	if (displays < 16)
		scales[displays] = across;
	displays++;
	if (displays <= 4)
		result(TO_KNOW, "Display %u: %ld x %ld, scale %u%%.", displays, information.edges[2] - information.edges[0],
			information.edges[3] - information.edges[1], across * 100 / 96);
	return 1;
}

static void part_displays(void)
{
	void *user = dlopen("user32.dll", RTLD_NOW), *core = dlopen("shcore.dll", RTLD_NOW);
	int (__stdcall *aware)(intptr_t) = NULL, (__stdcall *metric)(int) = NULL;
	int (__stdcall *each)(void *, void *, void *, intptr_t) = NULL;
	unsigned int i, differ = 0;
	if (user)
	{
		*(void **)&aware = dlsym(user, "SetProcessDpiAwarenessContext");
		*(void **)&metric = dlsym(user, "GetSystemMetrics");
		*(void **)&each = dlsym(user, "EnumDisplayMonitors");
		*(void **)&display_information = dlsym(user, "GetMonitorInfoW");
	}
	if (core)
		*(void **)&display_scale = dlsym(core, "GetDpiForMonitor");
	if (!metric || !each || !display_information)
	{
		result(NOT_CHECKED, "The displays could not be listed.");
		return;
	}
	if (aware)
		aware(-4); /* each display's own scale */
	each(NULL, NULL, (void *)one_display, 0);
	if (!displays)
		result(TO_KNOW, "Windows lists no display.");
	for (i = 1; i < displays && i < 16; i++)
		differ |= scales[i] != scales[0];
	if (differ)
		result(TO_KNOW, "The displays have different scales: please try item 17 of the list for you.");
	if (metric(0x1000))
		result(TO_KNOW, "This is a remote desktop: please try item 21 of the list for you.");
}

/* ---- the list of parts ---- */

struct part
{
	const char *name, *heading, *items;
	int seconds;
	void (*run)(void);
};

/* items: the numbers in port/README.md's list; a part without a heading
   goes on under the one before */
static const struct part parts[] = {
	{"system", "Windows", "1, 2", 30, part_system},
	{"memory", "The game's fixed memory", "1", 30, part_memory},
	{"program", "The game's program", "5", 30, part_program},
	{"data", "Your copy of the game's files", "10", 120, part_data},
	{"drives", "The folder for saves and settings", "2, 3, 4, 5", 120, part_drives},
	{"lock", NULL, "23", 60, part_lock},
	{"clock", "Keeping time", "6", 60, part_clock},
	{"graphics", "The graphics card", "", 60, part_graphics},
	{"sound", "Sound", "11, 12, 13", 40, part_sound},
	{"microphone", NULL, "", 30, part_microphone},
	{"gamepads", "Gamepads", "9", 30, part_gamepads},
	{"network", "Network", "14, 15, 16", 60, part_network},
	{"displays", "Displays", "17, 21", 30, part_displays},
	/* a part of a part */
	{"lock-holder", "", "", 10, part_lock_holder},
};
#define PARTS (sizeof(parts) / sizeof(parts[0]))
#define SHOWN_PARTS (PARTS - 1)

static int part_seconds(const struct part *part)
{
	const char *set = getenv("PORT_PC_CHECK_SECONDS");
	int seconds = set && *set ? atoi(set) : 0;
	return seconds > 0 ? seconds : part->seconds;
}

/* ends the part when its time is over */
static void *watch(void *argument)
{
	int seconds = (int)(intptr_t)argument;
	pause_ms(seconds * 1000L);
	TerminateProcess(GetCurrentProcess(), STATUS_TOO_LONG);
	return NULL;
}

static int do_part(const char *name)
{
	size_t i;
	for (i = 0; i < PARTS; i++)
		if (!strcmp(parts[i].name, name))
		{
			pthread_t thread;
			if (pthread_create(&thread, NULL, watch, (void *)(intptr_t)part_seconds(&parts[i])) == 0)
				pthread_detach(thread);
			parts[i].run();
			return 0;
		}
	return 2;
}

/* runs a part in a process of its own, with what it prints in text (its
   errors go nowhere: they may name folders): 0 with its status, 1 when it
   had not ended seconds after its own time, -1 when it could not be
   started. text grows while the part runs */
static int run_part(const char *name, char *text, size_t size, unsigned long *status, int seconds)
{
	static const char option[] = "\" --part ";
	port_wide program[1024], line[1200];
	struct port_start_up start;
	struct port_process process;
	struct timespec began;
	unsigned long there;
	size_t length, used = 0, i;
	int ends[2], errors, answer = -1, last = 0;
	text[0] = 0;
	*status = 0;
	length = GetModuleFileNameW(NULL, program, 1024);
	if (!length || length >= 1024 || _pipe(ends, 0x10000, 0x8000 | O_CLOEXEC) != 0)
		return -1;
	errors = open("NUL", O_WRONLY);
	line[0] = '"';
	memcpy(line + 1, program, length * sizeof(port_wide));
	for (i = 0; option[i]; i++)
		line[1 + length + i] = (unsigned char)option[i];
	length += 1 + i;
	for (i = 0; name[i]; i++)
		line[length + i] = (unsigned char)name[i];
	line[length + i] = 0;
	memset(&start, 0, sizeof(start));
	start.size = sizeof(start);
	start.flags = START_USES_HANDLES;
	start.output = (void *)_get_osfhandle(ends[1]);
	start.errors = errors >= 0 ? (void *)_get_osfhandle(errors) : NULL;
	SetHandleInformation(start.output, HANDLE_INHERITED, HANDLE_INHERITED);
	if (start.errors)
		SetHandleInformation(start.errors, HANDLE_INHERITED, HANDLE_INHERITED);
	if (CreateProcessW(program, line, NULL, NULL, 1, 0, NULL, NULL, &start, &process))
	{
		answer = 1;
		clock_gettime(CLOCK_MONOTONIC, &began);
		while (milliseconds_since(&began) < (seconds + 10) * 1000L)
		{
			/* the status first, so what it printed last is still read */
			last = GetExitCodeProcess(process.process, status) && *status != STILL_RUNNING;
			for (there = 0; PeekNamedPipe((void *)_get_osfhandle(ends[0]), NULL, 0, NULL, &there, NULL) && there;)
			{
				char more[512];
				int got = _read(ends[0], more, there < sizeof(more) ? there : sizeof(more));
				if (got <= 0)
					break;
				if ((size_t)got > size - 1 - used)
					got = (int)(size - 1 - used);
				memcpy(text + used, more, (size_t)got);
				used += (size_t)got;
				text[used] = 0;
			}
			if (last)
			{
				answer = 0;
				break;
			}
			pause_ms(5);
		}
		NtClose(process.process);
		NtClose(process.thread);
	}
	close(ends[0]);
	close(ends[1]);
	if (errors >= 0)
		close(errors);
	return answer;
}

/* ---- the text ---- */

static char report[65536], wrong[32768];
static size_t report_used, wrong_used;
static unsigned long counts[4]; /* passed, not passed, to know, not checked */

static void add(char *to, size_t size, size_t *used, const char *text)
{
	size_t length = strlen(text);
	if (*used + length + 1 > size)
		length = size - 1 - *used;
	memcpy(to + *used, text, length);
	*used += length;
	to[*used] = 0;
}

/* words in lines of at most 96 letters, the ones after the first under the
   first's text */
static void add_wrapped(char *to, size_t size, size_t *used, const char *label, const char *text)
{
	const size_t indent = 17, width = 96;
	char line[128];
	size_t at;
	at = (size_t)snprintf(line, sizeof(line), "  %-15s", label);
	while (*text)
	{
		size_t word = 0;
		while (text[word] && text[word] != ' ')
			word++;
		if (word > width - indent)
			word = width - indent;
		if (at > indent && at + 1 + word > width)
		{
			line[at] = 0;
			add(to, size, used, line);
			add(to, size, used, "\n");
			memset(line, ' ', indent);
			at = indent;
		}
		if (at > indent)
			line[at++] = ' ';
		memcpy(line + at, text, word);
		at += word;
		text += word;
		while (*text == ' ')
			text++;
	}
	line[at] = 0;
	add(to, size, used, line);
	add(to, size, used, "\n");
}

static void tell(char kind, const char *text)
{
	static const char *const labels[] = {"passed", "DID NOT PASS", "to know", "not checked"};
	const char *place = strchr("PFNS", kind);
	size_t before = report_used;
	int which = place ? (int)(place - "PFNS") : 2;
	counts[which]++;
	add_wrapped(report, sizeof(report), &report_used, labels[which], text);
	if (kind == FAILED)
		add_wrapped(wrong, sizeof(wrong), &wrong_used, "", text);
	fputs(report + before, stdout);
	fflush(stdout);
}

/* a part's lines, and how it ended when that was not by itself; the
   number of results it gave */
static void tell_part(const struct part *part, char *text, int answer, unsigned long status)
{
	char line[256], *at = text, *end;
	int own_status = strcmp(part->name, "memory") == 0 && status == 1;
	while (at && *at)
	{
		end = strchr(at, '\n');
		if (end)
			*end = 0;
		if (!strncmp(at, RESULT_MARK, sizeof(RESULT_MARK) - 1) && strlen(at) > sizeof(RESULT_MARK) + 1)
			tell(at[sizeof(RESULT_MARK) - 1], at + sizeof(RESULT_MARK) + 1);
		at = end ? end + 1 : NULL;
	}
	if (answer < 0)
		tell(FAILED, "This part could not be started: a virus scanner may stop programs that start others.");
	else if (answer > 0 || status == STATUS_TOO_LONG)
	{
		snprintf(line, sizeof(line), "This part did not come back in %d s: what it asked of Windows or of a driver does not answer.",
			part_seconds(part));
		tell(FAILED, line);
	}
	else if (status && !own_status)
	{
		snprintf(line, sizeof(line), "This part ended at a fault (status %lx) in what it asked of Windows or of a driver.", status);
		tell(FAILED, line);
	}
}

struct one_start
{
	char text[700];
	unsigned long status;
	int answer;
};

static void *start_once(void *argument)
{
	struct one_start *start = argument;
	start->answer = run_part("memory", start->text, sizeof(start->text), &start->status, 30);
	return NULL;
}

/* nine more starts, side by side: each process has a layout of its own.
   The first failure of all ten is told in full */
static void ten_starts(const struct part *part, int first)
{
	static struct one_start starts[9];
	char line[200];
	pthread_t threads[9];
	int good = first, told = !first, i;
	for (i = 0; i < 9; i++)
	{
		starts[i].answer = -1;
		if (pthread_create(&threads[i], NULL, start_once, &starts[i]) != 0)
			threads[i] = 0;
	}
	for (i = 0; i < 9; i++)
	{
		if (threads[i])
			pthread_join(threads[i], NULL);
		if (starts[i].answer == 0 && starts[i].status == 0)
			good++;
		else if (!told)
		{
			told = 1;
			tell_part(part, starts[i].text, starts[i].answer, starts[i].status);
		}
	}
	snprintf(line, sizeof(line), good == 10 ? "%d of 10 starts got the game's memory and the graphics memory where they must be." :
		"Only %d of 10 starts got the game's memory and the graphics memory where they must be: the game may need several "
		"starts.", good);
	tell(good == 10 ? PASSED : FAILED, line);
}

/* the report with Windows's line ends, whole or not at all; 0, or -1 */
static int write_report(const char *path)
{
	FILE *file = fopen(path, "wb");
	const char *at = report, *end;
	int good = file != NULL;
	if (!file)
		return -1;
	while ((end = strchr(at, '\n')) != NULL)
	{
		good &= fwrite(at, 1, (size_t)(end - at), file) == (size_t)(end - at) && fwrite("\r\n", 1, 2, file) == 2;
		at = end + 1;
	}
	good &= fclose(file) == 0;
	return good ? 0 : -1;
}

/* the console's window is this program's alone, as after a double click: it
   would close with the last line unread */
static void wait_for_enter(void)
{
	unsigned long list[4];
	char key;
	if (GetConsoleProcessList(list, 4) != 1)
		return;
	printf("\nPress Enter to close this window.");
	fflush(stdout);
	_read(0, &key, 1);
}

int __cdecl main(int count, char **words)
{
	static const char *const stand_ins[] = {"HALO2_PORT_SOUND_WINDOWS_LIBRARY", "HALO2_PORT_GAMEPAD_LIBRARY",
		"PORT_PC_CHECK_GRAPHICS", "PORT_PC_CHECK_NETWORK", "PORT_PC_CHECK_SECONDS"};
	static char text[16384];
	char folder[PATH_ROOM], path[PATH_ROOM + 32], line[300];
	const char *temporary = getenv("TEMP");
	unsigned long status;
	size_t i;
	int answer, where = 0;
	if (count == 3 && !strcmp(words[1], "--part"))
		return do_part(words[2]);
	if (count > 1)
	{
		static char setting[PATH_ROOM + 32];
		snprintf(setting, sizeof(setting), "HALO2_PORT_DRIVE_D=%s", words[1]);
		_putenv(setting);
	}
	add(report, sizeof(report), &report_used,
		"What check-pc.exe found on this PC, for the game's port (text form 1)\n\n"
		"This file holds no name of a user or of this PC, no network address, no folder's name and\n"
		"nothing out of the game's files, so it can be sent as it is. The numbers in brackets are\n"
		"those of the list in port/README.md.\n");
	for (i = 0; i < sizeof(stand_ins) / sizeof(stand_ins[0]); i++)
		if (getenv(stand_ins[i]) && *getenv(stand_ins[i]))
		{
			add(report, sizeof(report), &report_used, "\nA test of the check itself: a part of this PC was replaced by a "
				"stand-in.\n");
			break;
		}
	fputs(report, stdout);
	fflush(stdout);
	for (i = 0; i < SHOWN_PARTS; i++)
	{
		if (parts[i].heading)
		{
			size_t before = report_used;
			snprintf(line, sizeof(line), *parts[i].items ? "\n%s [%s]\n" : "\n%s\n", parts[i].heading, parts[i].items);
			add(report, sizeof(report), &report_used, line);
			fputs(report + before, stdout);
			fflush(stdout);
		}
		answer = run_part(parts[i].name, text, sizeof(text), &status, part_seconds(&parts[i]));
		tell_part(&parts[i], text, answer, status);
		if (!strcmp(parts[i].name, "memory"))
			ten_starts(&parts[i], answer == 0 && status == 0);
	}
	{
		size_t before = report_used;
		snprintf(line, sizeof(line), "\nIn short: %lu passed, %lu did not pass, %lu to know, %lu not checked.\n", counts[0], counts[1],
			counts[2], counts[3]);
		add(report, sizeof(report), &report_used, line);
		if (counts[1])
		{
			add(report, sizeof(report), &report_used, "What did not pass:\n");
			add(report, sizeof(report), &report_used, wrong);
		}
		fputs(report + before, stdout);
	}
	if (own_folder(folder, sizeof(folder)) == 0)
	{
		snprintf(path, sizeof(path), "%s\\pc-check.txt", folder);
		where = write_report(path) == 0 ? 1 : 0;
	}
	if (!where && temporary && *temporary && snprintf(path, sizeof(path), "%s\\pc-check.txt", temporary) < (int)sizeof(path))
		where = write_report(path) == 0 ? 2 : 0;
	printf(where == 1 ? "\nAll of this is in the file pc-check.txt, beside this program. That is the file to send.\n" :
		where == 2 ? "\nAll of this is in the file pc-check.txt in your temporary folder (this program's own folder cannot be\n"
			"written to): type %%TEMP%% in the Explorer's address line to get there. That is the file to send.\n" :
		"\nThe text file could not be written, neither beside this program nor in the temporary folder.\n");
	printf("What only a person can see is listed in by-hand.txt, a line for each.\n");
	if (own_folder(folder, sizeof(folder)) == 0 && snprintf(path, sizeof(path), "%s\\play.cmd", folder) < (int)sizeof(path) &&
		is_file(path))
		printf("\n%s\ndrag the folder that holds the game's own maps folder onto play.cmd, beside this program.\n"
			"At the game's title press Escape (the gamepad's start button). Then the arrow keys move,\n"
			"Enter chooses (A) and Backspace goes back (B). A new profile's name is picked on the\n"
			"screen's own keyboard; Escape there takes the name offered.\n", counts[1] ?
			"To play, first put right what did not pass, where you can. Then" : "To play,");
	fflush(stdout);
	wait_for_enter();
	return !where ? 2 : counts[1] ? 1 : 0;
}

#else /* PORT_PC_CHECK_STAND_IN */

/* the test's graphics loader: PORT_PC_CHECK_CARD is "crash" or "hang" (in
   the first call), "software" (the processor alone), or a graphics card's
   name to give */
PORT_VKAPI VkResult stand_in_create(const VkInstanceCreateInfo *info, const void *unused, VkInstance *instance)
{
	const char *card = getenv("PORT_PC_CHECK_CARD");
	(void)info;
	(void)unused;
	if (card && !strcmp(card, "crash"))
		*(volatile int *)4 = 1;
	while (card && !strcmp(card, "hang"))
		;
	*instance = (VkInstance)8;
	return VK_SUCCESS;
}

PORT_VKAPI VkResult stand_in_list(VkInstance instance, uint32_t *count, VkPhysicalDevice *devices)
{
	(void)instance;
	if (devices)
		devices[0] = (VkPhysicalDevice)16;
	*count = 1;
	return VK_SUCCESS;
}

PORT_VKAPI void stand_in_properties(VkPhysicalDevice device, port_vk_physical_device_properties *properties)
{
	const char *card = getenv("PORT_PC_CHECK_CARD");
	size_t i;
	(void)device;
	properties->deviceType = card && !strcmp(card, "software") ? 4 : 2;
	for (i = 0; card && card[i] && i + 1 < sizeof(properties->deviceName); i++)
		properties->deviceName[i] = card[i];
	properties->deviceName[i] = 0;
}

#endif
