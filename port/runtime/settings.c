/* port/runtime/settings.c reads, checks and writes the player's settings.txt.
   It covers files, display, sound, gamepads, keys, networking and the log.
   Settings for tests and development belong in the environment alone.

   The file lives beside the saves (port_root_folder), where each user can
   edit it and keep it across upgrades. HALO2_PORT_SETTINGS_FILE names another
   file in the environment. Set it to 0 to disable the file. HALO2_PORT_ROOT
   inside the file moves the saves without moving the settings file. In that
   case port_settings_give also puts the file's path into
   HALO2_PORT_SETTINGS_FILE, so that a program started by this one reads the
   same file.

   Each line sets NAME = value for a name under GROUP in settings_table.h.
   - Ignore surrounding spaces and tabs and one pair of matching quotes
     around the value. Keep quotes inside the value.
   - A leading # marks a comment. A # inside a value is part of it.
   - The last assignment wins. An empty or invalid value clears an earlier
     assignment to the same name.
   - Read UTF-8 with or without a byte order mark, or UTF-16 with one.
     Lines end in LF, CRLF or CR.
   - Resolve relative paths beside the settings file. On Linux, ~ and ~/
     refer to the home folder.

   A nonempty environment value takes precedence over the file, then the
   built-in default applies. The file overrides choices the launcher lists
   in HALO2_PORT_FILE_FIRST. It also overrides HALO2_PORT_DRIVE_D=ask,
   which leaves the choice of folder open (port/link/first_start.c).

   At startup port_settings_load puts the chosen file values into the
   environment. It runs before the game starts other threads. The launchers
   check some environment settings first.
   The loader adds the names of settings supplied by the file to HALO2_PORT_FILE_FIRST so a restart
   can still tell where they came from. If the file moves the saves, its own
   path goes into HALO2_PORT_SETTINGS_FILE. port_settings_say reports errors
   once logging is ready. It prints up to 20 errors and counts the rest, and
   it warns if a different settings.txt lies beside the program.
   settings.py, linux/play.sh and linux/check-pc.sh also read the player's file.

   port_settings_differing and port_setting_shown decide what a log or a
   report may show of the settings. They normally hide addresses and file
   and folder names for settings the table identifies as taking them.
   A value that matches a whole alternative at its first occurrence in the
   table's list is shown as written.

   Once the game has its folders to itself, port_settings_start creates
   a file of commented defaults if the file is missing, empty or all zeros.
   The last mark in the file identifies the list of setting names. Only
   when that list changes does the game append missing settings. It leaves
   existing lines alone and never appends to an unmarked file.

   Its parts, which no other file includes:
     settings_text.h     a text that grows (struct port_text), the file's
                         bytes as text, and its lines
     settings_values.h   whether a value is one the table allows, and the
                         words that tell a player what it allows
     settings_written.h  the file the game makes, and what it adds to it */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "save_files.h"
#include "host_settings.h"

/* ---- the table ---- */

enum { PORT_ROW_GROUP, PORT_ROW_VARIABLES, PORT_ROW_OUTSIDE, PORT_ROW_WORDS, PORT_ROW_SETTING };

struct port_setting_row
{
	int kind;
	const char *text; /* a group's title, a row's words, a setting's name */
	const char *takes, *usual;
};

#define GROUP(title, folders) {PORT_ROW_GROUP, title, NULL, NULL},
#define GROUP_VARIABLES(title, folders) {PORT_ROW_VARIABLES, title, NULL, NULL},
#define GROUP_OUTSIDE(title, folders) {PORT_ROW_OUTSIDE, title, NULL, NULL},
#define ROW(words) {PORT_ROW_WORDS, words, NULL, NULL},
#define SETTING(name, takes, usual) {PORT_ROW_SETTING, name, takes, usual},
static const struct port_setting_row port_setting_rows[] = {
#include "settings_table.h"
};
#undef GROUP
#undef GROUP_VARIABLES
#undef GROUP_OUTSIDE
#undef ROW
#undef SETTING
#define PORT_SETTING_ROWS (sizeof(port_setting_rows) / sizeof(port_setting_rows[0]))

/* Returns true while a scan from row zero can continue through the settings
   allowed in the file. Stop at the first environment-only group or the end
   of the table. This test does not look back at earlier group headings. */
static int port_row_of_file(size_t row)
{
	return row < PORT_SETTING_ROWS && port_setting_rows[row].kind != PORT_ROW_VARIABLES &&
		port_setting_rows[row].kind != PORT_ROW_OUTSIDE;
}

#define PORT_DRIVE_SETTING "HALO2_PORT_DRIVE_"

/* a setting's row, and whether it may stand in the file; NULL for a name
   nobody knows. The drives' letters are all one row, but for those that have
   their own */
static const struct port_setting_row *port_setting_row(const char *name, int *in_file)
{
	const struct port_setting_row *drive = NULL;
	const size_t begins = sizeof(PORT_DRIVE_SETTING) - 1;
	size_t i;
	*in_file = 1;
	for (i = 0; i < PORT_SETTING_ROWS; i++)
	{
		const struct port_setting_row *row = &port_setting_rows[i];
		if (row->kind == PORT_ROW_VARIABLES || row->kind == PORT_ROW_OUTSIDE)
			*in_file = 0;
		else if (row->kind == PORT_ROW_GROUP)
			*in_file = 1;
		if (row->kind != PORT_ROW_SETTING)
			continue;
		if (strcmp(row->text, name) == 0)
			return row;
		if (strncmp(row->text, PORT_DRIVE_SETTING, begins) == 0)
			drive = row;
	}
	*in_file = 1;
	return strncmp(name, PORT_DRIVE_SETTING, begins) == 0 && name[begins] >= 'A' && name[begins] <= 'Z' &&
		!name[begins + 1] ? drive : NULL;
}

#define PORT_SETTINGS_NAME "settings.txt"

/* Path chosen at load time. An empty path disables reading and writing. */
static char port_settings_path[1024];

#include "settings_text.h"
#include "settings_values.h"

/* ---- what was wrong with the file ---- */

#define PORT_COMPLAINTS 20
static char *port_complaints[PORT_COMPLAINTS];
static unsigned port_complaint_count, port_complaint_all; /* since port_settings_say, and in total */

/* Keeps a message for port_settings_say about line NUMBER of the file, or
   about the whole file if NUMBER is 0. Past PORT_COMPLAINTS it only counts. */
static void port_complain(int number, const char *words)
{
	struct port_text text = {NULL, 0, 0, 0};
	char line[32];
	port_complaint_all++;
	if (port_complaint_count++ >= PORT_COMPLAINTS)
		return;
	port_text_put(&text, "port runtime: settings: ");
	port_text_put(&text, port_settings_path);
	if (number)
	{
		snprintf(line, sizeof(line), ", line %d", number);
		port_text_put(&text, line);
	}
	port_text_put(&text, ": ");
	port_text_put(&text, words);
	port_text_put(&text, "\n");
	if (!text.failed)
		port_complaints[port_complaint_count - 1] = text.data;
}

/* ---- a settings file beside the program ---- */

/* the name that a settings file beside the program has; -1 when it cannot be told */
static int port_settings_beside_path(char *path, size_t size)
{
	size_t length;
	if (port_host_program_folder(path, size) != 0)
		return -1;
	length = strlen(path);
	return (size_t)snprintf(path + length, size - length, "/%s", PORT_SETTINGS_NAME) < size - length ? 0 : -1;
}

/* whether two names are one file's: on Windows by the whole names, as stat
   gives a file no number of its own there */
static int port_is_one_file(const char *path, const char *other)
{
#ifdef _WIN32
	char first[1024], second[1024];
	return _fullpath(first, path, sizeof(first)) && _fullpath(second, other, sizeof(second)) && strcasecmp(first, second) == 0;
#else
	struct stat first, second;
	return stat(path, &first) == 0 && stat(other, &second) == 0 && first.st_dev == second.st_dev && first.st_ino == second.st_ino;
#endif
}

int port_settings_beside(void)
{
	char path[sizeof(port_settings_path)];
	struct stat status;
	return port_settings_path[0] && port_settings_beside_path(path, sizeof(path)) == 0 && stat(path, &status) == 0 &&
		!port_is_one_file(path, port_settings_path);
}

/* ---- the values ---- */

struct port_setting_value
{
	struct port_setting_value *next;
	char *value; /* NULL means this line clears the setting. */
	char name[1];
};

/* Keeps the file's recognized assignments in reverse order after loading.
   port_settings_give uses the first entry for each name. A NULL value
   clears earlier assignments. When reporting the source of a value,
   port_settings_from skips NULL entries and can find an earlier assignment. */
static struct port_setting_value *port_file_values;

static struct port_setting_value *port_value_new(const char *name, size_t length, const char *value)
{
	struct port_setting_value *entry = (struct port_setting_value *)calloc(1, sizeof(*entry) + length);
	if (!entry)
		return NULL;
	memcpy(entry->name, name, length);
	entry->value = value ? strdup(value) : NULL;
	return entry;
}

#define PORT_FILE_FIRST "HALO2_PORT_FILE_FIRST"
#define PORT_SETTINGS_FILE "HALO2_PORT_SETTINGS_FILE"

/* Checks for a whole name in a list, a table entry or the settings file.
   Any character outside A-Z, 0-9 and underscore separates names. */
static int port_names_have(const char *list, const char *name)
{
	const size_t length = strlen(name);
	const char *at;
	for (at = list; at && (at = strstr(at, name)) != NULL; at += length)
		if ((at == list || !port_is_name(at[-1])) && !port_is_name(at[length]))
			return 1;
	return 0;
}

/* Mark HALO2_PORT_FILE_FIRST after printing the errors. If the program
   restarts to reserve its memory (memory.c), it skips the same errors. */
#define PORT_SAID "said"

void port_settings_say(void)
{
	const char *before = port_setting(PORT_FILE_FIRST);
	const int again = port_names_have(before, PORT_SAID), beside = port_settings_beside();
	struct port_text names = {NULL, 0, 0, 0};
	unsigned i;
	for (i = 0; i < port_complaint_count && i < PORT_COMPLAINTS; i++)
	{
		if (port_complaints[i] && !again)
			fputs(port_complaints[i], stderr);
		free(port_complaints[i]);
		port_complaints[i] = NULL;
	}
	if (port_complaint_count > PORT_COMPLAINTS && !again)
		fprintf(stderr, "port runtime: settings: %u more lines of that file cannot be used\n",
			port_complaint_count - PORT_COMPLAINTS);
	if (beside && !again)
		fprintf(stderr, "port runtime: settings: %s: the game reads this file, and not the settings.txt beside its program. "
			"Put your lines into this one\n", port_settings_path);
	if ((port_complaint_count || beside) && !again)
	{
		fflush(stderr);
		port_text_put(&names, before ? before : "");
		port_text_put(&names, before ? " " PORT_SAID : PORT_SAID);
		if (!names.failed)
			setenv(PORT_FILE_FIRST, names.data, 1);
		free(names.data);
	}
	port_complaint_count = 0;
	/* HALO2_PORT_DATA_CHECK=settings asks for the settings too */
	const char *check = port_setting("HALO2_PORT_DATA_CHECK");
	if (check && strcmp(check, "settings") == 0)
		port_settings_tell();
}

/* Returns the source to show in a settings report.
   An environment value takes precedence unless PORT_FILE_FIRST lists
   the name. Otherwise any assignment with a value counts as coming
   from the file, even if a later line clears it. port_settings_give
   uses only the last assignment when loading the setting. */
enum port_setting_from port_settings_from(const char *name)
{
	const struct port_setting_value *entry;
	const int given = port_setting(name) != NULL;
	if (given && !port_names_have(port_setting(PORT_FILE_FIRST), name))
		return PORT_SETTING_ENVIRONMENT;
	for (entry = port_file_values; entry; entry = entry->next)
		if (strcmp(entry->name, name) == 0 && entry->value)
			return PORT_SETTING_FILE;
	return given ? PORT_SETTING_START_FILE : PORT_SETTING_USUAL;
}

const char *port_settings_file(void)
{
	return port_settings_path;
}

unsigned port_settings_unusable(void)
{
	return port_complaint_all;
}

static int port_takes_address(const struct port_setting_row *row)
{
	return strstr(row->takes, "address") != NULL; /* one, or several */
}

/* Returns the value a report may show. Show the value as written if its
   first occurrence in the table's list of alternatives fills a whole
   alternative. Otherwise, hide addresses and the player's file and folder
   names. Show free text only if it contains just digits, colons, commas,
   x or s. Other settings may also show plain words. */
static const char *port_value_shown(const struct port_setting_row *row, const char *value)
{
	const int file = port_names_have(row->takes, "file"), folder = port_names_have(row->takes, "folder");
	const char *word = strstr(row->takes, value);
	const size_t length = strlen(value);
	/* the letters it may have to be shown. (10s is a number of seconds) */
	const char *plain = strcmp(row->takes, "*") == 0 ? "0123456789:,xs" :
		"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:-+";
	/* a word the table has for it, 0 or host say, is shown as it is */
	if (word && (word == row->takes || word[-1] == '|') && (!word[length] || word[length] == '|'))
		return value;
	if (port_takes_address(row))
		return "(an address)";
	if (folder || file)
		return folder ? "(a folder)" : "(a file)";
	return strspn(value, plain) == length ? value : "(a text, left out here)";
}

int port_setting_shown(const char *name, const char *value)
{
	/* a name that the table lacks: a test's own setting, or one with a slip in it, whose value may be any text */
	static const struct port_setting_row test = {PORT_ROW_SETTING, NULL, "", ""}, unknown = {PORT_ROW_SETTING, NULL, "*", ""};
	int in_file;
	static const char test_prefix[] = "HALO2_PORT_TEST_";
	const struct port_setting_row *row = port_setting_row(name, &in_file);
	if (!row)
		row = strncmp(name, test_prefix, sizeof(test_prefix) - 1) == 0 ? &test : &unknown;
	return port_value_shown(row, value) == value;
}

const char *port_settings_differing(int *at, const char **value, enum port_setting_from *from)
{
	for (; *at < (int)PORT_SETTING_ROWS && port_setting_rows[*at].kind != PORT_ROW_OUTSIDE; ++*at)
	{
		const struct port_setting_row *row = &port_setting_rows[*at];
		const char *now = row->kind == PORT_ROW_SETTING ? port_setting(row->text) : NULL;
		enum port_setting_from source;
		if (!now)
			continue;
		source = port_settings_from(row->text);
		/* Report an explicit default in the player's file because it can override a launcher's choice. */
		if (source != PORT_SETTING_FILE && strcmp(now, row->usual) == 0)
			continue;
		*value = port_value_shown(row, now);
		*from = source;
		++*at;
		return row->text;
	}
	return NULL;
}

void port_settings_tell(void)
{
	static const char *const whose[] = {"", "the start file", "the settings file", "the environment"};
	enum port_setting_from from;
	const char *name, *value;
	int at = 0;
	while ((name = port_settings_differing(&at, &value, &from)) != NULL)
		fprintf(stderr, "port runtime: settings: %s = %s, from %s\n", name, value, whose[from]);
}

/* ---- the load ---- */

static int port_whole_path(const char *path)
{
#ifdef _WIN32
	return path[0] == '\\' || path[0] == '/' || (path[0] && path[1] == ':');
#else
	return path[0] == '/';
#endif
}

/* Return the last slash or backslash, or NULL for a bare file name. */
static char *port_last_separator(char *path)
{
	char *last = NULL;
	for (; *path; path++)
		if (*path == '/' || *path == '\\')
			last = path;
	return last;
}

/* Appends the path that a file's or folder's name in the settings file stands
   for. A relative name is looked for beside the settings file. Outside
   Windows, ~ and ~/ stand for the home folder. */
static void port_path_put(struct port_text *text, const char *value)
{
#ifndef _WIN32
	if (value[0] == '~' && (value[1] == '/' || !value[1]))
	{
		char home[512];
		if (port_home_path(home, sizeof(home)) == 0)
		{
			port_text_put(text, home);
			value++;
		}
	}
	else
#endif
	if (!port_whole_path(value))
	{
		const char *slash = port_last_separator(port_settings_path);
		port_text_add(text, port_settings_path, slash ? (size_t)(slash + 1 - port_settings_path) : 0);
	}
	port_text_put(text, value);
}

/* the log's line about a setting: its name and WORDS */
static void port_complain_of(int number, const char *name, const char *words)
{
	struct port_text text = {NULL, 0, 0, 0};
	port_text_put(&text, name);
	port_text_put(&text, words);
	if (!text.failed)
		port_complain(number, text.data);
	free(text.data);
}

/* Prepares a report of the allowed values and the default when a setting has an invalid value. */
static void port_complain_of_value(int number, const char *name, const struct port_setting_row *row,
	const struct port_text *value)
{
	struct port_text words = {NULL, 0, 0, 0};
	/* (an address with a slip in it is still the player's: a report would not
	   know it for one) */
	if (!port_takes_address(row))
	{
		port_text_put(&words, " = ");
		port_text_add(&words, value->data, value->length > 200 ? 200 : value->length);
	}
	port_text_put(&words, " cannot be used: it takes ");
	port_takes_words(&words, row->takes);
	port_text_put(&words, *row->usual ? ". The game's own value counts, " : ". The game's own choice counts");
	port_text_put(&words, row->usual);
	if (!words.failed)
		port_complain_of(number, name, words.data);
	free(words.data);
}

/* Puts the setting of one NAME = value line at the front of port_file_values.
   NUMBER is the line's number for a complaint. A name that may not stand in
   the file gets a complaint and no entry. An empty value, or one that cannot
   be used, goes in as NULL: an earlier line of that name does not come back. */
static void port_setting_take(const struct port_line *line, int number)
{
	struct port_text value = {NULL, 0, 0, 0}, whole = {NULL, 0, 0, 0};
	const struct port_setting_row *row = NULL;
	struct port_setting_value *entry;
	char name[64], *letters = NULL;
	int in_file = 0, good = 0;

	/* Shorten a long name for the error message only. */
	snprintf(name, sizeof(name), "%.*s",
		(int)(line->name_length < sizeof(name) ? line->name_length : sizeof(name) - 1), line->name);
	if (line->name_length < sizeof(name))
		row = port_setting_row(name, &in_file);
	if (!row || !in_file)
	{
		port_complain_of(number, name, row ?
			" is for work on the port and counts in the environment alone, not in this file" :
			" is no setting of this version of the game: mend the name, or take the line out");
		return;
	}
	port_text_add(&value, line->value, line->value_length);
	if (value.failed)
		return;
	if (value.length)
	{
		good = port_takes(row->takes, value.data);
		if (!good)
			port_complain_of_value(number, name, row, &value);
	}
#ifdef _WIN32
	/* Convert UTF-8 to the process's code page before joining paths
	   or putting the value into the environment. */
	if (good && !(letters = port_host_from_utf8(value.data)))
	{
		good = 0;
		port_complain_of(number, name, " has letters that cannot be read: the file has to be saved as UTF-8");
	}
#endif

	if (good == PORT_SETTING_PATH)
		port_path_put(&whole, letters ? letters : value.data);
	else if (good)
		port_text_put(&whole, letters ? letters : value.data);
	entry = port_value_new(name, strlen(name), good && !whole.failed ? whole.data : NULL);
	if (entry)
	{
		entry->next = port_file_values;
		port_file_values = entry;
	}
	free(letters);
	free(value.data);
	free(whole.data);
}

/* Reads recognized assignments allowed in the file into port_file_values.
   Skips blank lines and comments. Complains about malformed lines and names
   the file cannot set. The last line of a name is the first in the list. */
static void port_settings_take(const char *text, size_t length)
{
	struct port_line line;
	const char *at;
	int number = 1;
	for (at = text; at; at = line.next, number++)
	{
		port_line_read(at, text + length, &line);
		if (line.kind == PORT_LINE_SETTING)
			port_setting_take(&line, number);
		else if (line.kind == PORT_LINE_BAD)
			port_complain(number, "this is no NAME = value line, and none with # in front: mend it, or put # in front of it");
	}
}

/* Copies the file's winning values into the environment. The list runs
   backward, so skip an entry if a later line sets or clears the same name.
   Keep nonempty environment values unless HALO2_PORT_FILE_FIRST lists the
   name or HALO2_PORT_DRIVE_D is set to ask. Record the names supplied by
   the file so a restart can recognize them. If HALO2_PORT_ROOT comes from the
   file, also put the file's path into HALO2_PORT_SETTINGS_FILE. Otherwise the
   game that the launcher on Windows starts, or a restart, would look for the
   file in the new folder and make a second one there. */
static void port_settings_give(void)
{
	struct port_text names = {NULL, 0, 0, 0};
	const struct port_setting_value *entry, *newer;
	const char *first = port_setting(PORT_FILE_FIRST);
	port_text_put(&names, first ? first : "");
	for (entry = port_file_values; entry; entry = entry->next)
	{
		for (newer = port_file_values; newer != entry && strcmp(newer->name, entry->name) != 0; newer = newer->next)
			;
		if (newer != entry || !entry->value || names.failed)
			continue;
		if (!port_names_have(names.data, entry->name))
		{
			const char *given = port_setting(entry->name);
			if (given && !(strcmp(entry->name, "HALO2_PORT_DRIVE_D") == 0 && strcmp(given, "ask") == 0))
				continue;
			if (names.length)
				port_text_put(&names, " ");
			port_text_put(&names, entry->name);
		}
		setenv(entry->name, entry->value, 1);
		if (strcmp(entry->name, "HALO2_PORT_ROOT") == 0)
			setenv(PORT_SETTINGS_FILE, port_settings_path, 1);
	}
	if (names.length && !names.failed)
		setenv(PORT_FILE_FIRST, names.data, 1);
	free(names.data);
}

void PORT_HOST_CALL port_settings_load(void)
{
	static int loaded;
	const char *named = port_setting(PORT_SETTINGS_FILE);
	struct port_text text = {NULL, 0, 0, 0};
	char *bytes;
	size_t length;
	int e, saved = errno;
	if (__atomic_exchange_n(&loaded, 1, __ATOMIC_ACQ_REL))
		return;
	if (named && strcmp(named, "0") == 0)
		return;
	if (!named && port_settings_place)
		named = port_settings_place();
	if (named)
		length = (size_t)snprintf(port_settings_path, sizeof(port_settings_path), "%s", named);
	else if (port_root_folder(port_settings_path, sizeof(port_settings_path)) != 0)
		length = sizeof(port_settings_path);
	else
	{
		length = strlen(port_settings_path);
		length += (size_t)snprintf(port_settings_path + length, sizeof(port_settings_path) - length,
			"/%s", PORT_SETTINGS_NAME);
	}
	if (length >= sizeof(port_settings_path))
	{
		port_settings_path[0] = 0; /* the path does not fit */
		errno = saved;
		return;
	}
	bytes = port_file_bytes(port_settings_path, &length, &e);
	if (bytes)
	{
		port_letters_read(bytes, length, &text);
		if (!text.failed && text.data)
			port_settings_take(text.data, text.length);
		port_settings_give();
	}
	else if (e == EINVAL)
		port_complain(0, "this is no settings file (it is no plain file, or longer than 1 MB), so none is read");
	else if (e != ENOENT && e != ENOTDIR)
	{
		char words[200];
		snprintf(words, sizeof(words), "the file cannot be read (%s), so the game's own values count", strerror(e));
		port_complain(0, words);
	}
	free(bytes);
	free(text.data);
	errno = saved;
}

#include "settings_written.h"
