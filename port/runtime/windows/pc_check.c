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
       check-pc.exe --report    the same check, and with its text the last
                                games' logs, the settings and the build in
                                one file to send, report.txt (report.c).
                                make-report.cmd, a double click, does this

   Without a word it looks at the copy of the game that the last start
   used, which the program has written down (port/link/first_start.c).

   What the text file may hold. No user name, computer name, address or
   folder, and nothing out of the game's files: every line is a text of
   this file with numbers in it. Only three kinds of word come from
   outside, a graphics card's name, a drive's kind of file system and the
   file name of what sits in the game's memory, and each goes
   through outside_words, which lets plain letters and digits through and
   leaves out a name with a user's or the computer's name, a folder or an
   address in it.

   How it runs. Each part runs in a process of its own: the program starts
   itself again with "--part NAME", and the part writes its results to a
   pipe. So a driver that crashes ends its own part only, and the text
   says so. A part that does not come back in its time ends itself, by a
   thread it started first; nothing is ended from outside. The parts use
   the port's own code where the question is about it: the runtime's hold
   on the fixed places of the game's memory, taken before main as in the
   game, with the same new start when something sits in one
   (port/runtime/places_windows.c), the two views of the graphics memory, the host layer's files, folder lock
   and clocks, the system's sound calls and the network's host part.

   What it does to the PC: the folder in which the game has its saves
   (saves_folder below) gets some files
   for a moment, and goes again when it was not there before; half a second
   of silence is played; sockets are opened for this PC alone, so no
   firewall asks; a microphone is counted, never opened; the game's files
   are opened, and what is in them only the game's own program looks at
   (look_at_copy), whose words on it stay in the window. The two files of the films'
   decoder are loaded as the game loads them. The game's own program is
   started three times for its look at the folder of the game's files
   (HALO2_PORT_DATA_CHECK, port/link/data_folder.c), which ends before the
   game begins. Of Windows's settings three are read and none is changed:
   the microphone's switches, the protected folders' and the firewall's
   rules for the game's program. Of the last game's log.txt and window.txt
   lines are counted; no word of them is given.

   The list for a person (by-hand.txt) has items that not every PC needs,
   such as the one on two displays: a part that sees so names the item
   (needless), and the text ends with their numbers.

   Settings for the test (pc_check_test.py): HALO2_PORT_SOUND_WINDOWS_LIBRARY,
   HALO2_PORT_SOUND_MUSIC_LIBRARY and HALO2_PORT_GAMEPAD_LIBRARY name other
   libraries, as for the game;
   PORT_PC_CHECK_GRAPHICS names another graphics loader;
   PORT_PC_CHECK_NETWORK is "none" (no network), "refused" (no socket),
   "two" (two networks) or "tunnel" (the one that leads out is a tunnel);
   PORT_PC_CHECK_REGISTRY is a file read in place of Windows's settings,
   a line "HKCU|key|name|text" for each; PORT_PC_CHECK_PC has words for
   other things of a PC (stands_in below); PORT_PC_CHECK_SECONDS sets every
   part's time; PORT_PC_CHECK_NAME is one more name of the user's (report.c). A text file made with one
   of them says so. With PORT_PC_CHECK_STAND_IN defined this source is the
   test's graphics loader and its films' decoder instead, and with PORT_PC_CHECK_GAME or
   PORT_PC_CHECK_PAD its game or its gamepad library, with
   PORT_PC_CHECK_SITS a part of the test's own check-pc.exe that maps a
   file into it before its first instruction (at the end). */

#include "../host_windows.h"
#include "../host_settings.h"
#include "../host_input.h" /* PORT_MAP_DIGITS */
#include "../gamepad_windows.h"

#include "../../graphics/vulkan_api.h"

intptr_t __cdecl _get_osfhandle(int file);

#if !defined(PORT_PC_CHECK_STAND_IN) && !defined(PORT_PC_CHECK_GAME) && !defined(PORT_PC_CHECK_PAD) && \
	!defined(PORT_PC_CHECK_SITS)

#include "../host_memory.h"
#include "../host_wave.h"
#include "../../online/online_host.h"
#include "../../online/online_host_system.h"

#include "log_words.h"
#include "new_process.h"
#include "report.h"

#define PORT_IMPORT __declspec(dllimport)

typedef unsigned short port_wide;

/* ---- the system's calls (kernel32.dll, ntdll.dll; none is a name the game
   uses, host_windows.h) ---- */

struct port_version
{
	unsigned long size, major, minor, build, platform;
	port_wide words[128];
};

PORT_IMPORT int __stdcall PeekNamedPipe(void *pipe, void *data, unsigned long size, unsigned long *got,
	unsigned long *there, unsigned long *left);
PORT_IMPORT unsigned long __stdcall GetModuleFileNameW(void *module, port_wide *name, unsigned long size);
PORT_IMPORT int __stdcall WideCharToMultiByte(unsigned int letters, unsigned long flags, const port_wide *from,
	int from_size, char *to, int to_size, const char *instead, int *lost);
PORT_IMPORT int __stdcall TerminateProcess(void *process, unsigned int status);
PORT_IMPORT void *__stdcall GetCurrentProcess(void);
PORT_IMPORT int __stdcall GetVolumePathNameW(const port_wide *path, port_wide *volume, unsigned long size);
PORT_IMPORT int __stdcall GetVolumeInformationW(const port_wide *volume, port_wide *label, unsigned long label_size,
	unsigned long *serial, unsigned long *longest, unsigned long *flags, port_wide *kind, unsigned long kind_size);
PORT_IMPORT unsigned int __stdcall GetDriveTypeW(const port_wide *volume);
PORT_IMPORT unsigned long __stdcall GetFileAttributesW(const port_wide *path);
PORT_IMPORT unsigned int __stdcall GetACP(void);
PORT_IMPORT int __stdcall SetConsoleOutputCP(unsigned int letters);
PORT_IMPORT int __stdcall IsWow64Process(void *process, int *answer);
PORT_IMPORT int __stdcall GetComputerNameW(port_wide *name, unsigned long *size);
PORT_IMPORT unsigned long __stdcall GetConsoleProcessList(unsigned long *list, unsigned long size);
PORT_IMPORT int __stdcall IsProcessorFeaturePresent(unsigned long feature);
PORT_IMPORT long __stdcall NtClose(void *handle);
PORT_IMPORT unsigned long __stdcall RtlGetLastWin32Error(void);

int __cdecl _pipe(int *ends, unsigned int size, int mode);
int __cdecl _putenv(const char *setting);
struct port_file_times
{
	int64_t read, written;
};
int __cdecl _futime64(int file, struct port_file_times *times);

#define STILL_RUNNING 259
#define NOT_THERE 0xffffffffu
/* a new process's console has no window */
#define NO_WINDOW 0x08000000

/* ---- results ---- */

/* how a part ended when it was not by itself */
#define STATUS_TOO_LONG 75
#define STATUS_LET_GO 76

#define PASSED 'P'
#define FAILED 'F'
#define TO_KNOW 'N'
#define NOT_CHECKED 'S'
/* no line of the text: an item of the list for a person this PC does not
   need */
#define NEEDLESS 'B'
/* no line of its own: this start of the part found a place of the game's
   memory taken, and the program started again: how many times, and by
   what */
#define AGAIN 'A'
/* words with the names of the player's folders in them: at the end of the
   window, and never in the text file */
#define ALOUD 'W'

/* a result's line starts with this, so a library that prints does not make
   one */
#define RESULT_MARK "pc-check:"

/* a part's result, on its pipe */
static void result(char kind, const char *format, ...) __attribute__((format(printf, 2, 3)));
int __cdecl _vsnprintf(char *buffer, size_t size, const char *format, va_list values);

static void result(char kind, const char *format, ...)
{
	char line[2400];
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

static void needless(int item) { result(NEEDLESS, "%d", item); }

/* whether the test has put something in the place of a part of this PC:
   PORT_PC_CHECK_PC holds words with a space between them */
static int stands_in(const char *word)
{
	const char *set = port_setting("PORT_PC_CHECK_PC"), *at = set;
	size_t length = strlen(word);
	while (at && (at = strstr(at, word)) != NULL)
	{
		if ((at == set || at[-1] == ' ') && (!at[length] || at[length] == ' '))
			return 1;
		at += length;
	}
	return 0;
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

static int saves_folder(char *folder, size_t size);

/* the player's settings file, which the runtime reads before main: the one
   game started by a player has, in that folder. This program's own words below, and
   what is wrong with the file, are said by the parts */
const char *__cdecl port_settings_place(void)
{
	static char path[PATH_ROOM + 32];
	char folder[PATH_ROOM];
	return !port_setting("HALO2_PORT_ROOT") && saves_folder(folder, sizeof(folder)) >= 0 &&
		snprintf(path, sizeof(path), "%s\\settings.txt", folder) < (int)sizeof(path) ? path : NULL;
}

const char *__cdecl port_settings_file(void);
unsigned __cdecl port_settings_unusable(void);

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

/* whether the start file beside this program makes the folder drives beside
   itself (port/window/demo.py's does); the one of a player's folder only
   takes one that is there (port/link/player_folder.py) */
static int start_file_makes_drives(const char *own)
{
	static const char words[] = "if not defined HALO2_PORT_ROOT set \"HALO2_PORT_ROOT=%HERE%\\drives\"";
	char path[PATH_ROOM + 32], line[1024];
	FILE *file;
	int makes = 0;
	snprintf(path, sizeof(path), "%s\\play.cmd", own);
	file = fopen(path, "rb");
	while (file && !makes && fgets(line, sizeof(line), file))
		makes = strncmp(line, words, sizeof(words) - 1) == 0;
	if (file)
		fclose(file);
	return makes;
}

int port_root_folder(char *folder, size_t size); /* port/runtime/paths.c */

/* where the game keeps its saves, its settings and its copies of the maps,
   by its start file's rule and then the runtime's (port/runtime/paths.c):
   the folder HALO2_PORT_ROOT names; the folder drives beside the start file;
   the user's own, among the programs' data */
enum { SAVES_NAMED, SAVES_BESIDE, SAVES_USERS };

/* the kind, or -1 when the name is too long or has letters the process lacks */
static int saves_folder(char *folder, size_t size)
{
	const char *set = port_setting("HALO2_PORT_ROOT");
	char own[PATH_ROOM];
	int i;
	if (set && *set)
		return snprintf(folder, size, "%s", set) < (int)size ? SAVES_NAMED : -1;
	if (own_folder(own, sizeof(own)) != 0 || snprintf(folder, size, "%s\\drives", own) >= (int)size)
		return -1;
	if (is_folder(folder) || start_file_makes_drives(own))
		return SAVES_BESIDE;
	if (port_root_folder(folder, size) != 0)
		return -1;
	for (i = 0; folder[i]; i++)
		if (folder[i] == '/')
			folder[i] = '\\';
	return SAVES_USERS;
}

/* that folder in words with no folder's name in them, to stand after "in" */
static const char *saves_words(int kind)
{
	return kind == SAVES_BESIDE ? "\"drives\" beside the game's program" : kind == SAVES_USERS ?
		"\"halo2-port\" in your programs' data (type %LOCALAPPDATA% into the Explorer's address line)" :
		kind == SAVES_NAMED ? "the folder that HALO2_PORT_ROOT names" : "its folder for saves and settings";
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

/* ---- Windows's settings (the registry, read only) ---- */

#define SETTING_ROOM 2048

struct settings_calls
{
	long (__stdcall *open)(void *root, const port_wide *key, unsigned long options, unsigned long access, void **opened);
	long (__stdcall *value)(void *key, const port_wide *name, unsigned long *unused, unsigned long *kind, void *data,
		unsigned long *size);
	long (__stdcall *each)(void *key, unsigned long index, port_wide *name, unsigned long *name_size, unsigned long *unused,
		unsigned long *kind, void *data, unsigned long *size);
	long (__stdcall *close)(void *key);
};

static const struct settings_calls *settings(void)
{
	static struct settings_calls calls;
	void *library = calls.close ? NULL : dlopen("advapi32.dll", RTLD_NOW);
	if (library)
	{
		*(void **)&calls.open = dlsym(library, "RegOpenKeyExW");
		*(void **)&calls.value = dlsym(library, "RegQueryValueExW");
		*(void **)&calls.each = dlsym(library, "RegEnumValueW");
		*(void **)&calls.close = dlsym(library, "RegCloseKey");
	}
	return calls.open && calls.value && calls.each && calls.close ? &calls : NULL;
}

static void widen(port_wide *to, size_t size, const char *from)
{
	size_t i;
	for (i = 0; from[i] && i + 1 < size; i++)
		to[i] = (unsigned char)from[i];
	to[i] = 0;
}

/* a key of the user's settings or the PC's (its 64-bit half) */
static void *open_key(const struct settings_calls *calls, int of_pc, const char *key)
{
	port_wide wide[300];
	void *opened = NULL;
	widen(wide, 300, key);
	return calls->open((void *)(uintptr_t)(of_pc ? 0x80000002u : 0x80000001u), wide, 0, 0x20119, &opened) == 0 ? opened : NULL;
}

/* a value as text: words as they are, a number in decimal */
static void value_text(char *text, size_t size, unsigned long kind, const void *data, unsigned long bytes)
{
	port_wide wide[SETTING_ROOM];
	*text = 0;
	if (kind == 4 && bytes >= 4)
		snprintf(text, size, "%lu", *(const unsigned long *)data);
	else if (kind == 1 || kind == 2)
	{
		if (bytes > sizeof(wide) - sizeof(wide[0]))
			bytes = sizeof(wide) - sizeof(wide[0]);
		memcpy(wide, data, bytes);
		wide[bytes / sizeof(wide[0])] = 0;
		narrow(text, size, wide);
	}
}

/* the values of a key, one after another: 1 with the index's text, 0 past
   the last; name NULL, or the one value to read (at index 0) */
static int setting_at(int of_pc, const char *key, const char *name, unsigned long index, char *text, size_t size)
{
	static unsigned char data[SETTING_ROOM * 2];
	static const char *opened_name;
	static void *opened;
	const char *file_name = port_setting("PORT_PC_CHECK_REGISTRY");
	const struct settings_calls *calls;
	unsigned long bytes = sizeof(data), kind = 0, letters = 512;
	port_wide wide[512];
	long answer;
	*text = 0;
	if (file_name && *file_name)
	{
		/* the test's settings */
		static char line[SETTING_ROOM];
		char start[400];
		FILE *file = fopen(file_name, "rb");
		int found = 0;
		snprintf(start, sizeof(start), "%s|%s|", of_pc ? "HKLM" : "HKCU", key);
		while (file && !found && fgets(line, sizeof(line), file))
		{
			char *at = line + strlen(start), *end;
			for (end = line; *end && *end != '\r' && *end != '\n'; end++)
				;
			*end = 0;
			if (strncmp(line, start, strlen(start)) != 0 || !(end = strchr(at, '|')))
				continue;
			*end = 0;
			if (name ? strcmp(at, name) != 0 : index-- != 0)
				continue;
			snprintf(text, size, "%s", end + 1);
			found = 1;
		}
		if (file)
			fclose(file);
		return found;
	}
	calls = settings();
	if (!calls)
		return 0;
	/* the same key stays open from one value to the next */
	if (opened_name != key)
	{
		if (opened)
			calls->close(opened);
		opened = open_key(calls, of_pc, key);
		opened_name = key;
	}
	if (!opened)
		return 0;
	if (name)
	{
		widen(wide, 512, name);
		answer = calls->value(opened, wide, NULL, &kind, data, &bytes);
	}
	else
		answer = calls->each(opened, index, wide, &letters, NULL, &kind, data, &bytes);
	if (answer == 0)
		value_text(text, size, kind, data, bytes);
	/* (234: a value longer than the room is there, and is no rule for the
	   game's program) */
	return answer == 0 || (!name && answer == 234);
}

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

/* what sits in a place, from the runtime's words for it ("the library NAME
   sits there", port_host_place_holder), with the name as the text file may
   hold it */
#define HOLDER_ROOM 100
static const char *who_sits(char *to, size_t size, const char *words)
{
	static const char *const kinds[] = {"the library ", "the file "}, *const said[] = {"a library, ", "a file, "};
	static const char end[] = " sits there";
	char name[HOLDER_ROOM], plain[80];
	size_t i, length = strlen(words), start;
	for (i = 0; i < 2; i++)
	{
		start = strlen(kinds[i]);
		if (strncmp(words, kinds[i], start) || length < start + sizeof(end) || strcmp(words + length - sizeof(end) + 1, end))
			continue;
		snprintf(name, sizeof(name), "%.*s", (int)(length - start - sizeof(end) + 1), words + start);
		snprintf(to, size, "%s%s", said[i], outside_words(plain, sizeof(plain), name));
		return to;
	}
	snprintf(to, size, "%s", !strncmp(words, "nothing", 7) ? "nothing by now" : "other memory of the program");
	return to;
}

/* the places of the game's memory, which the runtime holds before main as
   in the game, then the graphics memory's two views, where the graphics
   device puts them; says what is wrong and gives 1, or 0 */
static int look_at_memory(void)
{
	const struct port_host_place *places;
	const char *before;
	char words[HOLDER_ROOM], who[120], starts[60] = "";
	int count, i, twin, lacking = 0, again = port_host_places_again(&before);
	places = port_host_places(&count);
	if (again)
		snprintf(starts, sizeof(starts), " in %d starts, one after another", again + 1);
	if (port_host_highest_address() < 0x83145000u)
	{
		result(FAILED, "The game's fixed memory lies past the highest address this Windows gives a program. It needs a "
			"64-bit Windows.");
		return 1;
	}
	for (i = 0; i < count; i++)
	{
		if (places[i].held)
			continue;
		lacking = 1;
		port_host_place_holder(places[i].start, places[i].length, words, sizeof(words));
		result(FAILED, "%s could not be had%s: something sits there (%s). It may belong to a program that puts itself into others (an "
			"overlay, a screen recorder): end that program and try again. A virus scanner can do it too: leave that one on, and send "
			"this file when you ask for help.",
			i ? "The graphics memory's fixed place" : "The game's fixed memory", starts, who_sits(who, sizeof(who), words));
	}
	if (lacking)
		return 1;
	twin = port_host_map_twin((void *)0x83145000u, (void *)0xf3145000u, 0x4000000u - 0x3145000u);
	if (twin != 0)
	{
		result(FAILED, "The graphics memory could not be made (error %d): the PC may be out of memory. "
			"End other programs, or restart the PC, and try again.", errno);
		return 1;
	}
	*(volatile unsigned long *)0x83145000u = 0x68616c6fu;
	if (*(volatile unsigned long *)0xf3145000u != 0x68616c6fu)
	{
		result(FAILED, "The graphics memory's two views do not show the same bytes. "
			"Restart the PC and try again. If it comes again, send this file when you ask for help.");
		return 1;
	}
	if (again)
		result(AGAIN, "%d %s", again, who_sits(who, sizeof(who), before));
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

/* the game's program beside this one, halo2-port.exe, else a link's own
   image-LIBRARY.exe (an older build's file may lie beside the newer one):
   1, 0 when there is none, or -1 when the folder cannot be listed */
static int find_image(char *image, size_t size)
{
	char own[PATH_ROOM];
	DIR *folder;
	struct dirent *entry;
	*image = 0;
	if (own_folder(own, sizeof(own)) != 0 || !(folder = opendir(own)))
		return -1;
	while ((entry = readdir(folder)) != NULL)
	{
		size_t length = strlen(entry->d_name);
		int named = strcasecmp(entry->d_name, "halo2-port.exe") == 0;
		if (named || (length < 240 && length > 10 && strncmp(entry->d_name, "image-", 6) == 0 &&
				strcasecmp(entry->d_name + length - 4, ".exe") == 0))
			snprintf(image, size, "%s\\%s", own, entry->d_name);
		if (named)
			break;
	}
	closedir(folder);
	return *image != 0;
}

/* 1 when a file can be opened and begins as a Windows program does, else
   0 with errno (0: it can be opened) */
static int looks_whole(const char *image)
{
	unsigned char start[2] = {0, 0};
	int file = open(image, O_RDONLY), good;
	if (file < 0)
		return 0;
	good = read(file, start, 2) == 2 && start[0] == 'M' && start[1] == 'Z';
	close(file);
	errno = 0;
	return good;
}

static void part_program(void)
{
	char own[PATH_ROOM], path[PATH_ROOM + 300], image[PATH_ROOM + 300], build[PORT_BUILD_NAME_SIZE], start_build[PORT_BUILD_NAME_SIZE];
	if (port_host_program_inside(L"TEMP"))
	{
		/* a program opened inside a ZIP file runs from there, alone */
		result(FAILED, "This program runs from Windows's temporary folder, as one opened inside a ZIP file does. Unpack the "
			"whole ZIP file into a folder of your own first, and start check-pc.exe there.");
		return;
	}
	if (find_image(image, sizeof(image)) < 0 || own_folder(own, sizeof(own)) != 0)
	{
		result(FAILED, "This program's own folder cannot be listed (error %d). "
			"Copy the game's folder to a place of your own, such as Documents.", errno);
		return;
	}
	snprintf(path, sizeof(path), "%s\\play.cmd", own);
	if (!*image && !is_file(path))
	{
		result(NOT_CHECKED, "The game's program is not beside this one, so nothing was said of it. Put this file into the "
			"game's folder, beside halo2-port.exe.");
		return;
	}
	if (!*image)
	{
		result(FAILED, "play.cmd is here and the game's program, halo2-port.exe, is not: a virus scanner may have taken it away. Look at 31 in "
			"by-hand.txt, which says what to compare before you take the file back.");
		return;
	}
	if (!looks_whole(image))
	{
		result(FAILED, "The game's program cannot be opened (error %d): a virus scanner may hold it back (31 in by-hand.txt), or its "
			"copy is cut short.", errno);
		return;
	}
	if (marked_as_downloaded(image))
		result(TO_KNOW, "Windows has marked the game's program as downloaded, and may ask before its first start: choose "
			"\"More info\", then \"Run anyway\".");
	else
		result(PASSED, "The game's program is here and can be opened.");
	port_build_named(image, build);
	port_build_named(path, start_build);
	if (*start_build && strcmp(build, start_build) != 0)
		result(FAILED, "The game's program is not the one of %s, which play.cmd here belongs to%s%s. One of the two stayed from another "
			"version, or a virus scanner took the new one away while the files were unpacked (31 in by-hand.txt). Unpack the whole ZIP "
			"file into a new folder and start the game there.", start_build, *build ? ": it is of " : "", build);
	else if (*build)
		result(PASSED, "This is %s%s.", build, *start_build ? ": the program and play.cmd are of one build" : "");
}

#define IMAGE_STARTS 3
#define IMAGE_SECONDS 25
#define NOT_ENDED (-1)

/* starts the game's program once: 0 with its status and how long it took,
   Windows's error when it would not start it, or NOT_ENDED. What it says
   goes into SAID (no more than fits a pipe, so it never waits for a reader),
   or with none nowhere: it may name folders */
static long start_image(const char *image, unsigned long *status, long *took, char *said, size_t room)
{
	static port_wide program[PORT_HOST_WIDE_SIZE], line[PORT_HOST_WIDE_SIZE + 3];
	struct port_start_up start;
	struct port_process process;
	struct timespec began;
	size_t length = 0;
	long answer = NOT_ENDED;
	int nowhere, ends[2] = {-1, -1};
	if (said)
		said[0] = 0;
	if (port_host_wide_name(image, program, PORT_HOST_WIDE_SIZE) != 0)
		return errno;
	line[0] = '"';
	for (; program[length]; length++)
		line[length + 1] = program[length];
	line[length + 1] = '"';
	line[length + 2] = 0;
	nowhere = open("NUL", O_RDWR);
	memset(&start, 0, sizeof(start));
	start.size = sizeof(start);
	start.flags = START_USES_HANDLES;
	if (nowhere >= 0)
	{
		start.input = start.output = start.errors = (void *)_get_osfhandle(nowhere);
		SetHandleInformation(start.output, HANDLE_INHERITED, HANDLE_INHERITED);
	}
	if (said && _pipe(ends, 0x10000, 0x8000 | O_CLOEXEC) == 0)
	{
		start.errors = (void *)_get_osfhandle(ends[1]);
		SetHandleInformation(start.errors, HANDLE_INHERITED, HANDLE_INHERITED);
	}
	clock_gettime(CLOCK_MONOTONIC, &began);
	if (!CreateProcessW(program, line, NULL, NULL, 1, NO_WINDOW, NULL, NULL, &start, &process))
		answer = (long)RtlGetLastWin32Error();
	else
	{
		while (milliseconds_since(&began) < IMAGE_SECONDS * 1000L)
		{
			if (GetExitCodeProcess(process.process, status) && *status != STILL_RUNNING)
			{
				answer = 0;
				break;
			}
			pause_ms(2);
		}
		if (answer == NOT_ENDED)
			TerminateProcess(process.process, STATUS_TOO_LONG);
		NtClose(process.process);
		NtClose(process.thread);
	}
	*took = milliseconds_since(&began);
	if (ends[0] >= 0)
	{
		size_t used = 0;
		int got;
		close(ends[1]);
		while (answer == 0 && used + 1 < room && (got = (int)_read(ends[0], said + used, (unsigned int)(room - 1 - used))) > 0)
			used += (size_t)got;
		said[used] = 0;
		close(ends[0]);
	}
	if (nowhere >= 0)
		close(nowhere);
	return answer;
}

/* The settings with which a player's start (launch_windows.c) has the program
   look at a copy of the game's files and end. The folder for the saves is the
   same, since the program looks at it too (drives.c); with no copy named it
   looks in a folder d of its own there */
struct look
{
	char folder[PATH_ROOM], inner[PATH_ROOM + 8];
	int there, inner_there;
};

static void look_begins(struct look *look, const char *copy)
{
	char setting[PATH_ROOM + 20];
	look->there = look->inner_there = 1;
	if (saves_folder(look->folder, sizeof(look->folder)) >= 0)
	{
		snprintf(setting, sizeof(setting), "HALO2_PORT_ROOT=%s", look->folder);
		_putenv(setting);
		snprintf(look->inner, sizeof(look->inner), "%s\\d", look->folder);
		look->there = is_folder(look->folder);
		look->inner_there = is_folder(look->inner);
		if (!(copy && *copy))
			copy = look->folder;
	}
	if (copy && *copy)
	{
		snprintf(setting, sizeof(setting), "HALO2_PORT_DRIVE_D=%s", copy);
		_putenv(setting);
	}
	_putenv("HALO2_PORT_DATA_CHECK=1");
	_putenv("HALO2_PORT_WINDOW=0");
	_putenv("HALO2_PORT_WINDOWS_SECONDS=20");
}

/* an empty folder that a program made there is taken away again: beside
   the program it would be the one that the next game keeps its saves in */
static void look_ends(const struct look *look)
{
	if (!look->inner_there)
		rmdir(look->inner);
	if (!look->there)
		rmdir(look->folder);
}

/* the game's own program, started as for a player (launch_windows.c) for its look at
   the folder of the game's files, after which it ends: everything Windows,
   a scanner or a missing library could have against the program shows
   there. The time limit is for a program that would go on */
static void part_start(void)
{
	char image[PATH_ROOM + 300];
	struct look look;
	unsigned long status = 0;
	long took = 0, slowest = 0, error = 0;
	int i;
	if (port_host_program_inside(L"TEMP") || find_image(image, sizeof(image)) <= 0 || !looks_whole(image))
		return; /* said by the part before */
	look_begins(&look, getenv("HALO2_PORT_DRIVE_D"));
	for (i = 0; i < IMAGE_STARTS; i++)
	{
		error = start_image(image, &status, &took, NULL, 0);
		if (error || status > 1)
			break;
		if (took > slowest)
			slowest = took;
	}
	look_ends(&look);
	if (i == IMAGE_STARTS)
		result(PASSED, "The game's program starts here: %d of %d times, the slowest in %ld ms.", i, IMAGE_STARTS, slowest);
	else if (error == NOT_ENDED || (!error && status == 5))
		result(FAILED, "The game's program started and did not come back from its look at the game's files in %d s. "
			"The disk they are on may be asleep or very slow: copy them to a disk inside the PC.",
			error ? IMAGE_SECONDS : 20);
	else if (error == 225 || error == 226)
		result(FAILED, "A virus scanner does not let the game's program start. Look at 31 in by-hand.txt, which says what to compare "
			"before you allow the file.");
	else if (error == 4551 || error == 1260 || error == 786)
		result(FAILED, "This Windows starts only programs it knows (Smart App Control, or a rule of the PC's owner), and the "
			"game's is not one (error %ld). On a PC of your own that is in Windows's security settings, under app control; on "
			"another's, ask its owner.", error);
	else if (error == 193 || error == 216 || error == 11)
		result(FAILED, "The game's program is not whole: its copy was cut short. Unpack the ZIP file again.");
	else if (error)
		result(FAILED, "Windows does not start the game's program (error %ld): you may not start programs in this folder, or a "
			"virus scanner holds it back. Copy the game's folder to a place of your own, such as Documents; about a scanner "
			"look at 31 in by-hand.txt.", error);
	else if (status == 0xc0000135ul)
		result(FAILED, "The game's program does not start: Windows lacks a library it needs. "
			"Install Windows's updates, then unpack the game's ZIP file again.");
	else
		result(FAILED, "The game's program ended at its start (status %lx, start %d of %d): a program that puts itself into "
			"others (an overlay, a screen recorder) may be the reason. "
			"End such programs and try again.", status, i + 1, IMAGE_STARTS);
}

/* how the last game went, by the lines it left in log.txt and window.txt
   beside the game's program. They may name folders, so only their kinds are told */
#define RATE_MOST 1000
static unsigned long rates[RATE_MOST + 1]; /* how often a hundred of its pictures came so many a second */

static int count_lines(const char *own, const char *name, const char *const *words, unsigned long *counts, int kinds)
{
	static char line[4096];
	const char *rate;
	char path[PATH_ROOM + 32];
	FILE *file;
	int i, lines = 0;
	snprintf(path, sizeof(path), "%s\\%s", own, name);
	file = fopen(path, "rb");
	if (!file)
		return -1;
	while (fgets(line, sizeof(line), file))
	{
		lines++;
		for (i = 0; i < kinds; i++)
			counts[i] += strstr(line, words[i]) != NULL;
		if ((rate = strstr(line, LOG_FRAMES)) != NULL)
		{
			i = atoi(rate + sizeof(LOG_FRAMES) - 1);
			rates[i < 0 ? 0 : i > RATE_MOST ? RATE_MOST : i]++;
		}
	}
	fclose(file);
	return lines;
}

/* the kinds of the log's lines, and the words by which each is known (log_words.h).
   The first is in every game that begins, and in no look at the player's files,
   which has the same log (launch_windows.c) */
enum { BEGAN, FAULT, BY_CARD, BY_PROCESSOR, LOST_SOUND, SOUND_BACK, PORT_TAKEN, DISK_FULL, NOT_WRITABLE,
	FOLDER_GONE, DISK_FAILS, STARTED_AGAIN, NO_PLACE, OTHER_PORTS, NO_MUSIC, FRAMES, BY_SOFTWARE,
	SILENT, SILENT_BY_ITSELF, KEYS, KEYS_FILE, LOG_KINDS };
static const char *const log_words[] = {LOG_BEGAN, LOG_CRASH, LOG_BY_CARD, LOG_BY_PROCESSOR, LOG_LOST_SOUND, LOG_SOUND_BACK,
	LOG_PORT_TAKEN, LOG_DISK_FULL, LOG_NOT_WRITABLE, LOG_FOLDER_GONE, LOG_DISK_FAILS, LOG_STARTED_AGAIN, LOG_NO_PLACE,
	LOG_OTHER_PORTS, LOG_NO_MUSIC, LOG_FRAMES, LOG_BY_SOFTWARE, LOG_SILENT, LOG_SILENT_BY_ITSELF, LOG_KEYS, LOG_KEYS_FILE};

/* whether its window opened, and whether it stopped at a fault or for want of
   a place in memory */
static void tell_start(const char *own, const unsigned long *log)
{
	enum { OPENED, NOT_OPENED, WINDOW_KINDS };
	static const char *const window_words[] = {"open: ", "none: "};
	unsigned long window[WINDOW_KINDS] = {0};
	count_lines(own, "window.txt", window_words, window, WINDOW_KINDS);
	/* (in a folder that Windows protects the game may not write window.txt) */
	if (window[OPENED] || log[FRAMES])
		result(PASSED, "The last game opened its window.");
	else if (window[NOT_OPENED])
		result(FAILED, "The last game could open no window: window.txt, beside this program, says why. "
			"Install the card's current driver, from the card's maker, and restart the PC.");
	else
		result(FAILED, "The last game ended before its window opened: log.txt, beside this program, may say why. "
			"When you ask for help, send report.txt, which make-report.cmd makes.");
	if (log[FAULT])
		result(FAILED, "The last game stopped at a fault. When you ask for help, send report.txt, which make-report.cmd makes: it "
			"says where.");
	if (log[NO_PLACE])
		result(FAILED, "The last game could not have a place in memory it needs, in any of its starts: see above, \"The game's "
			"fixed memory\", and log.txt, which "
			"names what sat there. End that program and start the game again.");
	else if (log[STARTED_AGAIN])
		result(TO_KNOW, "The last game found one of its places in memory taken as it began, and started again by itself. That is "
			"no fault.");
}

static void tell_disk(const unsigned long *log)
{
	char saves[PATH_ROOM];
	const char *where = saves_words(saves_folder(saves, sizeof(saves)));
	if (log[DISK_FULL])
		result(FAILED, "The disk ran full in the last game. The game's own words for that are a dirty or damaged disc, or a "
			"profile that cannot be saved. Make room, 1.5 GB and more, on the disk where it keeps them: in %s.", where);
	if (log[NOT_WRITABLE])
		result(FAILED, "The last game could not write in the folder it keeps its saves and its copies of the maps in. Look "
			"below, under \"The folder for saves and settings\".");
	if (log[FOLDER_GONE] || log[DISK_FAILS])
		result(FAILED, "In the last game a disk went away or failed: its stick was pulled out, or its network was down. Copy "
			"the game's files to a disk inside the PC.");
}

/* what drew the pictures, and how many a second there were */
static void tell_pictures(const unsigned long *log)
{
	if (log[BY_PROCESSOR] || log[BY_SOFTWARE])
		result(FAILED, "The processor drew the last game, many times slower than a graphics card. Install "
			"the card's current driver, from the card's maker: it brings what the game needs.");
	else if (log[BY_CARD])
		result(PASSED, "The last game was drawn through the graphics driver.");
	if (log[FRAMES] >= 5)
	{
		unsigned long seen = 0;
		int slowest = -1, middle = 0;
		for (; seen < (log[FRAMES] + 1) / 2; middle++)
		{
			seen += rates[middle];
			if (seen && slowest < 0)
				slowest = middle;
		}
		result(TO_KNOW, "The last game showed %d pictures a second as a rule and %d at the slowest (the menus and the loading "
			"count too).", middle - 1, slowest);
	}
}

static void tell_sound_and_network(const unsigned long *log)
{
	if (log[SILENT] || log[SILENT_BY_ITSELF])
		result(FAILED, "The last game had no sound: no way to the speakers opened. Look below, under \"Sound\". If nothing is wrong "
			"there, restart the PC and start the game again.");
	else if (log[LOST_SOUND] > log[SOUND_BACK])
		result(FAILED, "The last game had no sound device at its end (it was without one %lu time%s, and found one again %lu "
			"time%s). See whether another program is heard now. If none is, plug in or switch on speakers or headphones, or choose "
			"a device in Windows's sound settings.", log[LOST_SOUND], log[LOST_SOUND] == 1 ? "" : "s", log[SOUND_BACK],
			log[SOUND_BACK] == 1 ? "" : "s");
	else if (log[LOST_SOUND])
		result(TO_KNOW, "The last game was without a sound device %lu time%s and found one again %lu time%s.",
			log[LOST_SOUND], log[LOST_SOUND] == 1 ? "" : "s", log[SOUND_BACK], log[SOUND_BACK] == 1 ? "" : "s");
	if (log[PORT_TAKEN])
		result(TO_KNOW, "The last game could not have all of its network ports (it was refused one %lu times), so no system link "
			"game was open to it: more copies of the game ran at once than there are ports for, or another program holds them.",
			log[PORT_TAKEN]);
	if (log[OTHER_PORTS])
		result(TO_KNOW, "The last game took other network ports than the usual ones, which another program or a second copy of the "
			"game had. That is no fault.");
	if (log[KEYS])
		result(TO_KNOW, "Your own keys, HALO2_PORT_WINDOW_MAP in settings.txt, have something that the last game could not use "
			"(%lu part%s of the line). log.txt, beside this program, names it and what would be right: look there for "
			"\"is left out\".", log[KEYS], log[KEYS] == 1 ? "" : "s");
	if (log[KEYS_FILE])
		result(TO_KNOW, "The last game could use nothing of your file of keys, HALO2_PORT_WINDOW_MAP_FILE in settings.txt. See "
			"whether it is there under just that name: Windows may hide the end of a name, so that a file shown as keys.txt is "
			"keys.txt.txt.");
	if (log[NO_MUSIC])
		result(FAILED, "The last game had no music: this Windows has no decoder for it. On an edition with an N in its name, "
			"install the Media Feature Pack from the optional features in Windows's settings.");
}

static void part_last(void)
{
	unsigned long log[LOG_KINDS] = {0};
	char own[PATH_ROOM];
	if (own_folder(own, sizeof(own)) != 0)
		return;
	/* (without its fixed places a game ends before it says its settings) */
	if (count_lines(own, "log.txt", log_words, log, LOG_KINDS) < 0 || !(log[BEGAN] || log[NO_PLACE] || log[FAULT]))
	{
		result(NOT_CHECKED, "No game was played from this folder yet. Start this program again after one: it then says how "
			"that game went.");
		return;
	}
	tell_start(own, log);
	tell_disk(log);
	tell_pictures(log);
	tell_sound_and_network(log);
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

/* the copy the last start used, as the program wrote it down beside the
   saves (port/link/first_start.c): 1, or 0 when there is none */
static int remembered_copy(char *folder, size_t size)
{
	char saves[PATH_ROOM], path[PATH_ROOM + 32];
	FILE *file;
	size_t length;
	*folder = 0;
	if (saves_folder(saves, sizeof(saves)) < 0)
		return 0;
	snprintf(path, sizeof(path), "%s\\data-folder.txt", saves);
	file = fopen(path, "rb");
	if (!file)
		return 0;
	if (!fgets(folder, (int)size, file))
		*folder = 0;
	fclose(file);
	for (length = strlen(folder); length && (folder[length - 1] == '\n' || folder[length - 1] == '\r'); length--)
		;
	folder[length] = 0;
	return length != 0;
}

/* whether a folder has a file whose name begins (in small letters) and ends
   so; its name */
static int has_file(const char *folder, const char *begins, const char *ends, char *name, size_t size)
{
	struct dirent *entry;
	DIR *list = opendir(folder);
	int found = 0;
	while (list && !found && (entry = readdir(list)) != NULL)
	{
		size_t length = strlen(entry->d_name), end = strlen(ends), i;
		found = length > end && strcasecmp(entry->d_name + length - end, ends) == 0;
		for (i = 0; found && begins[i]; i++)
			found = lower(entry->d_name[i]) == begins[i];
		if (found)
			snprintf(name, size, "%s", entry->d_name);
	}
	if (list)
		closedir(list);
	return found;
}

/* the films of the player's copy, and the two files beside the program that
   play them: loaded as the game loads them (port/library/movie_decoder.h),
   and asked for the films' three decoders */
static void look_at_films(const char *copy)
{
	static const char *const decoders[] = {"binkvideo", "binkaudio_rdft", "binkaudio_dct"};
	static const char again[] = "the ZIP file again, and look at the virus scanner's list of what it took.";
	char own[PATH_ROOM], path[PATH_ROOM + 300], first[260], second[260];
	const void *(__cdecl *find)(const char *) = NULL;
	void *tools, *codec;
	int films, one, two, i;
	if (own_folder(own, sizeof(own)) != 0 || find_image(path, sizeof(path)) <= 0)
		return; /* no game beside this program */
	snprintf(path, sizeof(path), "%s\\bink", copy);
	films = has_file(path, "", ".bik", first, sizeof(first));
	if (!films)
	{
		result(TO_KNOW, "Your copy has no films (the disc's folder bink, beside the maps folder): the game passes them over.");
		return;
	}
	one = has_file(own, "avutil-", ".dll", first, sizeof(first));
	two = has_file(own, "avcodec-", ".dll", second, sizeof(second));
	if (!one && !two)
	{
		result(TO_KNOW, "Your copy has the game's films, and the game's folder has no decoder for them (two files whose names "
			"begin with av): the game passes them over.");
		return;
	}
	if (!one || !two)
	{
		result(FAILED, "One of the two files of the films' decoder is gone: the one whose name begins with %s. "
			"The game passes its films over. Unpack %s",
			one ? "avcodec" : "avutil", again);
		return;
	}
	snprintf(path, sizeof(path), "%s\\%s", own, first);
	tools = dlopen(path, RTLD_NOW);
	snprintf(path, sizeof(path), "%s\\%s", own, second);
	codec = tools ? dlopen(path, RTLD_NOW) : NULL;
	if (codec)
		*(void **)&find = dlsym(codec, "avcodec_find_decoder_by_name");
	for (i = 0; find && i < 3 && find(decoders[i]); i++)
		;
	if (i == 3)
		result(PASSED, "Your copy has the game's films, and the decoder beside the game can play them.");
	else
		result(FAILED, "Windows does not load the films' decoder beside the game, or it is not the one that came with it. "
			"The game passes its films over. Unpack %s", again);
}

/* The game's own look at a copy whose files are all there: the program knows
   what a listing does not show, a map of another build or cut short, a font
   that is missing, an executable that is not the game's. Its lines name
   folders, so they are for the window alone. What it has against default.xbe
   names none, and look_at_executable tells it */
#define EXECUTABLE_WORDS "the game's executable, default.xbe, "
enum { EXECUTABLE_GOOD, EXECUTABLE_SHUT, EXECUTABLE_OTHER };

/* the letters before the first of some marks, or before the text's end */
static size_t up_to(const char *text, const char *marks)
{
	size_t length = 0;
	while (text[length] && !strchr(marks, text[length]))
		length++;
	return length;
}

static int look_at_copy(const char *folder)
{
	static char said[0x10000];
	char image[PATH_ROOM + 300], *at, *end;
	struct look look;
	unsigned long status = 0;
	long took, error;
	int lines = 0, executable = EXECUTABLE_GOOD;
	if (find_image(image, sizeof(image)) <= 0 || !looks_whole(image))
		return 0;
	look_begins(&look, folder);
	error = start_image(image, &status, &took, said, sizeof(said));
	look_ends(&look);
	if (error || status != 1)
		return 0; /* (how it ends is another part's) */
	for (at = said; *at; at = end)
	{
		end = at + up_to(at, "\r\n");
		while (*end == '\r' || *end == '\n')
			*end++ = 0;
		if (strncmp(at, LOG_DATA, sizeof(LOG_DATA) - 1) != 0)
			continue;
		at += sizeof(LOG_DATA) - 1;
		if (strncmp(at, EXECUTABLE_WORDS, sizeof(EXECUTABLE_WORDS) - 1) == 0)
		{
			at += sizeof(EXECUTABLE_WORDS) - 1;
			if (strncmp(at, "is not one ", 11) == 0)
				executable = EXECUTABLE_OTHER;
			else if (strncmp(at, "cannot be opened", 16) == 0)
				executable = EXECUTABLE_SHUT;
			continue;
		}
		if (!lines++)
			result(FAILED, "Something is wrong with your copy of the game's files. What it is stands at the end of this window: "
				"it names your folders, so pc-check.txt leaves it out.");
		result(ALOUD, "%s", at);
	}
	return executable;
}

/* the folder that was given for the game's files, the one beside this program,
   or the last start's. The answer: whether there is one to look at; if not, the
   result says why */
static int choose_copy(char *folder, size_t size)
{
	const char *set = port_setting("HALO2_PORT_DRIVE_D");
	char own[PATH_ROOM], path[PATH_ROOM + 800];
	int remembered = 0;
	size_t length;
	if (set && *set)
	{
		if (snprintf(folder, size, "%s", set) >= (int)size)
		{
			result(FAILED, "The name of the folder with the game's files is too long. "
			"Move the folder nearer to the top of the drive.");
			return 0;
		}
	}
	else
	{
		snprintf(folder, size, "%s", own_folder(own, sizeof(own)) == 0 ? own : ".");
		snprintf(path, sizeof(path), "%s\\maps", folder);
		remembered = !is_folder(path) && remembered_copy(folder, size);
		if (!remembered && !is_folder(path))
		{
			result(NOT_CHECKED, saves_folder(folder, size) != SAVES_BESIDE ? "No folder with the game's files was "
				"given. The game asks for your copy at its first start; start this program again after that, and it looks at "
				"it. (Or drag the folder that holds the game's own maps folder onto this program now.)" :
				"No folder with the game's files was given. Drag the folder that holds the game's own maps "
				"folder onto this program to have it looked at.");
			return 0;
		}
	}
	length = strlen(folder);
	while (length > 3 && (folder[length - 1] == '\\' || folder[length - 1] == '/'))
		folder[--length] = 0;
	if (remembered && !is_folder(folder))
	{
		result(FAILED, "The folder with your copy of the game's files, which the last start used, is not there now. Is it on a "
			"stick or a drive that is unplugged? If you moved it, start the game: it asks for your copy again.");
		return 0;
	}
	/* default.xbe, which the game's own question asks for, stands for the folder it is in */
	if (is_file(folder) && length > 12 && strcasecmp(folder + length - 11, "default.xbe") == 0 &&
		(folder[length - 12] == '\\' || folder[length - 12] == '/'))
		folder[length - 12] = 0;
	if (!is_folder(folder))
	{
		result(FAILED, !is_file(folder) ? "The folder given for the game's files is not there, or may not be opened." :
			saves_folder(path, sizeof(path)) == SAVES_BESIDE ? "What was given as the folder with the game's files is a file. "
			"Give the folder that holds the maps folder; a disc image has to be unpacked into a folder first." :
			"What was given as the folder with the game's files is a file. The image of your disc is for halo2-port.exe: drop it "
			"there, and the game takes its files out of it once. This program looks at them after that, when you start it "
			"again.");
		return 0;
	}
	return 1;
}

/* the maps folder and the files in it. The answer: 1 when all is there, so that
   the game itself can look at it; 0 when something is amiss; -1 when there is no
   such folder */
static int look_at_maps(const char *folder)
{
	unsigned long away = 0, shut = 0, files = 0, map_files = 0, empty = 0;
	char path[PATH_ROOM + 800];
	struct dirent *entry;
	DIR *maps;
	size_t length;
	snprintf(path, sizeof(path), "%s\\maps", folder);
	maps = opendir(path);
	if (!maps)
	{
		result(FAILED, is_folder(path) ? "The maps folder may not be opened by this user." : maps_one_further_in(folder) ?
			"The folder given for the game's files holds no maps folder, but a folder in it does. Give that one." :
			"The folder given for the game's files holds no maps folder. Give the folder that holds it, not the maps folder "
			"itself.");
		return -1;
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
		result(FAILED, "The maps folder is empty. "
			"Copy the maps folder of your own copy of the game there, whole.");
	else if (!map_files)
		result(FAILED, "The maps folder holds files, but no map file. Copy the game's own maps folder again, whole.");
	else if (empty)
		result(FAILED, "%lu of the map files are empty: a copy may have stopped half way. Copy the maps folder again, whole.",
			empty);
	else if (shut)
		result(FAILED, "%lu of the files in the maps folder may not be opened by this user, or another program holds them. "
			"Copy the game's files to a folder of your own, such as one in Documents.",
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
	else
		return map_files && !empty && !shut && !away;
	return 0;
}

/* EXECUTABLE: what the game said of it (look_at_copy) */
static void look_at_executable(const char *folder, int executable)
{
	char path[PATH_ROOM + 800];
	snprintf(path, sizeof(path), "%s\\default.xbe", folder);
	if (is_file(path) && executable == EXECUTABLE_OTHER)
		result(FAILED, "Your copy of the game's executable (default.xbe) is not one that the game can use: it must be the console "
			"game's own, whole and unchanged. The menus work without it, and the game stops as a level or a match begins. Copy "
			"it again from your own copy of the game.");
	else if (is_file(path) && executable == EXECUTABLE_SHUT)
		result(FAILED, "Your copy of the game's executable (default.xbe) may not be opened by your account. The menus work without "
			"it, and the game stops as a level or a match begins. Give your account the right to read it, or copy it again.");
	else if (is_file(path))
		result(PASSED, "Your copy of the game's executable is beside the maps folder, for the first level.");
	else if (!port_setting("HALO2_PORT_XBE"))
		result(FAILED, "Your copy of the game's executable (default.xbe) is not beside the maps folder. The menus work without "
			"it, and the game stops as a level or a match begins: copy it there. The game's files must be the console's, "
			"not another edition's.");
}

static void part_data(void)
{
	char folder[PATH_ROOM];
	int whole;
	if (!choose_copy(folder, sizeof(folder)))
		return;
	whole = look_at_maps(folder);
	if (whole < 0)
		return;
	look_at_executable(folder, whole ? look_at_copy(folder) : EXECUTABLE_GOOD);
	look_at_films(folder);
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
		result(FAILED, "A file could not be written there (error %d). "
			"Copy the game's folder to a place of your own, such as Documents.", errno);
		return;
	}
	held = open(one, O_RDONLY);
	if (held < 0 || rename(two, one) != 0 || read(held, back, 5) != 5 || memcmp(back, "first", 5))
		result(FAILED, "A file could not be replaced while it is open (error %d). "
			"The game's saves may fail there: copy its folder to a disk inside the PC.", errno);
	else
		result(PASSED, "A file can be replaced while it is open.");
	if (held >= 0)
		close(held);
	held = open(one, O_RDONLY);
	if (held < 0 || unlink(one) != 0 || is_file(one))
		result(FAILED, "A file could not be deleted while it is open (error %d). "
			"The game's saves may fail there: copy its folder to a disk inside the PC.", errno);
	if (held >= 0)
		close(held);
	if (second_names(folder))
		result(FAILED, "The files' second names (port~...) stayed behind. "
			"With no game running they can be deleted.");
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
		result(FAILED, "%d of 200 small files could not be written, renamed or deleted (the last error %d): another program "
			"holds them. End programs that copy or sync the folder, or copy it to a place of your own. A virus scanner can do it "
			"too: leave that one on, and send this file when you ask for help.", failed, errno);
	else if (slowest > 250)
		result(TO_KNOW, "200 small files were written, but one took %ld ms: a virus scanner may be looking at each. That "
			"is no fault; the game may stand still for a moment when it saves.", slowest);
	else
		result(PASSED, "200 small files were written, renamed and deleted, none in more than %ld ms.", slowest);
	unlink(one);
	unlink(two);
}

/* how many bytes the game's copies of its maps have that are there already:
   two on z and four on n (port/runtime/drives.c) */
static uint64_t bytes_of_copies(const char *root)
{
	char path[PATH_ROOM + 40];
	struct stat status;
	uint64_t bytes = 0;
	int i;
	for (i = 0; i < 6; i++)
	{
		snprintf(path, sizeof(path), "%s\\%c\\cache%03d.map", root, i < 2 ? 'z' : 'n', i);
		if (stat(path, &status) == 0)
			bytes += (uint64_t)status.st_size;
	}
	return bytes;
}

/* the room the game's copies of its maps want, and the files of a disc's
   image when the player gives one, in MB */
#define COPIES_MB 1600
#define IMAGE_MB 5000

/* folder: a folder of the check's own in root, where the game's saves are */
static void look_at_drive(const char *folder, const char *root, int place)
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
		unsigned long free_mb = (unsigned long)(room.f_bavail >> 20), kept_mb = 0;
		char copy[PATH_ROOM];
		if (room.f_bavail >> 20 > 0xffffffffu)
			free_mb = 0xffffffffu;
		if (stands_in("small-disk"))
			free_mb = 900;
		if (stands_in("half-disk"))
			free_mb = 3000;
		/* the copies of earlier games have their room already */
		if (free_mb < COPIES_MB)
			kept_mb = (unsigned long)(bytes_of_copies(root) >> 20);
		if (free_mb + kept_mb < COPIES_MB)
			result(FAILED, "Only %lu MB are free there. The game keeps up to about 1,500 MB of copies. Make room first.", free_mb);
		else if (free_mb < COPIES_MB)
			result(PASSED, "%lu MB are free there, beside the game's copies that are there already.", free_mb);
		else
			result(PASSED, "There is room for the game's copies and saves (about 1,500 MB; %lu GB are free).", free_mb >> 10);
		if (place == SAVES_USERS && free_mb >= COPIES_MB && free_mb < COPIES_MB + IMAGE_MB &&
			!(getenv("HALO2_PORT_DRIVE_D") && *getenv("HALO2_PORT_DRIVE_D")) && !remembered_copy(copy, sizeof(copy)))
			result(TO_KNOW, "If you play from the image of your disc, its files are copied there too, once: that takes about "
				"5 GB more, and %lu MB are free. A folder with the disc's files is used where it is.", free_mb);
	}
}

/* Windows's protection of a user's own folders (Documents, Pictures, the
   desktop) against programs it does not know: whether it is on */
static int folders_protected(void)
{
	char text[32];
	return setting_at(1, "SOFTWARE\\Microsoft\\Windows Defender\\Windows Defender Exploit Guard\\Controlled Folder Access",
		"EnableControlledFolderAccess", 0, text, sizeof(text)) && !strcmp(text, "1");
}

#define PROTECTED_WORDS "Windows keeps programs from writing here: its protection of folders against ransomware is on, and it " \
	"covers Documents, Pictures and the desktop. Copy the game's folder to another place, such as a new folder on the drive C, " \
	"or allow the game's program in Windows's security settings."

/* the same for a folder among the user's own programs' data, where nothing
   keeps a program of the user's from writing as a rule */
#define USERS_WORDS "The game cannot write in \"halo2-port\" in your programs' data (type %%LOCALAPPDATA%% into the Explorer's " \
	"address line; error %d), so it can keep no saves there. Make an empty folder named drives beside halo2-port.exe: the game " \
	"then keeps them in that one."

/* the files' second names (port~...) an earlier game left: a game that
   ended by itself or was closed leaves none */
static unsigned long names_left(const char *folder, int depth)
{
	char path[PATH_ROOM + 300];
	DIR *list = depth < 12 ? opendir(folder) : NULL;
	struct dirent *entry;
	unsigned long count = 0;
	while (list && (entry = readdir(list)) != NULL)
	{
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		if (strcmp(entry->d_name, "port~saves.room") == 0)
			continue; /* room kept for one more save (files.c): there after every game */
		if (strncmp(entry->d_name, "port~", 5) == 0)
			count++;
		else if (snprintf(path, sizeof(path), "%s\\%s", folder, entry->d_name) < (int)sizeof(path) && is_folder(path))
			count += names_left(path, depth + 1);
	}
	if (list)
		closedir(list);
	return count;
}

/* the game's own folder, where the saves are elsewhere: the game keeps its log
   beside its program, and does not start where it cannot (launch_windows.c) */
static void look_at_own_folder(void)
{
	char own[PATH_ROOM], path[PATH_ROOM + 300];
	if (own_folder(own, sizeof(own)) != 0 || find_image(path, sizeof(path)) <= 0)
		return;
	snprintf(path, sizeof(path), "%s\\pc-check.tmp", own);
	if (put_file(path, "x") != 0)
		result(FAILED, folders_protected() ? PROTECTED_WORDS : "Windows does not let a program write into the game's own folder (as "
			"under Program Files), and the game does not start there, since it keeps its log beside its program. Copy the "
			"folder to a place of your own, such as Documents.");
	unlink(path);
}

static void part_drives(void)
{
	char root[PATH_ROOM], folder[PATH_ROOM + 40];
	const char *letters = GetACP() == 65001 ? LETTERS : PLAIN_LETTERS;
	DIR *list;
	struct dirent *entry;
	int was_there, seen = 0, kind = saves_folder(root, sizeof(root));
	if (kind < 0)
	{
		result(FAILED, "This folder's name is too long, or has letters this Windows does not give the game. Put the game's folder "
			"nearer to the top of the drive, in a folder with plain letters.");
		return;
	}
	if (port_settings_unusable())
		result(TO_KNOW, "The settings file, settings.txt, has lines that the game cannot use (%u of them): its own values count there. "
			"The game's log, log.txt, says of each what is wrong with it.", port_settings_unusable());
	if (kind == SAVES_BESIDE && (port_host_program_inside(L"OneDrive") ||
		port_host_program_inside(L"OneDriveConsumer") || port_host_program_inside(L"OneDriveCommercial")))
		result(TO_KNOW, "This folder is in a synced one (OneDrive). The game writes up to 1.5 GB into \"drives\" beside its program, "
			"which would all be sent to the net, and it cannot write a file while the sync holds it. Better copy the game's "
			"folder to a place that is not synced.");
	if (kind != SAVES_BESIDE)
		look_at_own_folder();
	was_there = is_folder(root);
	if (was_there)
	{
		unsigned long left = names_left(root, 0);
		if (left)
			result(FAILED, "%lu files with a name that begins with port~ are left from an earlier game, in %s: a game that "
				"was cut off (or one that runs now) leaves them, no other should. With no game running they can be deleted.",
				left, saves_words(kind));
		else
			result(PASSED, "Earlier games left no half-written files.");
	}
	if (!was_there && mkdir(root, 0777) != 0)
	{
		int no = errno;
		if (kind == SAVES_USERS)
			result(FAILED, USERS_WORDS, no);
		else if (folders_protected())
			result(FAILED, PROTECTED_WORDS);
		else if (no == EACCES || no == EPERM || no == EROFS)
			result(FAILED, "Windows does not let a program write here (as under Program Files), so the game could keep no saves. "
				"Copy the game's folder to a place of your own, such as Documents.");
		else
			result(FAILED, "The folder for saves and settings could not be made (error %d). "
			"Copy the game's folder to a place of your own, such as Documents.", no);
		return;
	}
	snprintf(folder, sizeof(folder), "%s\\%s", root, letters);
	if (!is_folder(folder) && mkdir(folder, 0777) != 0)
	{
		result(FAILED, kind == SAVES_USERS ? USERS_WORDS : folders_protected() ? PROTECTED_WORDS :
			errno == EACCES || errno == EPERM || errno == EROFS ?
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
		look_at_drive(folder, root, kind);
		if (rmdir(folder) != 0)
		{
			int no = errno;
			result(TO_KNOW, "The check's own folder, its name beginning with pc-check, could not be taken away (error %d): delete "
				"it by hand, in %s.", no, saves_words(kind));
		}
	}
	if (!was_there)
		rmdir(root);
}

static int run_part(const char *name, char *text, size_t size, unsigned long *status, int seconds);

/* ---- the lock on the saves, between two processes ---- */

static int lock_folder(char *folder, size_t size)
{
	char root[PATH_ROOM];
	if (saves_folder(root, sizeof(root)) < 0)
		return -1;
	return snprintf(folder, size, "%s\\pc-check lock", root) < (int)size ? 0 : -1;
}

/* the PC's own time in milliseconds, the same for every program on it */
static unsigned long pc_time(void)
{
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	return (unsigned long)now.tv_sec * 1000 + (unsigned long)(now.tv_nsec / 1000000);
}

/* the first copy: takes the lock, says so and since when, and is gone half a
   second later without letting go, as a copy ended from the task list is */
#define LOCK_HELD_MS 500
static void part_lock_holder(void)
{
	char folder[PATH_ROOM], line[40];
	intptr_t lock;
	if (lock_folder(folder, sizeof(folder)) != 0 || (!stands_in("no-lock") && port_host_folder_take(folder, &lock) != 1))
		exit(1);
	_write(1, line, (unsigned int)snprintf(line, sizeof(line), "held %lu.\n", pc_time()));
	pause_ms(LOCK_HELD_MS);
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
	int was_there, answer = 0, refused = 0, late = 0, turn;
	long waited = 0;
	memset(&holder, 0, sizeof(holder));
	if (saves_folder(root, sizeof(root)) < 0 || lock_folder(folder, sizeof(folder)) != 0)
		return;
	was_there = is_folder(root);
	if ((!was_there && mkdir(root, 0777) != 0) || (!is_folder(folder) && mkdir(folder, 0777) != 0))
	{
		result(NOT_CHECKED, "Two copies on one folder were not tried: the folder could not be made.");
		if (!was_there)
			rmdir(root);
		return;
	}
	/* A PC with much to do may look only when the other process is gone again:
	   the lock is free by then, and that shows nothing. So it is tried anew */
	for (turn = 0; turn < 3 && (!turn || late); turn++)
	{
		memset(&holder, 0, sizeof(holder));
		answer = refused = late = 0;
		if (pthread_create(&thread, NULL, run_holder, &holder) != 0)
			return;
		clock_gettime(CLOCK_MONOTONIC, &start);
		/* until the other process has it; then until it is gone */
		while (milliseconds_since(&start) < 10000 && !strstr(holder.text, "."))
			pause_ms(5);
		if (stands_in("busy"))
			pause_ms(2 * LOCK_HELD_MS);
		clock_gettime(CLOCK_MONOTONIC, &start);
		while (milliseconds_since(&start) < 5000 && (answer = port_host_folder_take(folder, &lock)) == 0)
		{
			refused = 1;
			pause_ms(1);
		}
		waited = milliseconds_since(&start);
		if (answer == 1)
		{
			const char *since = strstr(holder.text, "held ");
			late = !refused && since && pc_time() - strtoul(since + 5, NULL, 10) >= LOCK_HELD_MS;
			port_host_folder_let_go(lock);
		}
		pthread_join(thread, NULL);
	}
	if (!strstr(holder.text, "held"))
		result(FAILED, "The folder for the saves could not be locked (error %d), so two copies on it could make a save twice. "
			"Play with one copy of the game at a time, or copy its folder to a disk inside the PC.",
			errno);
	else if (late)
		result(NOT_CHECKED, "Whether two copies on one folder take turns was not seen: this PC had too much else to do. Start this "
			"program again when it has less.");
	else if (!refused)
		result(FAILED, "Two copies held the saves at once. "
			"Play with one copy of the game at a time.");
	else if (answer != 1)
		result(FAILED, "A copy that ended while it saved kept the saves locked for more than 5 s. "
			"After a game that was cut off, wait a minute before you start the next.");
	else if (second_names(folder))
		result(FAILED, "The lock's file (port~saves.lock) stayed behind. "
			"With no game running it can be deleted.");
	else
		result(PASSED, "Two copies on one folder take turns, and one that is ended while it saves lets the other go on (after %ld "
			"ms).", waited > LOCK_HELD_MS ? waited - LOCK_HELD_MS : 0);
	rmdir(folder);
	if (!was_there)
		rmdir(root);
}

/* 200 waits of a millisecond: how long they took, and the longest */
static long wait_often(long *worst)
{
	struct timespec start, from;
	long one;
	int i;
	*worst = 0;
	clock_gettime(CLOCK_MONOTONIC, &start);
	for (i = 0; i < 200; i++)
	{
		clock_gettime(CLOCK_MONOTONIC, &from);
		pause_ms(1);
		one = milliseconds_since(&from);
		if (one > *worst)
			*worst = one;
	}
	return milliseconds_since(&start);
}

struct port_power
{
	unsigned char plugged_in, kind, percent, saver;
	unsigned long left, whole;
};

static void part_clock(void)
{
	void *user = dlopen("user32.dll", RTLD_NOW), *kernel = dlopen("kernel32.dll", RTLD_NOW);
	void *(__stdcall *create)(unsigned long, const char *, const char *, unsigned long, int, int, int, int, void *, void *,
		void *, void *) = NULL;
	int (__stdcall *destroy)(void *) = NULL;
	int (__stdcall *power_of)(struct port_power *) = NULL;
	struct port_power power;
	void *window = NULL;
	long took, worst, hidden = 0;
	int tries;
	memset(&power, 0, sizeof(power));
	power.plugged_in = 1;
	if (kernel)
		*(void **)&power_of = dlsym(kernel, "GetSystemPowerStatus");
	if (power_of)
		power_of(&power);
	if (stands_in("saver"))
		power.saver = 1;
	if (power.saver == 1)
		result(TO_KNOW, "The battery saver is on, which slows the whole PC: plug it in, or switch the saver off, to play.");
	else if (!power.plugged_in)
		result(TO_KNOW, "This PC runs on its battery: many are slower then.");
	took = wait_often(&worst);
	if (took <= 600)
		result(PASSED, "Short waits are short: 200 waits of a millisecond took %ld ms, the longest %ld ms.", took, worst);
	else
		result(FAILED, "200 waits of a millisecond took %ld ms (up to 600 is right), the longest %ld ms: the game would run "
			"unevenly. End programs that keep the PC busy, take a notebook off its battery saver, and try again.", took, worst);
	/* the same with a window nobody sees, as the game's is while another
	   one covers it: Windows 11 then takes short waits from a program that
	   has not said it needs them (the start-up does, start.c) */
	if (user)
	{
		*(void **)&create = dlsym(user, "CreateWindowExA");
		*(void **)&destroy = dlsym(user, "DestroyWindow");
	}
	if (create)
		window = create(0, "STATIC", "", 0x80000000ul, 0, 0, 64, 64, NULL, NULL, NULL, NULL);
	if (!window)
	{
		result(NOT_CHECKED, "No window could be made, so the waits of a covered game were not looked at.");
		return;
	}
	pause_ms(300);
	/* a PC busy for a moment is no reason to speak: Windows's rule lengthens
	   every try, a burst of other work seldom three */
	for (tries = 0; tries < 3; tries++)
	{
		long once = wait_often(&worst) + (stands_in("covered") ? 2900 : 0);
		if (tries == 0 || once < hidden)
			hidden = once;
		if (hidden <= 600 || hidden <= took + took / 2)
			break;
		pause_ms(500);
	}
	if (destroy)
		destroy(window);
	if (hidden <= 600 || hidden <= took + took / 2)
		result(PASSED, "They stay short in a program whose window nobody sees (%ld ms).", hidden);
	else
		result(FAILED, "They get long in a program whose window nobody sees (%ld ms): the game would slow down while another "
			"window covers it. Keep the game's window in front while you play.", hidden);
}

/* ---- the text window ---- */

/* the port's program at Ctrl+C, in a console of its own that has no
   window: it sends itself one, and its end must come through exit */
static void at_the_end(void) { _write(1, "the end\n", 8); }

static void part_break_self(void)
{
	void *kernel = dlopen("kernel32.dll", RTLD_NOW);
	int (__stdcall *send)(unsigned long, unsigned long) = NULL;
	if (kernel)
		*(void **)&send = dlsym(kernel, "GenerateConsoleCtrlEvent");
	atexit(at_the_end);
	if (stands_in("abrupt")) /* as with no handler of the port's */
		TerminateProcess(GetCurrentProcess(), 0xc000013aul);
	if (send && !stands_in("deaf"))
		send(0, 0);
	pause_ms(6000);
	TerminateProcess(GetCurrentProcess(), STATUS_LET_GO);
}

static void part_break(void)
{
	char text[256];
	unsigned long status = 0;
	struct timespec start;
	long took;
	int answer;
	clock_gettime(CLOCK_MONOTONIC, &start);
	answer = run_part("break-self", text, sizeof(text), &status, 10);
	took = milliseconds_since(&start);
	if (answer == 0 && status == 0xc000013aul && strstr(text, "the end"))
		result(PASSED, "Ctrl+C in the text window ends a program of the port, after it has put its things away (%ld ms).", took);
	else
		result(FAILED, "Ctrl+C did not end a program of the port as it should (status %lx%s): close the game by its window.", status,
			answer == 0 && status == 0xc000013aul ? ", its things not put away" : "");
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
	const char *set = port_setting("PORT_PC_CHECK_GRAPHICS");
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
			"will, many times slower. "
			"Install the card's current driver, from the card's maker: it brings it.");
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
	const struct port_wave_calls *calls = port_host_wave_calls(port_setting("HALO2_PORT_SOUND_WINDOWS_LIBRARY"));
	void *device = NULL;
	struct timespec start;
	unsigned int answer, i, done = 0;
	long opened, took;
	if (!calls || !calls->output)
	{
		result(FAILED, "Windows's sound library cannot be used. The game plays without sound. "
			"Install Windows's updates and restart the PC.");
		return;
	}
	clock_gettime(CLOCK_MONOTONIC, &start);
	answer = calls->out_open(&device, PORT_WAVE_DEFAULT_DEVICE, &format, 0, 0, 0);
	opened = milliseconds_since(&start);
	if (answer == 2 || answer == 6)
	{
		result(FAILED, "This PC has no sound device now. The game runs without sound. "
			"Plug in or switch on a speaker or a headset, and it sounds within about two seconds.");
		return;
	}
	if (answer == 4)
	{
		result(FAILED, "Another program has the sound device to itself. The game stays silent until that "
			"program lets go: end it.");
		return;
	}
	if (answer || !device)
	{
		result(FAILED, "The sound device does not open for the game's sound (error %u). "
			"Choose another device in Windows's sound settings, or install this one's current driver.", answer);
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
		result(FAILED, "The sound device opened and then refused the sound (error %u): it may just have been switched off. "
			"Switch it on and try again.",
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

/* windows/pc_check_music.c */
const char *port_pc_check_music(void);

static void part_music(void)
{
	if (port_pc_check_music())
		result(FAILED, "The game's music will be silent: this Windows has no decoder for it, or the decoder does not start. On an "
			"edition with an N in its name, install the Media Feature Pack from the optional features in Windows's settings, on "
			"another one Windows's updates. Then restart the PC.");
	else
		result(PASSED, "Windows has its decoder for the game's music, and it starts.");
}

static void part_microphone(void)
{
	const char *set = port_setting("HALO2_PORT_SOUND_WINDOWS_LIBRARY");
	void *library = dlopen(set && *set ? set : "winmm.dll", RTLD_NOW);
	unsigned int (__stdcall *count_of)(void) = NULL;
	if (library)
		*(void **)&count_of = dlsym(library, "waveInGetNumDevs");
	if (count_of)
		result(TO_KNOW, "Microphones: %u (counted, not opened).", count_of());
	{
		/* Windows's switches for all of the PC, for the user, and for
		   programs that did not come from its store */
#define MICROPHONE "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone"
		char text[64];
		int known = 0, off = 0;
		static const struct { int of_pc; const char *key; } switches[] = {{1, MICROPHONE}, {0, MICROPHONE},
			{0, MICROPHONE "\\NonPackaged"}};
		size_t i;
		for (i = 0; i < sizeof(switches) / sizeof(switches[0]); i++)
			if (setting_at(switches[i].of_pc, switches[i].key, "Value", 0, text, sizeof(text)))
			{
				known++;
				off += !strcmp(text, "Deny");
			}
		if (off)
			result(FAILED, "The microphone is switched off for programs in Windows's privacy settings: the others in a network game "
				"would not hear you. Switch on \"let desktop apps access your microphone\" there. You hear them all the same.");
		else if (known)
			result(PASSED, "Windows's privacy settings let the game use a microphone.");
	}
}

/* the way out for a gamepad with buttons of its own numbers (gamepad_windows_maps.c, "Maps") */
#define MAP_LINE "a line for it in settings.txt, HALO2_PORT_GAMEPAD_MAP: the one for Windows in SDL's list of game controllers with " \
	PORT_MAP_DIGITS " in its first word."

/* the pads that Windows's gamepad library knows, by its calls in LIBRARY; how
   many. Each is asked for its motors with a speed of nothing: they stay still,
   and the gamepad has answered */
static unsigned long look_at_library_pads(void *library)
{
	unsigned long (__stdcall *state_of)(unsigned long, void *) = NULL;
	unsigned long (__stdcall *motors_of)(unsigned long, void *) = NULL;
	unsigned long (__stdcall *battery_of)(unsigned long, unsigned char, void *) = NULL;
	unsigned long state[8], port, found = 0, no_motors = 0, low = 0;
	*(void **)&state_of = dlsym(library, "XInputGetState");
	*(void **)&motors_of = dlsym(library, "XInputSetState");
	*(void **)&battery_of = dlsym(library, "XInputGetBatteryInformation");
	for (port = 0; port < 4; port++)
	{
		unsigned short still[2] = {0, 0};
		unsigned char battery[2] = {0, 0}; /* its kind and its level */
		if (state_of(port, state) != 0)
			continue;
		found++;
		no_motors += !motors_of || motors_of(port, still) != 0;
		low += battery_of && battery_of(port, 0, battery) == 0 && (battery[0] == 2 || battery[0] == 3) && battery[1] <= 1;
	}
	if (found)
	{
		result(PASSED, "Gamepads found: %lu.", found);
		if (no_motors)
			result(FAILED, "%lu of them did not take a speed for the motors: they will not rumble. "
			"Plug them in again, or charge them.", no_motors);
		if (low)
			result(TO_KNOW, "The battery is low in %lu of them.", low);
	}
	return found;
}

/* the gamepads that Nintendo's Joy-Con among these pads make, two halves each,
   and a word about a half that is alone */
static int pairs_of_halves(const struct port_host_pad *pads, int count)
{
	int left = 0, right = 0, grip = 0, pairs, k;
	for (k = 0; k < count; k++)
	{
		left += pads[k].model == PORT_HOST_JOY_CON_LEFT;
		right += pads[k].model == PORT_HOST_JOY_CON_RIGHT;
		grip += pads[k].model == PORT_HOST_JOY_CON_GRIP;
	}
	pairs = left < right ? left : right;
	if (left != right)
		result(TO_KNOW, "Halves of a gamepad without their other half: %d. The left and the right half play as one gamepad, so connect "
			"both.", left + right - 2 * pairs);
	if (grip)
		result(TO_KNOW, "A charging grip for the two halves of a gamepad is plugged in. The game plays with it once both sit in it.");
	return pairs;
}

/* the pads that the game reads by their own reports, KNOWN of each kind.
   BESIDE: there is an Xbox pad too */
static void tell_report_pads(const int known[PORT_HOST_PAD_KINDS], int beside)
{
	static const struct { const char *one, *all; } kinds[PORT_HOST_PAD_KINDS] = {
		[PORT_HOST_PAD_PLAYSTATION] = {"PlayStation gamepad", "PlayStation gamepads"},
		[PORT_HOST_PAD_SWITCH] = {"Switch Pro Controller", "Switch Pro Controllers"},
		[PORT_HOST_PAD_JOY_CON] = {"gamepad in two halves", "Gamepads in two halves"}};
	int k;
	for (k = 1; k < PORT_HOST_PAD_KINDS; k++)
	{
		if (known[k] && beside)
			result(TO_KNOW, "A %s is plugged in too. It may be the same one as the Xbox pad, shown to Windows twice. If it "
				"is another, it plays from the first button that you press on it.", kinds[k].one);
		else if (known[k])
			result(PASSED, "%s found: %d. The game reads them and drives their motors.", kinds[k].all, known[k]);
	}
}

/* the pads that the library does not know: those that the game reads by their own
   reports, those it has a list of buttons for, and the others. FOUND: how many it knows */
static void look_at_other_pads(void *library, unsigned long found)
{
	struct port_host_pad pads[PORT_HOST_PADS];
	int listed = port_host_other_gamepads(library, pads, PORT_HOST_PADS);
	unsigned long model = 0, mapped = 0; /* the first that nobody knows, and the first with a list of its buttons */
	int others = 0, by_reports = 0, known[PORT_HOST_PAD_KINDS] = {0}, k;
	listed = listed < PORT_HOST_PADS ? listed : PORT_HOST_PADS;
	for (k = 0; k < listed; k++)
	{
		if (port_host_report_pad(pads[k].model))
		{
			known[port_host_report_pad(pads[k].model)]++;
			by_reports++;
		}
		else if (port_joypad_mapped(pads[k].model))
			mapped = mapped ? mapped : pads[k].model;
		else
		{
			model = model ? model : pads[k].model;
			others++;
		}
	}
	known[PORT_HOST_PAD_JOY_CON] = pairs_of_halves(pads, listed);
	tell_report_pads(known, found != 0);
	if (mapped)
		result(PASSED, "Windows%s has a gamepad that its gamepad library does not know (%04lx:%04lx), and the game was given a list of its "
			"buttons: it plays, and does not rumble.%s", found ? " also" : "", mapped >> 16, mapped & 0xffff, found ? " If a program "
			"shows the same pad to Windows as an Xbox pad, the game takes only one of the two." : "");
	if (others && (found || mapped || by_reports))
		result(TO_KNOW, "Windows also has %d gamepad%s or joystick%s that neither its gamepad library nor the game knows (%04lx:%04lx). The "
			"game cannot use %s as it is, unless a program already shows it to Windows as an Xbox pad, or you give the game " MAP_LINE,
			others, others > 1 ? "s" : "", others > 1 ? "s" : "", model >> 16, model & 0xffff, others > 1 ? "one" : "it",
			PORT_MAP_DIGITS_OF(model >> 16, model & 0xffff));
	else if (others)
	{
		result(FAILED, "A gamepad or joystick is plugged in (%04lx:%04lx) that neither Windows's gamepad library nor the game knows: the game "
			"cannot use it as it is. Play with the keyboard and the mouse or with an Xbox pad, or start a program that shows this pad "
			"to Windows as an Xbox pad, or give the game " MAP_LINE, model >> 16, model & 0xffff,
			PORT_MAP_DIGITS_OF(model >> 16, model & 0xffff));
		needless(9);
	}
	else if (!found && !mapped && !by_reports)
	{
		result(NOT_CHECKED, "No gamepad is plugged in or switched on. The keyboard and the mouse play too. To have a gamepad looked "
			"at, plug it in and start this again.");
		needless(9);
	}
}

static void part_gamepads(void)
{
	static const char *const names[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"};
	const char *set = port_setting("HALO2_PORT_GAMEPAD_LIBRARY");
	void *library = NULL;
	size_t i;
	if (set && *set)
		library = dlopen(set, RTLD_NOW);
	else
		for (i = 0; !library && i < sizeof(names) / sizeof(names[0]); i++)
			library = dlopen(names[i], RTLD_NOW);
	if (!library || !dlsym(library, "XInputGetState"))
	{
		result(FAILED, "Windows's gamepad library is not here: gamepads will not work. The keyboard and the "
			"mouse do. Install Windows's updates to get it back.");
		return;
	}
	look_at_other_pads(set && *set ? library : NULL, look_at_library_pads(library));
}

/* ---- the keyboards ---- */

/* whether a keyboard layout has letters behind the right alt key, and
   whether it is one whose text goes through a window of its own */
static void part_keyboards(void)
{
	static const port_wide signs[] = L"@{[]}\\~|#\x20ac";
	void *user = dlopen("user32.dll", RTLD_NOW);
	int (__stdcall *list)(int, void **) = NULL;
	short (__stdcall *key_of)(port_wide, void *) = NULL;
	void *layouts[32];
	int count = 0, i, letters = 0, written = 0;
	size_t k;
	if (user)
	{
		*(void **)&list = dlsym(user, "GetKeyboardLayoutList");
		*(void **)&key_of = dlsym(user, "VkKeyScanExW");
	}
	if (list && key_of)
		count = list(32, layouts);
	for (i = 0; i < count && i < 32; i++)
	{
		unsigned int language = (unsigned int)(uintptr_t)layouts[i] & 0x3ff;
		int behind = 0;
		for (k = 0; signs[k]; k++)
		{
			short key = key_of(signs[k], layouts[i]);
			behind |= key != -1 && (key & 0x600) == 0x600; /* with ctrl and alt */
		}
		letters += behind;
		written += language == 0x04 || language == 0x11 || language == 0x12;
	}
	if (stands_in("german"))
		letters = 1;
	if (stands_in("japanese"))
		written = 1;
	if (count <= 0 && !letters && !written)
		return;
	if (letters)
		result(TO_KNOW, "A keyboard layout of this PC has signs behind the right alt key: please try item 22 of the list for you.");
	if (written)
		result(TO_KNOW, "A keyboard layout of this PC writes in a window of its own (Chinese, Japanese or Korean): please try item 22 "
			"of the list for you.");
	if (!letters && !written)
	{
		result(PASSED, "The keyboard layouts have no key that means two things to the game.");
		needless(22);
	}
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
int PORT_NET_CALL port_net_bind(int s, const struct port_net_address *address) { return port_net_host_bind(s, address, 0); }

/* a card's broadcast address and the best card's own, as online_host.c works
   them out: which card is the best is the shared header's rule */
void port_net_card_broadcast(struct port_net_card *card, int broadcasts)
{
	static const unsigned char zeros[4];
	int k;
	if (!memcmp(card->mask, zeros, 4) || card->mask[3] >= 254)
		broadcasts = 0;
	for (k = 0; k < 4; k++)
		card->broadcast[k] = broadcasts ? (unsigned char)(card->address[k] | ~card->mask[k]) : 0;
}

int port_net_host_scan(unsigned char *address)
{
	static const unsigned char zeros[4];
	struct port_net_card cards[PORT_NET_CARDS_MAX];
	unsigned char way_out[4];
	int i, worth, best = 0, count = port_net_host_cards(cards, PORT_NET_CARDS_MAX);
	int has_way_out = count > 0 && !port_net_host_way_out(way_out);
	for (i = 0; i < count; i++)
	{
		worth = port_net_interface_worth(cards[i].address, memcmp(cards[i].broadcast, zeros, 4) != 0,
			has_way_out && !memcmp(cards[i].address, way_out, 4));
		if (worth > best)
		{
			best = worth;
			memcpy(address, cards[i].address, 4);
		}
	}
	return best ? 0 : -1;
}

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

/* a network of this PC, as the system lists them (only the places used
   here have names) */
struct port_adapter
{
	struct port_adapter *next;
	unsigned long unused;
	char name[260], words[132];
	unsigned long key_size;
	unsigned char key[8];
	unsigned long index, kind, automatic;
	void *now;
	void *more_addresses;
	char address[16], mask[16];
	unsigned long context;
	unsigned char rest[640 - 468];
};

/* how many networks the PC is on, and whether the one with this address is
   a tunnel (a provider's or an office's private way through the net) */
static int networks(const unsigned char *own, int *tunnel)
{
	static struct port_adapter list[32];
	static const char *const tunnels[] = {"TAP-", "VPN", "WireGuard", "Wintun", "Tunnel"};
	const char *fault = port_setting("PORT_PC_CHECK_NETWORK");
	void *library = dlopen("iphlpapi.dll", RTLD_NOW);
	unsigned long (__stdcall *list_of)(struct port_adapter *, unsigned long *) = NULL, size = sizeof(list);
	struct port_adapter *at;
	char text[16];
	int count = 0;
	size_t i;
	*tunnel = 0;
	snprintf(text, sizeof(text), "%u.%u.%u.%u", own[0], own[1], own[2], own[3]);
	if (fault && (!strcmp(fault, "two") || !strcmp(fault, "tunnel")))
	{
		/* the test's PC */
		memset(list, 0, sizeof(list));
		list[0].next = &list[1];
		snprintf(list[0].address, 16, "%s", text);
		snprintf(list[0].words, sizeof(list[0].words), !strcmp(fault, "two") ? "A network card" : "Somebody's VPN card");
		snprintf(list[1].address, 16, "203.0.113.56");
	}
	else
	{
		if (library)
			*(void **)&list_of = dlsym(library, "GetAdaptersInfo");
		if (!list_of || list_of(list, &size) != 0)
			return 0;
	}
	for (at = list; at; at = at->next)
	{
		if (!at->address[0] || !strcmp(at->address, "0.0.0.0"))
			continue;
		count++;
		if (strcmp(at->address, text))
			continue;
		*tunnel = at->kind == 131 || at->kind == 23 || at->kind == 53;
		for (i = 0; i < sizeof(tunnels) / sizeof(tunnels[0]); i++)
			*tunnel |= holds(at->words, tunnels[i]);
	}
	return count;
}

/* Windows's firewall's rules for the game's program, for what comes in:
   after a "no" to its question there is one that refuses, and it does not
   ask again */
static void look_at_firewall(void)
{
	static const char *const key = "SYSTEM\\CurrentControlSet\\Services\\SharedAccess\\Parameters\\FirewallPolicy\\FirewallRules";
	static char rule[SETTING_ROOM * 2];
	char image[PATH_ROOM + 300], word[PATH_ROOM + 310];
	unsigned long i, rules = 0;
	int allowed = 0, refused = 0;
	if (find_image(image, sizeof(image)) <= 0)
		return;
	snprintf(word, sizeof(word), "|App=%s|", image);
	for (i = 0; i < 20000 && setting_at(1, key, NULL, i, rule, sizeof(rule)); i++)
	{
		rules++;
		if (!holds(rule, word) || !strstr(rule, "|Active=TRUE|") || !strstr(rule, "|Dir=In|"))
			continue;
		allowed |= strstr(rule, "|Action=Allow|") != NULL;
		refused |= strstr(rule, "|Action=Block|") != NULL;
	}
	if (refused)
		result(FAILED, "Windows's firewall keeps other PCs and consoles from the game, as after a \"no\" to its question, and does not "
			"ask again. In the firewall's settings, allow the game's program on private networks.");
	else if (allowed)
		result(PASSED, "Windows's firewall lets the game's program take part in network games.");
	else if (rules)
		result(TO_KNOW, "Windows's firewall has no rule for the game's program yet. It asks at the first system link game: allow "
			"private networks there.");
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
		result(FAILED, "No port for this PC alone could be had (error %d). "
			"Restart the PC and try again: until then system link games cannot be played.", port_net_host_last_detail());
		return;
	}
	if (port_net_bind(second, &here) == 0)
		result(FAILED, "Two programs got the same port, so a second copy of the game would take the first one's packets. "
			"Run one copy of the game at a time.");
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
		result(FAILED, "Packets do not arrive even inside this PC (error %d): a firewall may stop them. "
			"Allow the game's program in it.",
			port_net_host_last_detail());
	else if (bad)
		result(FAILED, "The system told the game of packets another copy no longer took (%d times): a network game could end when "
			"one copy does. Run one copy of the game at a time.", bad);
	else
		result(PASSED, "Packets arrive inside this PC, also after another copy has gone.");
	port_net_host_close(a);
	port_net_host_close(b);
}

/* the address the game takes for system link by itself */
static void look_at_networks(void)
{
	unsigned char own[4];
	int count, tunnel;
	if (port_net_host_scan(own) != 0)
	{
		result(FAILED, "This PC is on no network now, so no system link game can be found. Plug in the cable or switch the wireless "
			"on. The rest of the game does not need it.");
		return;
	}
	if (own[0] == 169 && own[1] == 254)
		result(FAILED, "This PC is on a network that gave it no address: only PCs in the same state are found. Look at the router "
			"or the cable.");
	else if (own[0] == 10 || (own[0] == 172 && (own[1] & 0xf0) == 16) || (own[0] == 192 && own[1] == 168))
		result(PASSED, "This PC is on a home network.");
	else
		result(TO_KNOW, "This PC is on a network that is not a home network's usual kind (a tunnel, or straight on the net): system "
			"link games on your own network may not be found while it is on.");
	count = networks(own, &tunnel);
	if (tunnel)
		result(TO_KNOW, "The way out of this PC is a tunnel (a VPN). The game looks for others on your own network too, but some of "
			"these programs let nothing else through. If no system link game shows, end it, or see item 16 of the list for you.");
	else if (count > 1)
		result(TO_KNOW, "This PC is on %d networks at once (a virtual machine's count too); the game looks for others on all of them. "
			"Item 16 of the list for you says what to do when it finds none.", count);
	else if (count == 1)
		needless(16);
}

/* whether this PC has an address on one of its networks: only then can a
   socket be opened on it (at any free port, and nothing is sent) */
static int is_ours(const unsigned char *own)
{
	struct port_net_address address;
	int s, held;
	loopback(&address, 0);
	if (own[0] == 127 || (s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM)) < 0)
		return 0;
	memcpy(address.address, own, 4);
	held = port_net_bind(s, &address) == 0;
	port_net_host_close(s);
	return held;
}

/* the one that the player chose (PORT_ONLINE_ADDRESS) */
static void look_at_address(const char *chosen)
{
	unsigned char own[4];
	if (!strcmp(chosen, "off"))
		result(TO_KNOW, "System link is switched off, by the line PORT_ONLINE_ADDRESS = off in settings.txt. To play it, put a # in "
			"front of that line.");
	else if (!port_net_host_ipv4(chosen, own) || !is_ours(own))
		result(FAILED, "This PC does not have the address that PORT_ONLINE_ADDRESS in settings.txt names, so no system link game can "
			"be found. Write its present one there (ipconfig in a command prompt shows it as IPv4 Address), or put a # in front of "
			"the line, and the game chooses.");
	else
	{
		result(PASSED, "This PC has the address that PORT_ONLINE_ADDRESS in settings.txt names for system link.");
		needless(16);
	}
}

/* whether PORT_ONLINE_PORT_BASE names a base, by the game's own rule
   (port/online/online_host.c): a number whose ports are all ports */
static int port_base_named(unsigned int *base)
{
	const char *set = port_setting("PORT_ONLINE_PORT_BASE");
	char *end;
	unsigned long value;
	if (!set || !*set)
		return 0;
	value = strtoul(set, &end, 10);
	if (*end || value > PORT_NET_PORT_BASE_MOST)
		return 0;
	*base = (unsigned int)value;
	return 1;
}

static void part_network(void)
{
	const char *fault = port_setting("PORT_PC_CHECK_NETWORK");
	const char *chosen = port_setting("PORT_ONLINE_ADDRESS");
	unsigned int base = PORT_NET_PORT_BASE_DEFAULT, other;
	int named = port_base_named(&base);
	int s, held;
	if (fault && !strcmp(fault, "none"))
		port_net_host_stand_in("WSAIoctl", (void *)no_networks, &real_control);
	if (fault && !strcmp(fault, "refused"))
		port_net_host_stand_in("socket", (void *)no_socket, NULL);
	s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	if (s < 0)
	{
		result(FAILED, "Windows gives the game no network (error %d), so system link games cannot be "
			"played. The rest of the game does not need it. Restart the PC to play them.", port_net_host_last_detail());
		return;
	}
	port_net_host_close(s);
	if (chosen)
		look_at_address(chosen);
	else
		look_at_networks();
	look_at_firewall();
	held = ports_held(base + 1000, base + 1006);
	/* with no base named the game takes the first of its sets of ports that
	   is free */
	for (other = 1; held > 0 && !named && other < PORT_NET_PORT_BASES; other++)
		if (!ports_held(base + other * PORT_NET_PORT_BASE_STEP + 1000, base + other * PORT_NET_PORT_BASE_STEP + 1006))
			break;
	if (held > 0 && !named && other < PORT_NET_PORT_BASES)
		result(TO_KNOW, "%d of the 7 ports the game takes first (%u to %u) are held by another program, or by a copy of the game "
			"that is running. The game takes %u to %u instead, so system link works all the same.", held, base + 1000, base + 1006,
			base + other * PORT_NET_PORT_BASE_STEP + 1000, base + other * PORT_NET_PORT_BASE_STEP + 1006);
	else if (held > 0)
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
	else if (displays == 1)
		needless(17);
	if (metric(0x1000) || stands_in("remote"))
		result(TO_KNOW, "This is a remote desktop: please try item 21 of the list for you.");
	else
		needless(21);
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
	{"start", NULL, "1", 90, part_start},
	{"last", "The last game", "1, 11, 15", 30, part_last},
	{"data", "Your copy of the game's files", "10", 120, part_data},
	{"drives", "The folder for saves and settings", "2, 3, 4, 5", 120, part_drives},
	{"lock", NULL, "23", 60, part_lock},
	{"clock", "Keeping time", "6", 60, part_clock},
	{"break", "The text window", "8", 40, part_break},
	{"graphics", "The graphics card", "", 60, part_graphics},
	{"sound", "Sound", "11, 12, 13", 40, part_sound},
	{"music", NULL, "", 30, part_music},
	{"microphone", NULL, "", 30, part_microphone},
	{"gamepads", "Gamepads and keyboards", "9, 22", 30, part_gamepads},
	{"keyboards", NULL, "", 30, part_keyboards},
	{"network", "Network", "14, 15, 16", 60, part_network},
	{"displays", "Displays", "17, 21", 30, part_displays},
	/* parts of a part */
	{"lock-holder", "", "", 10, part_lock_holder},
	{"break-self", "", "", 10, part_break_self},
};
#define PARTS (sizeof(parts) / sizeof(parts[0]))
#define SHOWN_PARTS (PARTS - 2)

static int part_seconds(const struct part *part)
{
	const char *set = port_setting("PORT_PC_CHECK_SECONDS");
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
	size_t length, used = 0, i, plain = 0;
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
	if (CreateProcessW(program, line, NULL, NULL, 1, strcmp(name, "break-self") ? 0 : NO_WINDOW, NULL, NULL, &start, &process))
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
	/* the part's lines end in Windows's way; the report has its own */
	for (i = 0; i < used; i++)
		if (text[i] != '\r')
			text[plain++] = text[i];
	text[plain] = 0;
	return answer;
}

/* ---- the text ---- */

static char report[65536], wrong[32768], aloud[16384];
static size_t report_used, wrong_used, aloud_used;
static unsigned long counts[4]; /* passed, not passed, to know, not checked */
/* the items of the list for a person this PC does not need, a bit each */
static unsigned long spared;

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

/* the words for the window alone (ALOUD), in lines of 96 letters where the
   folders' names leave it: no name is cut in two */
static void add_aloud(const char *text)
{
	size_t at = 0, word;
	add(aloud, sizeof(aloud), &aloud_used, "\n");
	for (; *text; text += word)
	{
		char part[2400];
		while (*text == ' ')
			text++;
		word = up_to(text, " ");
		if (word >= sizeof(part))
			word = sizeof(part) - 1;
		snprintf(part, sizeof(part), "%s%.*s", !at ? "  " : at + 1 + word > 96 ? "\n  " : " ", (int)word, text);
		at = !at || at + 1 + word > 96 ? 2 + word : at + 1 + word;
		add(aloud, sizeof(aloud), &aloud_used, part);
	}
	add(aloud, sizeof(aloud), &aloud_used, "\n");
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
		if (!strncmp(at, RESULT_MARK, sizeof(RESULT_MARK) - 1) && strlen(at) > sizeof(RESULT_MARK) + 1 &&
			at[sizeof(RESULT_MARK) - 1] == NEEDLESS)
			spared |= 1ul << (atoi(at + sizeof(RESULT_MARK) + 1) & 31);
		else if (!strncmp(at, RESULT_MARK, sizeof(RESULT_MARK) - 1) && at[sizeof(RESULT_MARK) - 1] == ALOUD)
			add_aloud(at + sizeof(RESULT_MARK) + 1);
		else if (!strncmp(at, RESULT_MARK, sizeof(RESULT_MARK) - 1) && strlen(at) > sizeof(RESULT_MARK) + 1 &&
			at[sizeof(RESULT_MARK) - 1] != AGAIN)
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

/* the starts in which a place was taken at first (AGAIN): how many, the
   most new starts one of them made, and by what in the first of them */
static struct
{
	int starts, most;
	char who[120];
} taken_at_first;

static void note_again(const char *text)
{
	const char *at = strstr(text, RESULT_MARK), *who, *end;
	int times;
	for (; at; at = strstr(at + 1, RESULT_MARK))
	{
		const char *kind = at + sizeof(RESULT_MARK) - 1;
		if (kind[0] != AGAIN || kind[1] != ' ')
			continue;
		times = atoi(kind + 2);
		who = strchr(kind + 2, ' ');
		end = strchr(kind, '\n');
		if (!taken_at_first.starts++ && who && end > who)
			snprintf(taken_at_first.who, sizeof(taken_at_first.who), "%.*s", (int)(end - who - 1), who + 1);
		if (times > taken_at_first.most)
			taken_at_first.most = times;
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
	char line[500];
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
		note_again(starts[i].text);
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
	if (!taken_at_first.starts)
		return;
	snprintf(line, sizeof(line), "In %d of the 10 something was in one of these places first (%s), and the program started again "
		"by itself until it had them, %d time%s at most. The game does the same, so there is nothing to do.", taken_at_first.starts,
		taken_at_first.who, taken_at_first.most, taken_at_first.most == 1 ? "" : "s");
	tell(TO_KNOW, line);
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

/* the check's text alone, or with the logs and the rest (report.c) */
static int write_text_file(const char *path, int whole)
{
	char own[PATH_ROOM], image[PATH_ROOM + 300];
	if (!whole)
		return write_report(path);
	if (own_folder(own, sizeof(own)) != 0)
		*own = 0;
	find_image(image, sizeof(image));
	return port_report_write(path, own, image, report);
}

/* the console's window is this program's alone, as after a double click: it
   would close with the last line unread. (A program that has its places by
   a new start is two processes: the first one waits for this one.) */
static void wait_for_enter(void)
{
	unsigned long list[4], own = 1;
	char key;
	int count, i, held = 1;
	const struct port_host_place *places = port_host_places(&count);
	for (i = 0; i < count; i++)
		held &= places[i].held;
	if (held && port_host_places_again(NULL))
		own = 2;
	if (GetConsoleProcessList(list, 4) != own)
		return;
	printf("\nPress Enter to close this window.");
	fflush(stdout);
	_read(0, &key, 1);
}

/* a line of the text file that the screen shows too */
static void say(const char *text)
{
	add(report, sizeof(report), &report_used, text);
	fputs(text, stdout);
	fflush(stdout);
}

/* what this program knows and its parts, each a program of its own, are to know:
   where the settings file is, whose values are in the environment by now, and
   the folder that was dropped onto this program */
static void settings_for_the_parts(const char *copy)
{
	static char file[PATH_ROOM + 64], data[PATH_ROOM + 32];
	_putenv("HALO2_PORT_FILE_FIRST=");
	if (!port_setting("HALO2_PORT_SETTINGS_FILE") && *port_settings_file())
	{
		snprintf(file, sizeof(file), "HALO2_PORT_SETTINGS_FILE=%s", port_settings_file());
		_putenv(file);
	}
	if (copy)
	{
		snprintf(data, sizeof(data), "HALO2_PORT_DRIVE_D=%s", copy);
		_putenv(data);
	}
}

static void say_what_this_is(void)
{
	static const char *const stand_ins[] = {"HALO2_PORT_SOUND_WINDOWS_LIBRARY", "HALO2_PORT_SOUND_MUSIC_LIBRARY", "HALO2_PORT_GAMEPAD_LIBRARY",
		"PORT_PC_CHECK_GRAPHICS", "PORT_PC_CHECK_NETWORK", "PORT_PC_CHECK_SECONDS", "PORT_PC_CHECK_REGISTRY",
		"PORT_PC_CHECK_PC"};
	size_t i;
	say("What check-pc.exe found on this PC, for the game's port (text form 1)\n\n"
		"This file holds no name of a user or of this PC, no network address, no folder's name and\n"
		"nothing out of the game's files, so it can be sent as it is. The numbers in brackets are\n"
		"those of the list in port/README.md.\n");
	for (i = 0; i < sizeof(stand_ins) / sizeof(stand_ins[0]); i++)
		if (port_setting(stand_ins[i]))
		{
			say("\nA test of the check itself: a part of this PC was replaced by a stand-in.\n");
			return;
		}
}

static void run_parts(void)
{
	static char text[16384];
	unsigned long status;
	char line[300];
	size_t i;
	for (i = 0; i < SHOWN_PARTS; i++)
	{
		int answer;
		if (parts[i].heading)
		{
			snprintf(line, sizeof(line), *parts[i].items ? "\n%s [%s]\n" : "\n%s\n", parts[i].heading, parts[i].items);
			say(line);
		}
		answer = run_part(parts[i].name, text, sizeof(text), &status, part_seconds(&parts[i]));
		note_again(text); /* (tell_part cuts the text up) */
		tell_part(&parts[i], text, answer, status);
		if (!strcmp(parts[i].name, "memory"))
			ten_starts(&parts[i], answer == 0 && status == 0);
	}
}

static void say_in_short(void)
{
	char line[300];
	snprintf(line, sizeof(line), "\nIn short: %lu passed, %lu did not pass, %lu to know, %lu not checked.\n", counts[0], counts[1],
		counts[2], counts[3]);
	say(line);
	if (counts[1])
	{
		say("What did not pass:\n");
		say(wrong);
	}
	if (spared)
	{
		int length = snprintf(line, sizeof(line), "Of the list for you, by-hand.txt, these have nothing to show on this PC now:"), n;
		const char *between = " ";
		for (n = 1; n < 32; n++)
			if (spared >> n & 1)
			{
				length += snprintf(line + length, sizeof(line) - length, "%s%d", between, n);
				between = ", ";
			}
		say(line);
		say(".\n");
	}
}

/* the text into its file, NAME, beside this program or else in the temporary
   folder, and where it is: 0 when it could be written to neither. WHOLE: with
   the logs, the settings and the build (make-report.cmd) */
static int write_and_say_where(const char *name, int whole)
{
	const char *temporary = getenv("TEMP");
	char folder[PATH_ROOM], path[PATH_ROOM + 32];
	int beside = 0, in_temporary = 0;
	if (own_folder(folder, sizeof(folder)) == 0)
	{
		snprintf(path, sizeof(path), "%s\\%s", folder, name);
		beside = write_text_file(path, whole) == 0;
	}
	if (!beside && temporary && *temporary && snprintf(path, sizeof(path), "%s\\%s", temporary, name) < (int)sizeof(path))
		in_temporary = write_text_file(path, whole) == 0;
	if (whole && (beside || in_temporary))
		printf("\nAll of this, the last two games' logs, your settings and the build are in the file report.txt,\n%s.\n"
			"Your name, your folders, network addresses and serial numbers were left out. Open it and read it, if\n"
			"you like, before you send it. That is the file to send.\n", beside ? "beside this program" :
			"in your temporary folder (this program's own folder cannot be written to): type %TEMP% in the\n"
			"Explorer's address line to get there");
	else
		printf(beside ? "\nAll of this is in the file %s, beside this program. That is the file to send.\n" :
			in_temporary ? "\nAll of this is in the file %s in your temporary folder (this program's own folder cannot be\n"
				"written to): type %%TEMP%% in the Explorer's address line to get there. That is the file to send.\n" :
			"\nThe text file, %s, could not be written, neither beside this program nor in the temporary folder.\n", name);
	fflush(stdout);
	return beside || in_temporary;
}

/* for the window alone: what a person can look at, how to play, and what is
   wrong with the player's copy of the game */
static void say_what_comes_next(void)
{
	char folder[PATH_ROOM], path[PATH_ROOM + 300];
	printf("What only a person can see is listed in by-hand.txt, a line for each.\n");
	if (own_folder(folder, sizeof(folder)) == 0 && find_image(path, sizeof(path)) > 0)
		printf(start_file_makes_drives(folder) ?
			"\n%s\ndrag the folder that holds the game's own maps folder onto play.cmd, beside this program.\n%s" :
			"\n%s\ndouble-click halo2-port.exe, beside this program. The first time it asks for your copy of the game.\n%s",
			counts[1] ? "To play, first put right what did not pass, where you can. Then" : "To play,",
			"At the game's title press Escape (the gamepad's start button). Then the arrow keys move,\n"
			"Enter chooses (A) and Backspace goes back (B). A new profile's name is picked on the\n"
			"screen's own keyboard; Escape there takes the name offered.\n");
	fflush(stdout);
	if (aloud_used)
	{
		/* (the names in it are in the program's own letters, UTF-8) */
		if (GetACP() == 65001)
			SetConsoleOutputCP(65001);
		printf("\nWhat is wrong with your copy of the game's files (this part is not in pc-check.txt):\n%s", aloud);
		fflush(stdout);
	}
}

int __cdecl main(int count, char **words)
{
	const int whole = count > 1 && !strcmp(words[1], "--report");
	const char *copy = count > 1 + whole ? words[1 + whole] : NULL;
	int written;
	if (count == 3 && !strcmp(words[1], "--part"))
		return do_part(words[2]);
	if (whole)
	{
		char own[PATH_ROOM], saves[PATH_ROOM];
		if (own_folder(own, sizeof(own)) != 0)
			*own = 0;
		if (saves_folder(saves, sizeof(saves)) < 0)
			*saves = 0;
		port_report_begin(own, saves);
	}
	settings_for_the_parts(copy);
	say_what_this_is();
	run_parts();
	say_in_short();
	written = write_and_say_where(whole ? "report.txt" : "pc-check.txt", whole);
	if (!whole)
		say_what_comes_next();
	wait_for_enter();
	return !written ? 2 : counts[1] && !whole ? 1 : 0;
}

#elif defined(PORT_PC_CHECK_GAME)

/* the test's game: what the check starts in the place of the game's
   program. PORT_PC_CHECK_PC has "game-fault" (it ends at a fault),
   "game-stuck" (it does not end), "game-second" (the second start ends
   at a fault: a file beside it counts them), or "game-map", "game-xbe" and
   "game-shut" (it finds a map cut short, an executable that is not the
   game's, or one it may not open); without the settings the
   check must give it ends with a status of its own. Like an older program of
   the port's it makes a folder for the disc where the saves are */
int __cdecl main(int count, char **words)
{
	const char *how = port_setting("PORT_PC_CHECK_PC"), *look = port_setting("HALO2_PORT_DATA_CHECK"), *window = port_setting("HALO2_PORT_WINDOW");
	const char *mark = port_setting("PORT_PC_CHECK_MARK"), *root = port_setting("HALO2_PORT_ROOT");
	char folder[1200];
	(void)count;
	(void)words;
	if (!look || strcmp(look, "1") || !window || strcmp(window, "0") || !port_setting("HALO2_PORT_WINDOWS_SECONDS") || !root ||
		!port_setting("HALO2_PORT_DRIVE_D"))
		return 9;
	mkdir(root, 0777);
	snprintf(folder, sizeof(folder), "%s\\d", root);
	mkdir(folder, 0777);
	if (how && strstr(how, "game-stuck"))
		for (;;)
			;
	if (how && strstr(how, "game-second") && mark)
	{
		int file = open(mark, O_WRONLY | O_CREAT | O_EXCL, 0666);
		if (file < 0)
			*(volatile int *)4 = 1;
		close(file);
	}
	if (how && strstr(how, "game-fault"))
		*(volatile int *)4 = 1;
	if (how && strstr(how, "game-map"))
		fprintf(stderr, "port link: game data: the file %s\\maps\\one.map is cut short: 5 of its 9 bytes are "
			"there. Copy it again.\n", getenv("HALO2_PORT_DRIVE_D"));
	if (how && strstr(how, "game-xbe"))
		fprintf(stderr, "port link: game data: the game's executable, default.xbe, is not one this program can read. Copy it "
			"again.\n");
	if (how && strstr(how, "game-shut"))
		fprintf(stderr, "port link: game data: the game's executable, default.xbe, cannot be opened. Copy it again.\n");
	if (how && (strstr(how, "game-map") || strstr(how, "game-xbe") || strstr(how, "game-shut")))
		return 1;
	return 1; /* something is wrong with the made files, which is no fault of the start's */
}

#elif defined(PORT_PC_CHECK_PAD)

/* the test's gamepad library: one gamepad in the first place.
   PORT_PC_CHECK_PC has "pad-still" (its motors take no speed), "pad-low"
   (its battery is low), "pad-none" (there is none), and words of listed_pads
   (Windows has these pads too, which the library does not present) */
static int pad_has(const char *word) { return port_setting("PORT_PC_CHECK_PC") && strstr(port_setting("PORT_PC_CHECK_PC"), word); }

unsigned long __stdcall stand_in_state(unsigned long port, void *state)
{
	if (port || pad_has("pad-none"))
		return 1167;
	memset(state, 0, 16);
	return 0;
}

/* Windows's own list of input devices */
static const struct
{
	const char *word, *name;
	unsigned long maker, model;
} listed_pads[] = {
	/* one that nobody knows, and one that the case gives a list of buttons for */
	{"pad-other", "\\\\?\\HID#VID_1234&PID_5678#1", 0x1234, 0x5678},
	{"pad-mapped", "\\\\?\\HID#VID_1234&PID_5679#2", 0x1234, 0x5679},
	/* those that the game reads by their own reports */
	{"pad-playstation", "\\\\?\\HID#VID_054C&PID_0CE6#3", 0x054c, 0x0ce6},
	{"pad-switch", "\\\\?\\HID#VID_057E&PID_2009#4", 0x057e, 0x2009},
	{"pad-left-half", "\\\\?\\HID#VID_057E&PID_2006#5", 0x057e, 0x2006},
	{"pad-right-half", "\\\\?\\HID#VID_057E&PID_2007#6", 0x057e, 0x2007},
	{"pad-grip", "\\\\?\\HID#VID_057E&PID_200E#7", 0x057e, 0x200e}};
#define LISTED_PADS (sizeof(listed_pads) / sizeof(listed_pads[0]))

unsigned int __stdcall stand_in_devices(void **list, unsigned int *count, unsigned int size)
{
	unsigned int have = 0, i;
	for (i = 0; i < LISTED_PADS; i++)
	{
		if (!pad_has(listed_pads[i].word))
			continue;
		if (*count <= have || size != 8)
			return (unsigned int)-1;
		list[2 * have] = (void *)(i + 1);
		list[2 * have++ + 1] = (void *)2; /* neither a mouse nor a keyboard */
	}
	return have;
}

unsigned int __stdcall stand_in_device(void *device, unsigned int what, void *data, unsigned int *size)
{
	const unsigned int which = (unsigned int)device - 1;
	unsigned long told[8] = {sizeof(told), 2, 0, 0, 0x100, 5ul << 16 | 1};
	unsigned int length = sizeof(told);
	const void *from = told;
	if (which >= LISTED_PADS)
		return (unsigned int)-1;
	told[2] = listed_pads[which].maker;
	told[3] = listed_pads[which].model;
	if (what == 0x20000007)
	{
		from = listed_pads[which].name;
		length = (unsigned int)strlen(from) + 1;
	}
	if (*size < length)
		return (unsigned int)-1;
	memcpy(data, from, length);
	return length;
}

unsigned long __stdcall stand_in_motors(unsigned long port, void *speeds)
{
	const unsigned short *two = speeds;
	return port || pad_has("pad-still") || two[0] || two[1] ? 1167 : 0;
}

unsigned long __stdcall stand_in_battery(unsigned long port, unsigned char kind, void *answer)
{
	unsigned char *battery = answer;
	battery[0] = 2;
	battery[1] = pad_has("pad-low") ? 0 : 3;
	return port || kind ? 1167 : 0;
}

#elif defined(PORT_PC_CHECK_SITS)

/* linked into the test's own check-pc.exe beside the rest: what another
   program does that puts something of its own into this one. Before the
   program's first instruction (a thread-local callback) it maps the file
   PORT_PC_CHECK_SITS names in the graphics memory's second place, or as
   far as that is free. (Wine loads a library nowhere above 2 GB, so it is
   the file and not a library.) With a "*" after the name no new start
   helps: the program is told that it has made them all. With a "+" nothing
   is mapped, and the program is told that a library of that name made it
   start again */
static void __stdcall stand_in_sits(void *image, unsigned long reason, void *unused)
{
	const char *set = port_setting("PORT_PC_CHECK_SITS"), *name;
	void *(__stdcall *make)(void *, void *, unsigned long, unsigned long, unsigned long, const char *) = NULL;
	void *(__stdcall *view)(void *, unsigned long, unsigned long, unsigned long, size_t, void *) = NULL;
	void *kernel = dlopen("kernel32.dll", RTLD_NOW), *mapping = NULL;
	char path[1200], told[1300];
	size_t length = set ? strlen(set) : 0;
	int file, kind;
	(void)image;
	(void)unused;
	if (reason != 1 || !length || length >= sizeof(path) || port_setting("HALO2_PORT_START_AGAIN"))
		return;
	kind = set[length - 1];
	snprintf(path, sizeof(path), "%.*s", (int)(length - (kind == '*' || kind == '+')), set);
	name = strrchr(path, '\\') ? strrchr(path, '\\') + 1 : path;
	if (kind == '+')
	{
		snprintf(told, sizeof(told), "HALO2_PORT_START_AGAIN=1 the library %s sits there", name);
		_putenv(told);
		return;
	}
	*(void **)&make = dlsym(kernel, "CreateFileMappingA");
	*(void **)&view = dlsym(kernel, "MapViewOfFileEx");
	file = open(path, O_RDONLY);
	if (file >= 0 && make && view)
		mapping = make((void *)_get_osfhandle(file), NULL, 2, 0, 0, NULL);
	if (mapping)
		view(mapping, 4, 0, 0, 0, (void *)0xf3800000u);
	if (kind == '*')
		_putenv("HALO2_PORT_START_AGAIN=20 other memory of the program sits there");
}
#pragma section(".CRT$XLC", read)
__declspec(allocate(".CRT$XLC")) __attribute__((used)) void (__stdcall *const stand_in_sits_first)(void *, unsigned long, void *) =
	stand_in_sits;

#else /* PORT_PC_CHECK_STAND_IN */

/* the test's graphics loader: PORT_PC_CHECK_CARD is "crash" or "hang" (in
   the first call), "software" (the processor alone), or a graphics card's
   name to give */
PORT_VKAPI VkResult stand_in_create(const VkInstanceCreateInfo *info, const void *unused, VkInstance *instance)
{
	const char *card = port_setting("PORT_PC_CHECK_CARD");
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

/* the test's decoder of the films, both of its files */
const void *__cdecl stand_in_decoder(const char *name) { return strncmp(name, "bink", 4) == 0 ? name : NULL; }

PORT_VKAPI void stand_in_properties(VkPhysicalDevice device, port_vk_physical_device_properties *properties)
{
	const char *card = port_setting("PORT_PC_CHECK_CARD");
	size_t i;
	(void)device;
	properties->deviceType = card && !strcmp(card, "software") ? 4 : 2;
	for (i = 0; card && card[i] && i + 1 < sizeof(properties->deviceName); i++)
		properties->deviceName[i] = card[i];
	properties->deviceName[i] = 0;
}

#endif
