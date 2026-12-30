/* port/runtime/windows/settings_change.c changes single lines of the player's settings.txt (settings_change.h).

   port_settings_change is the way in. It has port_line_change work on the file's text, reads the result as the game
   does to be sure of it, and only then has port_file_replace write it. */

#ifdef _WIN32
#include "../host_windows.h" /* the same calls on Windows */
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
#include <time.h>
#include <unistd.h>
#endif

#include "../runtime.h"
#include "../save_files.h"
#include "../settings_rows.h"
#include "../settings_text.h"
#include "../settings_values.h"
#include "settings_change.h"

struct port_settings_file
{
	struct port_text text;
	enum port_letters letters;
	char *bytes; /* the file as it was read */
	size_t length;
	char *value; /* what port_settings_find gave last */
};

/* ---- the file ---- */

/* Append the byte order mark, if any, and TEXT encoded as LETTERS to BYTES. */
static void port_file_put(struct port_text *bytes, const struct port_text *text, enum port_letters letters)
{
	static const char *const marks[] = {"", "\xef\xbb\xbf", "\xff\xfe", "\xfe\xff"};
	port_text_put(bytes, marks[letters]);
	port_letters_put(bytes, text->data, text->length, letters);
}

struct port_settings_file *port_settings_open(const char *path, int *error)
{
	struct port_settings_file *file = (struct port_settings_file *)calloc(1, sizeof(*file));
	*error = ENOMEM;
	if (!file)
		return NULL;
	file->bytes = port_file_bytes(path, &file->length, error);
	if (file->bytes)
	{
		file->letters = port_letters_read(file->bytes, file->length, &file->text);
		port_text_add(&file->text, "", 0);
		if (!file->text.failed)
			return file;
		*error = ENOMEM;
	}
	port_settings_close(file);
	return NULL;
}

void port_settings_close(struct port_settings_file *file)
{
	if (!file)
		return;
	free(file->text.data);
	free(file->bytes);
	free(file->value);
	free(file);
}

/* ---- the values ---- */

/* Return 1 for valid UTF-8 and 0 otherwise. Reject overlong sequences
   and UTF-16 surrogate code points (0xd800 to 0xdfff). */
static int port_is_utf8(const char *text)
{
	const unsigned char *at = (const unsigned char *)text;
	while (*at)
	{
		static const unsigned long least[] = {0, 0, 0x80, 0x800, 0x10000};
		const int count = *at < 0x80 ? 1 : *at < 0xc0 ? 0 : *at < 0xe0 ? 2 : *at < 0xf0 ? 3 : *at < 0xf8 ? 4 : 0;
		unsigned long letter = count > 1 ? *at & (0x7fu >> count) : *at;
		int i;
		if (!count)
			return 0;
		for (i = 1; i < count; i++)
		{
			if ((at[i] & 0xc0) != 0x80)
				return 0;
			letter = letter << 6 | (at[i] & 0x3f);
		}
		if (letter < least[count] || letter > 0x10ffff || (letter >= 0xd800 && letter < 0xe000))
			return 0;
		at += count;
	}
	return 1;
}

#ifdef _WIN32
/* Return 1 if VALUE is valid UTF-8 and the game's Windows code page can represent it. */
static int port_letters_usable(const char *value)
{
	char *letters;
	if (!port_is_utf8(value))
		return 0;
	letters = port_host_from_utf8(value);
	if (!letters)
		return 0;
	free(letters);
	return 1;
}
#else
static int port_letters_usable(const char *value) { return port_is_utf8(value); }
#endif

/* why a value is not taken */
enum port_refused { PORT_TAKEN, PORT_NO_SETTING, PORT_NOT_ONE_LINE, PORT_LETTERS_UNREADABLE, PORT_VALUE_WRONG };

static enum port_refused port_value_refused(const char *name, const char *value)
{
	int in_file;
	const struct port_setting_row *row = port_setting_row(name, &in_file);
	if (!row || !in_file)
		return PORT_NO_SETTING;
	if (!value || !*value)
		return PORT_TAKEN;
	if (value[strcspn(value, "\r\n")])
		return PORT_NOT_ONE_LINE;
	if (!port_letters_usable(value))
		return PORT_LETTERS_UNREADABLE;
	return port_takes(row->takes, value) ? PORT_TAKEN : PORT_VALUE_WRONG;
}

int port_settings_takes(const char *name, const char *value)
{
	return port_value_refused(name, value) == PORT_TAKEN;
}

char *port_settings_refusal(const char *name, const char *value)
{
	static const char *const reasons[] = {NULL, "this is no setting that the settings file may have",
		"a value is one line", "it has letters that the game cannot read here", "it takes "};
	const enum port_refused refused = port_value_refused(name, value);
	struct port_text words = {NULL, 0, 0, 0};
	int in_file;
	if (refused == PORT_TAKEN)
		return NULL;
	port_text_put(&words, reasons[refused]);
	if (refused == PORT_VALUE_WRONG)
		port_takes_words(&words, port_setting_row(name, &in_file)->takes);
	if (!words.failed)
		return words.data;
	free(words.data);
	return NULL;
}

/* ---- the lines of one setting ---- */

static int port_line_sets(const struct port_line *line, const char *name)
{
	return line->kind == PORT_LINE_SETTING && port_same_word(line->name, line->name_length, name);
}

/* Record where to change an existing line or insert a new one. */
struct port_places
{
	const char *set;     /* the last line that sets it: this one counts */
	const char *written; /* the last #NAME = VALUE with the game's own value, as the game writes it */
	const char *insert;  /* after the last #NAME = with any value, or at the end */
};

static struct port_places port_places_find(const struct port_text *text, const char *name, const char *usual)
{
	const char *const end = text->data + text->length;
	struct port_places places = {NULL, NULL, end};
	struct port_line line;
	const char *at;
	for (at = text->data; at; at = line.next)
	{
		port_line_read(at, end, &line);
		if (port_line_sets(&line, name))
			places.set = at;
		else if (line.kind == PORT_LINE_REMARK)
		{
			struct port_line behind; /* the line without its # */
			port_line_read(line.from + 1, line.to, &behind);
			if (!port_line_sets(&behind, name) || behind.name != line.from + 1)
				continue;
			places.insert = line.next ? line.next : end;
			if (port_same_word(behind.value, behind.value_length, usual) && behind.value + behind.value_length == line.to)
				places.written = at;
		}
	}
	return places;
}

enum port_settings_found port_settings_find(struct port_settings_file *file, const char *name, const char **value)
{
	const char *set = port_places_find(&file->text, name, "").set;
	struct port_text words = {NULL, 0, 0, 0};
	struct port_line line;
	*value = "";
	if (!set)
		return PORT_FOUND_NONE;
	port_line_read(set, file->text.data + file->text.length, &line);
	port_text_add(&words, line.value, line.value_length);
	free(file->value);
	file->value = words.data;
	if (words.failed || !words.length)
		return PORT_FOUND_NONE;
	*value = words.data;
	return port_settings_takes(name, words.data) ? PORT_FOUND_VALUE : PORT_FOUND_UNUSABLE;
}

/* ---- a change ---- */

/* puts WORDS in the place of what lies between FROM and TO of TEXT. Pointers into the text are of no use afterward */
static void port_text_replace(struct port_text *text, const char *from, const char *to, const struct port_text *words)
{
	struct port_text changed = {NULL, 0, 0, 0};
	port_text_add(&changed, text->data, (size_t)(from - text->data));
	port_text_add(&changed, words->data ? words->data : "", words->length);
	port_text_add(&changed, to, (size_t)(text->data + text->length - to));
	changed.failed |= words->failed | text->failed;
	free(text->data);
	*text = changed;
}

/* Append nonempty VALUE to TEXT. Wrap it in double quotes if it has
   leading or trailing blanks or a matching pair of surrounding quotes.
   The reader strips outer blanks and one pair of quotes. */
static void port_value_put(struct port_text *text, const char *value)
{
	const size_t length = strlen(value);
	const char last = value[length - 1];
	const int quotes = port_is_blank(value[0]) || port_is_blank(last) ||
		(length >= 2 && (value[0] == '"' || value[0] == '\'') && value[0] == last);
	port_text_put(text, quotes ? "\"" : "");
	port_text_put(text, value);
	port_text_put(text, quotes ? "\"" : "");
}

#ifdef _WIN32
static const char port_default_line_end[] = "\r\n";
#else
static const char port_default_line_end[] = "\n";
#endif

/* the end that the text's first line has, or this system's */
static const char *port_line_end(const struct port_text *text)
{
	const char *at = text->data + strcspn(text->data, "\r\n");
	if (!*at)
		return port_default_line_end;
	return *at == '\n' ? "\n" : at[1] == '\n' ? "\r\n" : "\r";
}

static void port_value_set(struct port_text *text, const char *name, const char *usual, const char *value)
{
	const char *const end = text->data + text->length, *const line_end = port_line_end(text);
	const struct port_places places = port_places_find(text, name, usual);
	struct port_text words = {NULL, 0, 0, 0};
	const char *from, *to;
	if (places.set)
	{
		struct port_line line;
		port_line_read(places.set, end, &line);
		from = line.value;
		to = from + line.value_length;
		if (from[-1] == '"' || from[-1] == '\'')
			port_text_put(&words, value); /* the line's own quotes stay around it */
		else
		{
			if (from[-1] == '=' && from == to)
				port_text_put(&words, " ");
			port_value_put(&words, value);
		}
		port_text_replace(text, from, to, &words);
		free(words.data);
		return;
	}
	if (places.written)
	{
		struct port_line line;
		port_line_bounds(places.written, end, &line);
		from = line.from;
		to = line.to;
	}
	else
	{
		from = places.insert;
		if (from > text->data && from[-1] != '\n' && from[-1] != '\r')
			port_text_put(&words, line_end);
		to = from;
	}
	port_text_put(&words, name);
	port_text_put(&words, " = ");
	port_value_put(&words, value);
	if (!places.written)
		port_text_put(&words, line_end);
	port_text_replace(text, from, to, &words);
	free(words.data);
}

/* Restore the game's standard comment on the last line that sets NAME.
   A newly added line stays as a comment. Prefix earlier assignments
   with # so their values cannot take effect again. */
static void port_value_unset(struct port_text *text, const char *name, const char *usual)
{
	int last = 1;
	const char *set;
	while (!text->failed && (set = port_places_find(text, name, usual).set) != NULL)
	{
		struct port_line line;
		struct port_text words = {NULL, 0, 0, 0};
		port_line_bounds(set, text->data + text->length, &line);
		port_text_put(&words, "#");
		if (last)
		{
			port_text_put(&words, name);
			port_text_put(&words, *usual ? " = " : " =");
			port_text_put(&words, usual);
		}
		else
			line.to = line.from;
		port_text_replace(text, line.from, line.to, &words);
		free(words.data);
		last = 0;
	}
}

/* Validate CHANGE and set or clear the named setting in TEXT.
   Return 0 on success, EINVAL for a refused change or ENOMEM if allocation fails. */
static int port_line_change(struct port_text *text, const struct port_setting_change *change)
{
	const char *usual;
	int in_file;
	if (!port_settings_takes(change->name, change->value))
		return EINVAL;
	usual = port_setting_row(change->name, &in_file)->usual;
	if (change->value && *change->value)
		port_value_set(text, change->name, usual, change->value);
	else
		port_value_unset(text, change->name, usual);
	return text->failed ? ENOMEM : 0;
}

/* whether the file now says what the changes ask for. The last change of a name counts */
static int port_changes_hold(struct port_settings_file *file, const struct port_setting_change *changes, size_t count)
{
	size_t i, later;
	for (i = 0; i < count; i++)
	{
		const char *value, *want = changes[i].value ? changes[i].value : "";
		for (later = i + 1; later < count && strcmp(changes[later].name, changes[i].name) != 0; later++)
			;
		if (later == count && (port_settings_find(file, changes[i].name, &value) == PORT_FOUND_UNUSABLE ||
			strcmp(value, want) != 0))
			return 0;
	}
	return 1;
}

/* ---- the disk ---- */

#ifdef _WIN32
static char *port_settings_target(const char *path) { return NULL; }
static void port_copy_permissions(int file, const char *path) {}
#else
/* Resolve PATH so replacing the target leaves a symbolic link intact.
   The caller frees the result or uses PATH as given on failure. */
static char *port_settings_target(const char *path) { return realpath(path, NULL); }

/* Keep the original permissions where the file system supports them. */
static void port_copy_permissions(int file, const char *path)
{
	struct stat status;
	if (stat(path, &status) == 0)
		(void)!fchmod(file, status.st_mode & 0777);
}
#endif

/* Write BYTES to PATH.part, flush and close it, then rename it over PATH.
   On non-Windows systems, try to copy the permissions from PATH before writing.
   Return 0 on success. On failure leave PATH unchanged and return the error number. */
static int port_file_replace(const char *path, const struct port_text *bytes)
{
	const size_t room = strlen(path) + sizeof(".part");
	char *part = (char *)malloc(room);
	int file, e = 0;
	if (!part)
		return ENOMEM;
	snprintf(part, room, "%s.part", path);
	file = open(part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if (file < 0)
		e = errno;
	else
	{
		port_copy_permissions(file, path);
		e = port_write_whole(file, bytes->data, bytes->length);
		if (!e)
			e = port_file_flush(file);
		if (close(file) != 0 && !e)
			e = errno;
		if (!e && rename(part, path) != 0)
			e = errno;
		if (e)
			unlink(part);
	}
	free(part);
	return e;
}

int port_settings_change(const char *path, const struct port_setting_change *changes, size_t count)
{
	struct port_settings_file *file;
	struct port_text bytes = {NULL, 0, 0, 0};
	char *whole = port_settings_target(path);
	size_t i;
	int e;
	if (whole)
		path = whole;
	file = port_settings_open(path, &e);
	if (!file)
	{
		free(whole);
		return e;
	}
	/* Can the file be kept? UTF-16 with half a letter at its end cannot, say. */
	port_file_put(&bytes, &file->text, file->letters);
	if (bytes.failed)
		e = ENOMEM;
	else
		e = bytes.length != file->length || memcmp(bytes.data, file->bytes, file->length) != 0 ? EINVAL : 0;
	/* zeros that a power cut has left at the end would hide a line appended after them (port_settings_drop_zeros) */
	while (file->text.length && !file->text.data[file->text.length - 1])
		file->text.length--;
	for (i = 0; i < count && !e; i++)
		e = port_line_change(&file->text, &changes[i]);
	if (!e && !port_changes_hold(file, changes, count))
		e = EINVAL;
	if (!e)
	{
		bytes.length = 0;
		port_file_put(&bytes, &file->text, file->letters);
		if (bytes.failed)
			e = ENOMEM;
		else if (bytes.length > PORT_SETTINGS_MOST)
			e = EINVAL;
		else if (bytes.length != file->length || memcmp(bytes.data, file->bytes, file->length) != 0)
			e = port_file_replace(path, &bytes);
	}
	free(bytes.data);
	port_settings_close(file);
	free(whole);
	return e;
}
