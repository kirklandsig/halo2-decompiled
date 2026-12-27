/* port/runtime/settings.c reads, checks and writes the player's settings.txt.
   It covers files, display, sound, gamepads, keys, networking and the log.
   Settings for tests and development belong in the environment alone.

   The file lives beside the saves (port_root_folder), where each user can
   edit it and keep it across upgrades. HALO2_PORT_SETTINGS_FILE names another
   file in the environment. Set it to 0 to disable the file. HALO2_PORT_ROOT
   inside the file moves the saves without moving the settings file.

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
   environment. It runs before the game starts other threads or reads settings.
   It adds their names to HALO2_PORT_FILE_FIRST so a restart
   can still tell where they came from. port_settings_say reports errors
   once logging is ready. It prints up to 20 errors and counts the rest, and
   it warns if a different settings.txt lies beside the program.
   settings.py and linux/play.sh also read the player's file.

   Once the game has its folders to itself, port_settings_start creates
   a file of commented defaults if the file is missing, empty or all zeros.
   The last mark in the file identifies the list of setting names. Only
   when that list changes does the game append missing settings. It leaves
   existing lines alone and never appends to an unmarked file. */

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

/* ---- what values a setting takes ---- */

/* a number of LENGTH letters, or -1: digits alone, and with POINT set one
   point among them or none. (The C library's reader would take more than
   these, a sign, an exponent and "inf" among it) */
static double port_number(const char *text, size_t length, int point)
{
	double value = 0, place = 1;
	size_t i, digits = 0;
	int behind = 0;
	for (i = 0; i < length; i++)
	{
		if (text[i] == '.' && point && !behind)
		{
			behind = 1;
			continue;
		}
		if (text[i] < '0' || text[i] > '9')
			return -1;
		value = value * 10 + (text[i] - '0');
		if (behind)
			place *= 10;
		digits++;
	}
	return digits ? value / place : -1;
}

/* whether a part of the table's words for the values is a range: "0..2000"
   of whole numbers, "0.0..100.0" of numbers that may have a point (*POINT) */
static int port_range(const char *part, size_t length, double *low, double *high, int *point)
{
	size_t at = 0;
	while (at + 2 < length && strncmp(part + at, "..", 2) != 0)
		at++;
	if (at + 2 >= length)
		return 0;
	*point = memchr(part, '.', at) != NULL;
	*low = port_number(part, at, *point);
	*high = port_number(part + at + 2, length - at - 2, *point);
	return *low >= 0 && *high >= *low;
}

/* Returns the length of the IPv4 address at the start of text, or 0 if there is none.
   Rejects 0.0.0.0 and leading zeros, which some readers treat as octal. */
static size_t port_address(const char *text)
{
	const char *at = text;
	int part, any = 0;
	for (part = 0; part < 4; part++)
	{
		size_t digits = 0;
		double number;
		while (at[digits] >= '0' && at[digits] <= '9')
			digits++;
		number = port_number(at, digits, 0);
		if (digits < 1 || digits > 3 || number > 255 || (digits > 1 && *at == '0') || (part < 3 && at[digits] != '.'))
			return 0;
		any |= number > 0;
		at += digits + (part < 3);
	}
	return any ? (size_t)(at - text) : 0;
}

static int port_is_blank(char letter)
{
	return letter == ' ' || letter == '\t';
}

static size_t port_blanks(const char *text)
{
	size_t count = 0;
	while (port_is_blank(text[count]))
		count++;
	return count;
}

/* Does text contain one to MOST IPv4 addresses separated by commas? */
static int port_addresses(const char *text, int most)
{
	while (most-- > 0)
	{
		const size_t length = port_address(text);
		text += length + port_blanks(text + length);
		if (!length || !*text)
			return length != 0;
		if (*text++ != ',')
			return 0;
		text += port_blanks(text);
	}
	return 0;
}

enum { PORT_SETTING_PATH = 2, PORT_ADDRESS_LIMIT = 16 };

/* Checks the value against one of the alternatives separated by | in the
   table. Returns 0 for a mismatch, 1 for a match or PORT_SETTING_PATH
   for a file or folder name. Only environment variables use open-ended
   ranges or a second number. This function does not check those forms. */
static int port_part_takes(const char *part, size_t length, const char *value)
{
	double low, high, number;
	int point;
	if (length == 1 && *part == '*')
		return 1;
	if ((length == 4 && strncmp(part, "file", 4) == 0) || (length == 6 && strncmp(part, "folder", 6) == 0))
		return PORT_SETTING_PATH;
	if (length == 7 && strncmp(part, "address", 7) == 0)
		return port_address(value) == strlen(value);
	if (length == 9 && strncmp(part, "addresses", 9) == 0)
		return port_addresses(value, PORT_ADDRESS_LIMIT);
	if (!port_range(part, length, &low, &high, &point))
		return strlen(value) == length && strncmp(part, value, length) == 0;
	number = port_number(value, strlen(value), point);
	return number >= low && number <= high;
}

static int port_takes(const char *takes, const char *value)
{
	for (;;)
	{
		const size_t length = strcspn(takes, "|");
		const int good = port_part_takes(takes, length, value);
		if (good || !takes[length])
			return good;
		takes += length + 1;
	}
}

/* ---- a text that grows ---- */

struct port_text
{
	char *data;
	size_t length, room;
	int failed; /* no memory: the text is worth nothing */
};

static void port_text_add(struct port_text *text, const char *data, size_t length)
{
	if (text->failed)
		return;
	if (text->length + length + 1 > text->room)
	{
		const size_t room = (text->length + length + 1) * 2;
		char *grown = (char *)realloc(text->data, room);
		if (!grown)
		{
			text->failed = 1;
			return;
		}
		text->data = grown;
		text->room = room;
	}
	memcpy(text->data + text->length, data, length);
	text->length += length;
	text->data[text->length] = 0;
}

static void port_text_put(struct port_text *text, const char *words)
{
	port_text_add(text, words, strlen(words));
}

/* Appends a description of the allowed values to an error message. */
static void port_takes_words(struct port_text *text, const char *takes)
{
	const char *at;
	for (at = takes;; at++)
	{
		const size_t length = strcspn(at, "|");
		double low, high;
		char words[80];
		int point;
		if (at != takes)
			port_text_put(text, at[length] ? ", " : " or ");
		if (port_range(at, length, &low, &high, &point))
		{
			snprintf(words, sizeof(words), point ? "a number from %g to %g (1.5 is written with a point)" :
				"a whole number from %.0f to %.0f", low, high);
			port_text_put(text, words);
		}
		else if (length == 7 && strncmp(at, "address", 7) == 0)
			port_text_put(text, "an address, four numbers with points between them");
		else if (length == 9 && strncmp(at, "addresses", 9) == 0)
			port_text_put(text, "addresses, each four numbers with points between them, and a comma between two");
		else
			port_text_add(text, at, length);
		at += length;
		if (!*at)
			return;
	}
}

/* ---- the file's lines ---- */

enum port_line_kind { PORT_LINE_EMPTY, PORT_LINE_REMARK, PORT_LINE_SETTING, PORT_LINE_BAD };

struct port_line
{
	enum port_line_kind kind;
	const char *start, *end; /* the line, without its end */
	const char *next;        /* the next one's start, or NULL after the last */
	const char *name, *value;
	size_t name_length, value_length; /* the value without the marks around it */
};

static int port_is_name(char letter)
{
	return (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') || letter == '_';
}

/* the line at AT of a text that ends at END */
static void port_line_read(const char *at, const char *end, struct port_line *line)
{
	const char *last, *equals;
	line->start = at;
	while (at < end && *at != '\n' && *at != '\r')
		at++;
	line->end = last = at;
	if (at == end)
		line->next = NULL;
	else
		line->next = at + (at + 1 < end && at[0] == '\r' && at[1] == '\n' ? 2 : 1);
	line->name = line->value = NULL;
	line->name_length = line->value_length = 0;
	for (at = line->start; at < last && port_is_blank(*at); at++)
		;
	while (last > at && port_is_blank(last[-1]))
		last--;
	line->kind = at == last ? PORT_LINE_EMPTY : *at == '#' ? PORT_LINE_REMARK : PORT_LINE_BAD;
	if (line->kind != PORT_LINE_BAD || !(equals = (const char *)memchr(at, '=', (size_t)(last - at))))
		return;
	line->name = at;
	while (at < equals && port_is_name(*at))
		at++;
	line->name_length = (size_t)(at - line->name);
	while (at < equals && port_is_blank(*at))
		at++;
	if (!line->name_length || at < equals || memchr(equals, 0, (size_t)(last - equals)))
		return;
	for (at = equals + 1; at < last && port_is_blank(*at); at++)
		;
	if (last - at >= 2 && (*at == '"' || *at == '\'') && last[-1] == *at)
	{
		at++;
		last--;
	}
	line->kind = PORT_LINE_SETTING;
	line->value = at;
	line->value_length = (size_t)(last - at);
}

/* ---- the file as a text ---- */

#define PORT_SETTINGS_NAME "settings.txt"
/* the longest settings file the game reads, in bytes */
#define PORT_SETTINGS_MOST (1024 * 1024)

enum port_letters { PORT_LETTERS_PLAIN, PORT_LETTERS_MARKED, PORT_LETTERS_LITTLE, PORT_LETTERS_BIG };

/* Path chosen at load time. An empty path disables reading and writing. */
static char port_settings_path[1024];

/* a file's bytes, or NULL with errno's number in *e */
static char *port_file_bytes(const char *path, size_t *length, int *e)
{
	struct stat status;
	char *bytes = NULL;
	size_t got = 0;
	ssize_t now;
	int file = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
	*e = errno;
	if (file < 0)
		return NULL;
	*e = EINVAL;
	if (fstat(file, &status) == 0 && S_ISREG(status.st_mode) && status.st_size <= PORT_SETTINGS_MOST)
	{
		bytes = (char *)malloc((size_t)status.st_size + 1);
		*e = ENOMEM;
	}
	while (bytes && got < (size_t)status.st_size)
	{
		now = read(file, bytes + got, (size_t)status.st_size - got);
		if (now < 0 && errno == EINTR)
			continue;
		if (now < 0)
		{
			*e = errno;
			free(bytes);
			bytes = NULL;
		}
		if (now <= 0)
			break;
		got += (size_t)now;
	}
	close(file);
	if (bytes)
		bytes[got] = 0;
	*length = got;
	return bytes;
}

static void port_letter_add(struct port_text *text, unsigned long letter)
{
	char bytes[4];
	int count = letter < 0x80 ? 1 : letter < 0x800 ? 2 : letter < 0x10000 ? 3 : 4, i;
	static const unsigned char leads[] = {0, 0, 0xc0, 0xe0, 0xf0};
	for (i = count - 1; i > 0; i--, letter >>= 6)
		bytes[i] = (char)(0x80 | (letter & 0x3f));
	bytes[0] = (char)(leads[count] | letter);
	port_text_add(text, bytes, (size_t)count);
}

/* Appends the file's text as UTF-8 without a byte order mark.
   Returns the original encoding and whether the file has a mark. */
static enum port_letters port_letters_read(const char *bytes, size_t length, struct port_text *text)
{
	const unsigned char *b = (const unsigned char *)bytes;
	size_t i;
	int big;
	if (length >= 3 && b[0] == 0xef && b[1] == 0xbb && b[2] == 0xbf)
	{
		port_text_add(text, bytes + 3, length - 3);
		return PORT_LETTERS_MARKED;
	}
	if (length < 2 || !((b[0] == 0xff && b[1] == 0xfe) || (b[0] == 0xfe && b[1] == 0xff)))
	{
		port_text_add(text, bytes, length);
		return PORT_LETTERS_PLAIN;
	}
	big = b[0] == 0xfe;
	port_text_add(text, "", 0);
	for (i = 2; i + 1 < length; i += 2)
	{
		unsigned long letter = (unsigned long)b[i + !big] << 8 | b[i + big];
		if (letter >= 0xd800 && letter < 0xdc00 && i + 3 < length)
		{
			const unsigned long second = (unsigned long)b[i + 2 + !big] << 8 | b[i + 2 + big];
			if (second >= 0xdc00 && second < 0xe000)
			{
				letter = 0x10000 + ((letter - 0xd800) << 10) + (second - 0xdc00);
				i += 2;
			}
		}
		port_letter_add(text, letter);
	}
	return big ? PORT_LETTERS_BIG : PORT_LETTERS_LITTLE;
}

/* ---- what was wrong with the file ---- */

#define PORT_COMPLAINTS 20
static char *port_complaints[PORT_COMPLAINTS];
static unsigned port_complaint_count, port_complaint_all; /* since port_settings_say, and in total */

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
	char *value; /* NULL: the last line of the name gives none */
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

static void port_give(const char *name, const char *value)
{
#ifdef _WIN32
	struct port_text text = {NULL, 0, 0, 0};
	port_text_put(&text, name);
	port_text_put(&text, "=");
	port_text_put(&text, value);
	if (!text.failed)
		_putenv(text.data); /* it keeps a copy */
	free(text.data);
#else
	setenv(name, value, 1);
#endif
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
			port_give(PORT_FILE_FIRST, names.data);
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

/* a file's or folder's name from the file, relative to that file where needed */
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

/* one NAME = value line. One whose value cannot be used counts as well, with
   no value: an earlier line of that name does not come back */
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

/* every line's setting; the last line of a name is the first in the list */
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
   the file so a restart can recognize them. */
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
		port_give(entry->name, entry->value);
	}
	if (names.length && !names.failed)
		port_give(PORT_FILE_FIRST, names.data);
	free(names.data);
}

void PORT_HOST_CALL port_settings_load(void)
{
	static int loaded;
	const char *named = port_setting("HALO2_PORT_SETTINGS_FILE");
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

/* ---- what the game writes ---- */

#ifdef _WIN32
#define PORT_LINE_END "\r\n"
#else
#define PORT_LINE_END "\n"
#endif

/* words as a remark, without the README's backquotes, wrapped at 78 columns
   between words */
static void port_remark(struct port_text *text, const char *words, const char *line_end)
{
	const size_t width = 78;
	size_t column = 0;
	while (*words)
	{
		size_t length = 0, shown = 0;
		while (words[length] && words[length] != ' ')
			shown += words[length++] != '`';
		if (column && column + 1 + shown > width)
		{
			port_text_put(text, line_end);
			column = 0;
		}
		port_text_put(text, column ? " " : "# ");
		column += column ? 1 : 2;
		column += shown;
		for (; length; length--, words++)
			if (*words != '`')
				port_text_add(text, words, 1);
		words += *words == ' ';
	}
	port_text_put(text, line_end);
}

/* Computes the mark for this version's list of settings allowed in the file.
   It uses the 32-bit FNV-1a hash of the names in table order, with a space
   after each name. */
static unsigned port_settings_list(void)
{
	unsigned number = 2166136261u;
	size_t i;
	for (i = 0; port_row_of_file(i); i++)
	{
		const struct port_setting_row *row = &port_setting_rows[i];
		const char *letter;
		if (row->kind != PORT_ROW_SETTING)
			continue;
		for (letter = row->text; *letter; letter++)
			number = (number ^ (unsigned char)*letter) * 16777619u;
		number = (number ^ ' ') * 16777619u;
	}
	return number;
}

#define PORT_LIST_MARK "# (the game's own mark, for a newer version: list "

static void port_list_mark(struct port_text *text, const char *line_end)
{
	char line[96];
	snprintf(line, sizeof(line), PORT_LIST_MARK "%08x)%s", port_settings_list(), line_end);
	port_text_put(text, line);
}

/* Appends commented defaults to text and returns the number of settings
   added. For a new file, pass NULL for has to include every setting allowed
   in the file. Otherwise, skip any name that appears anywhere in has,
   even in a comment. */
static int port_settings_put(struct port_text *text, const char *has, const char *line_end)
{
	const struct port_setting_row *group = NULL, *words = NULL;
	size_t i;
	int count = 0;
	for (i = 0; port_row_of_file(i); i++)
	{
		const struct port_setting_row *row = &port_setting_rows[i];
		if (row->kind == PORT_ROW_GROUP)
			group = row;
		else if (row->kind == PORT_ROW_WORDS)
			words = row;
		else if (!port_names_have(has, row->text))
		{
			if (group)
			{
				port_text_put(text, line_end);
				port_text_put(text, line_end);
				port_text_put(text, "# ---- ");
				port_text_put(text, group->text);
				port_text_put(text, " ----");
				port_text_put(text, line_end);
			}
			if (words)
			{
				port_text_put(text, line_end);
				port_remark(text, words->text, line_end);
			}
			group = words = NULL;
			port_text_put(text, "#");
			port_text_put(text, row->text);
			port_text_put(text, *row->usual ? " = " : " =");
			port_text_put(text, row->usual);
			port_text_put(text, line_end);
			count++;
		}
	}
	return count;
}

static const char *const port_settings_head[] = {
	"The settings of Halo 2 (native port): what your PC has to be told. The game's own settings are in its menus, as on the "
	"console. Each one here is a line NAME = value.",
	"",
	"A line that begins with # is not read. To change a setting, take the # in front of its name away, put your value "
	"behind the =, save this file and start the game again. The value that stands there now is the one the game takes by "
	"itself; where there is none, the game chooses.",
	"",
	"Names of folders and files are written as they are, with spaces and the letters of any language. One that is no whole "
	"path is looked for beside this file.",
	"",
	"The game's log has a line for whatever it cannot use here. A variable of the same name in the environment goes before "
	"this file.",
	"",
	"The game never writes over what you put here. A newer version adds its new settings at the end. To have a new file, "
	"delete this one.",
};

/* the whole of LENGTH bytes to an open file; 0, or errno's number */
static int port_write_whole(int file, const char *data, size_t length)
{
	while (length)
	{
		const ssize_t now = write(file, data, length);
		if (now < 0 && errno == EINTR)
			continue;
		if (now <= 0)
			return now < 0 ? errno : ENOSPC;
		data += now;
		length -= (size_t)now;
	}
	return 0;
}

/* Writes the settings, flushes the file and closes it. A disk may refuse
   the bytes only at flush or close. Keeps the first error even if the
   disk refuses to undo an addition too. */
static int port_settings_write(int file, const struct port_text *text, off_t before)
{
	int e;
	if (before && lseek(file, before, SEEK_SET) < 0)
		e = errno;
	else
	{
		e = port_write_whole(file, text->data, text->length);
		if (!e)
			e = port_file_flush(file);
		if (e && before)
			(void)!ftruncate(file, before);
	}
	if (close(file) != 0 && !e)
		e = errno;
	return e;
}

/* a file where there is none, or one with nothing in it. It has another name
   until it is whole: half of one would pass for the player's */
static void port_settings_new(void)
{
	struct port_text text = {NULL, 0, 0, 0};
	char folder[sizeof(port_settings_path)], part[sizeof(port_settings_path) + 8];
	char *slash;
	size_t i;
	int file, e = 0;
	for (i = 0; i < sizeof(port_settings_head) / sizeof(port_settings_head[0]); i++)
		if (*port_settings_head[i])
			port_remark(&text, port_settings_head[i], PORT_LINE_END);
		else
			port_text_put(&text, "#" PORT_LINE_END);
	port_settings_put(&text, NULL, PORT_LINE_END);
	port_text_put(&text, PORT_LINE_END);
	port_list_mark(&text, PORT_LINE_END);
	if (text.failed)
		return;
	strcpy(folder, port_settings_path);
	slash = port_last_separator(folder);
	if (slash && slash > folder)
	{
		*slash = 0;
		port_make_folders(folder);
	}
	snprintf(part, sizeof(part), "%s.part", port_settings_path);
	file = open(part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if (file < 0)
		e = errno;
	else
	{
		e = port_settings_write(file, &text, 0);
		if (!e && rename(part, port_settings_path) != 0)
			e = errno;
		if (e)
			unlink(part);
	}
	free(text.data);
	if (e)
		fprintf(stderr, "port runtime: settings: %s cannot be written (%s): the game goes on without a settings file\n",
			port_settings_path, strerror(e));
}

/* the last mark in a file's text, or 0 with none */
static unsigned port_mark_in(const char *text)
{
	const char *at;
	unsigned number = 0;
	for (at = text; (at = strstr(at, PORT_LIST_MARK)) != NULL;)
	{
		at += sizeof(PORT_LIST_MARK) - 1;
		number = (unsigned)strtoul(at, NULL, 16);
	}
	return number;
}

/* Encodes the ASCII text to append in the file's original encoding.
   The file already has its byte order mark, if any. */
static void port_letters_put(struct port_text *text, const char *data, size_t length, enum port_letters letters)
{
	size_t i;
	if (letters == PORT_LETTERS_PLAIN || letters == PORT_LETTERS_MARKED)
	{
		port_text_add(text, data, length);
		return;
	}
	for (i = 0; i < length; i++)
	{
		if (letters == PORT_LETTERS_BIG)
			port_text_add(text, "", 1);
		port_text_add(text, data + i, 1);
		if (letters == PORT_LETTERS_LITTLE)
			port_text_add(text, "", 1);
	}
}

/* Appends missing settings when the list of names changes. On a write
   or flush error, port_settings_write tries to restore the original length. */
static void port_settings_add(const char *bytes, size_t length)
{
	struct port_text text = {NULL, 0, 0, 0}, more = {NULL, 0, 0, 0}, ready = {NULL, 0, 0, 0};
	const enum port_letters letters = port_letters_read(bytes, length, &text);
	const char *line_end;
	unsigned mark;
	int file, e;
	/* An odd byte count in UTF-16 leaves an incomplete code unit.
	   Appending would misalign the new text and hide its mark on the next read. */
	if (text.failed || !text.data || !(mark = port_mark_in(text.data)) || mark == port_settings_list() ||
		((letters == PORT_LETTERS_LITTLE || letters == PORT_LETTERS_BIG) && (length & 1)))
	{
		free(text.data);
		return;
	}
	line_end = strstr(text.data, "\r\n") ? "\r\n" : "\n";
	if (text.length && text.data[text.length - 1] != '\n')
		port_text_put(&more, line_end);
	port_text_put(&more, line_end);
	port_text_put(&more, "# ==== Added by another version of the game ====");
	port_text_put(&more, line_end);
	if (port_settings_put(&more, text.data, line_end))
	{
		port_text_put(&more, line_end);
		port_list_mark(&more, line_end);
		port_letters_put(&ready, more.data, more.length, letters);
		file = more.failed || ready.failed ? -1 : open(port_settings_path, O_WRONLY | O_CLOEXEC);
		if (file >= 0)
		{
			e = port_settings_write(file, &ready, (off_t)length);
			if (e)
				fprintf(stderr, "port runtime: settings: the settings that are new in this version could not be added to %s (%s)\n",
					port_settings_path, strerror(e));
		}
	}
	free(text.data);
	free(more.data);
	free(ready.data);
}

void port_settings_start(void)
{
	size_t length, zeros = 0;
	char *bytes;
	int e, saved = errno;
	if (!port_settings_path[0])
		return;
	bytes = port_file_bytes(port_settings_path, &length, &e);
	/* an empty file, or one of zeros alone, is what a power cut leaves of one
	   that was on its way to the disk */
	while (bytes && zeros < length && !bytes[zeros])
		zeros++;
	if (bytes && zeros < length)
		port_settings_add(bytes, length);
	else if (bytes || e == ENOENT || e == ENOTDIR)
		port_settings_new();
	free(bytes);
	errno = saved;
}
