/* port/runtime/windows/pc_check_base.c supplies the functions that the parts of check-pc.exe share.
   Start with result to see how a part sends its findings. The next sections cover names safe to
   print in the report, the game's folders and read-only access to the Windows registry.
   pc_check.h declares the shared functions. */

#include "pc_check.h"
#include "../disc_files.h"

/* ---- results ---- */

/* the C library's call that formats a va_list, for result */
int __cdecl _vsnprintf(char *buffer, size_t size, const char *format, va_list values);

/* Writes a part's result to its pipe as one line: RESULT_MARK, KIND, a space
   and the text. A text that does not fit the line is cut. */
void result(char kind, const char *format, ...)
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

void needless(int item) { result(NEEDLESS, "%d", item); }

/* whether the test has put something in the place of a part of this PC:
   PORT_PC_CHECK_PC holds words with a space between them */
int stands_in(const char *word)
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

long milliseconds_since(const struct timespec *start)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long)((now.tv_sec - start->tv_sec) * 1000 + (now.tv_nsec - start->tv_nsec) / 1000000);
}

void pause_ms(long milliseconds)
{
	struct timespec wait;
	wait.tv_sec = milliseconds / 1000;
	wait.tv_nsec = milliseconds % 1000 * 1000000;
	nanosleep(&wait, NULL);
}

/* ---- names from outside ---- */

/* wide text's plain letters; another letter becomes 0x7f, which
   outside_words turns into a space */
void narrow(char *to, size_t size, const port_wide *from)
{
	size_t i;
	for (i = 0; from[i] && i + 1 < size; i++)
		to[i] = from[i] < 0x7f ? (char)from[i] : 0x7f;
	to[i] = 0;
}

char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

/* whether text holds a name, large and small letters alike */
int holds(const char *text, const char *name)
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

/* whether text holds four numbers with dots between them, as a network address has */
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
const char *outside_words(char *to, size_t size, const char *from)
{
	static const char *const settings[] = {"USERNAME", "COMPUTERNAME", "USERDOMAIN"};
	const char *profile = getenv("USERPROFILE"), *last;
	port_wide wide[64];
	unsigned long length = 64;
	char computer[64];
	size_t i, out = 0;
	int bad = strchr(from, '\\') || strchr(from, '/') || strchr(from, ':') || strchr(from, '@') || holds_address(from);
	for (i = 0; i < sizeof(settings) / sizeof(settings[0]); i++)
	{
		const char *name = getenv(settings[i]);
		if (name && holds(from, name))
			bad = 1;
	}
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

/* Writes the folder containing this program in the character encoding the game uses.
   The startup manifest selects UTF-8 on Windows 10 version 1903 and later.
   Returns 0 on success or -1 if the path cannot be read, does not fit or contains
   a character the encoding cannot represent. */
int own_folder(char *folder, size_t size)
{
	port_wide wide[1024];
	unsigned long length = GetModuleFileNameW(NULL, wide, 1024);
	char *end;
	int lost = 0;
	if (!length || length >= 1024 ||
		!WideCharToMultiByte(0, 0, wide, -1, folder, (int)size, NULL, GetACP() == UTF_8 ? NULL : &lost) || lost)
		return -1;
	for (end = folder + strlen(folder); end > folder && *end != '\\' && *end != '/'; end--)
		;
	*end = 0;
	return 0;
}

/* Returns the path to settings.txt in the saves folder the game uses when a player starts it.
   Returns NULL if HALO2_PORT_ROOT is set or the path cannot be built. The runtime then
   chooses the path itself. It reads the file before main. The individual checks report
   their findings, including problems with the file. */
const char *__cdecl port_settings_place(void)
{
	static char path[PATH_ROOM + 32];
	char folder[PATH_ROOM];
	return !port_setting("HALO2_PORT_ROOT") && saves_folder(folder, sizeof(folder)) >= 0 &&
		snprintf(path, sizeof(path), "%s\\settings.txt", folder) < (int)sizeof(path) ? path : NULL;
}

/* Whether a path names a folder; is_file below: whether it names a file.
   Both ask port_disc_look, which also knows paths inside the image of a disc,
   since the player's copy can be one (port/runtime/disc_files.h). */
int is_folder(const char *path)
{
	struct port_disc_status status;
	return port_disc_look(path, &status) == 0 && status.is_folder;
}

int is_file(const char *path)
{
	struct port_disc_status status;
	return port_disc_look(path, &status) == 0 && status.is_file;
}

int port_root_folder(char *folder, size_t size); /* port/runtime/paths.c */

/* Writes the saves folder path and returns the source of that path.
   SAVES_NAMED means HALO2_PORT_ROOT, SAVES_BESIDE means drives beside the program
   and SAVES_USERS means the user's application data folder. If Windows cannot
   supply it, the runtime falls back to the program's folder or the current folder.
   Returns -1 if the path cannot be obtained, is too long or contains a character
   the process cannot represent. */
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

/* Describes the saves folder without naming the player, in words that fit after "in". */
const char *saves_words(int kind)
{
	return kind == SAVES_BESIDE ? "\"drives\" beside the game's program" : kind == SAVES_USERS ?
		"\"halo2-port\" in your programs' data (type %LOCALAPPDATA% into the Explorer's address line)" :
		kind == SAVES_NAMED ? "the folder that HALO2_PORT_ROOT names" : "its folder for saves and settings";
}

/* the copy the program wrote down beside the saves
   (port/link/first_start.c): 1, or 0 when there is none */
int remembered_copy(char *folder, size_t size)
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

unsigned long attributes(const char *path)
{
	port_wide wide[PORT_HOST_WIDE_SIZE];
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return NOT_THERE;
	return GetFileAttributesW(wide);
}

/* Finds the game's program beside this one: halo2-port.exe, or else an
   image-LIBRARY.exe, the name that port/link.py gives a Windows program.
   (An older build's file may lie beside the newer one.) Returns 1, 0 when
   there is none, or -1 when the folder cannot be listed. */
int find_image(char *image, size_t size)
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

/* Return true if Windows may have to fetch a synced file when it is opened or read. */
int on_the_net(unsigned long marks)
{
	enum
	{
		FILE_ATTRIBUTE_OFFLINE = 0x1000,
		FILE_ATTRIBUTE_RECALL_ON_OPEN = 0x40000,
		FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS = 0x400000
	};
	return marks != NOT_THERE &&
		(marks & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS)) != 0;
}

/* ---- Windows's settings (the registry, read only) ---- */

#define HKEY_LOCAL_MACHINE ((void *)(uintptr_t)0x80000002u)
#define HKEY_CURRENT_USER ((void *)(uintptr_t)0x80000001u)
enum { ERROR_MORE_DATA = 234 };
enum { KEY_READ = 0x20019, KEY_WOW64_64KEY = 0x0100 };
enum { REG_SZ = 1, REG_EXPAND_SZ = 2, REG_DWORD = 4 };

struct settings_calls
{
	long (__stdcall *open)(void *root, const port_wide *key, unsigned long options, unsigned long access, void **opened);
	long (__stdcall *value)(void *key, const port_wide *name, unsigned long *unused, unsigned long *kind, void *data,
		unsigned long *size);
	long (__stdcall *each)(void *key, unsigned long index, port_wide *name, unsigned long *name_size, unsigned long *unused,
		unsigned long *kind, void *data, unsigned long *size);
	long (__stdcall *close)(void *key);
};

/* Returns the registry's calls, or NULL if one of them cannot be found.
   They are looked up at the first use. */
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
	void *root = of_pc ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER, *opened = NULL;
	widen(wide, 300, key);
	return calls->open(root, wide, 0, KEY_READ | KEY_WOW64_64KEY, &opened) == 0 ? opened : NULL;
}

/* a value as text: words in narrow's letters, a number in decimal */
static void value_text(char *text, size_t size, unsigned long kind, const void *data, unsigned long bytes)
{
	port_wide wide[SETTING_ROOM];
	*text = 0;
	if (kind == REG_DWORD && bytes >= sizeof(unsigned long))
		snprintf(text, size, "%lu", *(const unsigned long *)data);
	else if (kind == REG_SZ || kind == REG_EXPAND_SZ)
	{
		if (bytes > sizeof(wide) - sizeof(wide[0]))
			bytes = sizeof(wide) - sizeof(wide[0]);
		memcpy(wide, data, bytes);
		wide[bytes / sizeof(wide[0])] = 0;
		narrow(text, size, wide);
	}
}

/* Reads a registry value into text. If name is NULL, reads the value at index.
   Otherwise reads the named value and ignores index.
   Returns 1 on success and 0 on failure or past the last value. When reading by
   index, a value too large for the registry buffer also returns 1 with empty text,
   so the caller can continue to the next value.
   The open key is identified by the key pointer and of_pc. Use a separate
   string for each key and keep its contents unchanged between calls. */
int setting_at(int of_pc, const char *key, const char *name, unsigned long index, char *text, size_t size)
{
	static unsigned char data[SETTING_ROOM * 2];
	static const char *opened_name;
	static int opened_of_pc;
	static void *opened;
	const char *file_name = port_setting("PORT_PC_CHECK_REGISTRY");
	const struct settings_calls *calls;
	unsigned long bytes = sizeof(data), kind = 0, letters = 512;
	port_wide wide[512];
	long answer;
	*text = 0;
	if (file_name && *file_name)
	{
		/* The test's file in place of the registry. Each line is HKCU|key|name|text or HKLM|key|name|text in UTF-8.
		   The text is made wide first, so value_text gets its letters as Windows gives them. */
		static char line[SETTING_ROOM];
		static port_wide letters_of_line[SETTING_ROOM];
		char start[400];
		FILE *file = fopen(file_name, "rb");
		int found = 0;
		snprintf(start, sizeof(start), "%s|%s|", of_pc ? "HKLM" : "HKCU", key);
		while (file && !found && fgets(line, sizeof(line), file))
		{
			char *at = line + strlen(start), *end;
			line[strcspn(line, "\r\n")] = 0;
			if (strncmp(line, start, strlen(start)) != 0 || !(end = strchr(at, '|')))
				continue;
			*end = 0;
			if (name ? strcmp(at, name) != 0 : index-- != 0)
				continue;
			bytes = (unsigned long)MultiByteToWideChar(UTF_8, 0, end + 1, -1, letters_of_line, SETTING_ROOM) * sizeof(port_wide);
			value_text(text, size, REG_SZ, letters_of_line, bytes);
			found = 1;
		}
		if (file)
			fclose(file);
		return found;
	}
	calls = settings();
	if (!calls)
		return 0;
	/* the same key stays open from one value to the next. The PC and the user can have one of the same name */
	if (opened_name != key || opened_of_pc != of_pc)
	{
		if (opened)
			calls->close(opened);
		opened = open_key(calls, of_pc, key);
		opened_name = key;
		opened_of_pc = of_pc;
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
	/* ERROR_MORE_DATA means the value exists but does not fit. When listing values,
	   skip its contents so the caller can still reach later firewall rules. */
	return answer == 0 || (!name && answer == ERROR_MORE_DATA);
}
