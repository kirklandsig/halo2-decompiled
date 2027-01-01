/* port/runtime/windows/report.c: builds report.txt for check-pc.exe. Start with
   port_report_begin, which records the names to hide and the player's settings before
   the check changes them. port_report_write assembles the report   and writes UTF-8. port_build_named reads a build's name out of a file, for the report and for
   pc_check_game.c.

   For the rules that remove private information, start at clean in report_lines.h. It takes a line
   of wide text. hide applies rules for particular log messages. clean_line then checks paths,
   identifiers, addresses and names. Stable numbers let a reader follow an item across log lines.
   pc_check_test.py and linux/report_checks.py use the same report cases.

   This file includes three parts. Each uses what stands before it, so their order matters:

     report_names.h    the names of the player, the PC and their folders
     report_numbers.h  numbers and addresses that name a device, an account or a place in a network
     report_lines.h    one line made clean, with the folders and the maps' names in it */

#include "../host_windows.h"
#include "../runtime.h"
#include "../host_settings.h"

#include "log_words.h"
#include "report.h"

#define PORT_IMPORT __declspec(dllimport)
typedef unsigned short port_wide;

PORT_IMPORT int __stdcall MultiByteToWideChar(unsigned int letters, unsigned long flags, const char *from, int from_size,
	port_wide *to, int to_size);
PORT_IMPORT int __stdcall WideCharToMultiByte(unsigned int letters, unsigned long flags, const port_wide *from,
	int from_size, char *to, int to_size, const char *instead, int *lost);
PORT_IMPORT unsigned long __stdcall GetEnvironmentVariableW(const port_wide *name, port_wide *value, unsigned long size);
PORT_IMPORT unsigned long __stdcall GetShortPathNameW(const port_wide *path, port_wide *shorter, unsigned long size);
PORT_IMPORT unsigned long __stdcall GetLongPathNameW(const port_wide *path, port_wide *longer, unsigned long size);
PORT_IMPORT unsigned int __stdcall GetACP(void);
PORT_IMPORT int __stdcall GetComputerNameW(port_wide *name, unsigned long *size);
PORT_IMPORT port_wide __stdcall RtlUpcaseUnicodeChar(port_wide letter);

#define UTF_8 65001u
enum { CP_ACP = 0, MB_ERR_INVALID_CHARS = 8 };
#define NAME_ROOM 1024

/* ---- a text that grows ---- */

struct wide_text
{
	port_wide *at;
	size_t length, room;
	int failed;
};

static void add_wide(struct wide_text *text, const port_wide *from, size_t length)
{
	if (!length)
		return;
	if (text->length + length > text->room)
	{
		const size_t room = (text->length + length) * 2 + 4096;
		port_wide *more = (port_wide *)realloc(text->at, room * sizeof(*more));
		if (!more)
		{
			text->failed = 1;
			return;
		}
		text->at = more;
		text->room = room;
	}
	memcpy(text->at + text->length, from, length * sizeof(*from));
	text->length += length;
}

/* plain letters */
static void add(struct wide_text *text, const char *words)
{
	port_wide letter;
	for (; *words; words++)
	{
		letter = (unsigned char)*words;
		add_wide(text, &letter, 1);
	}
}

static void add_number(struct wide_text *text, const char *format, unsigned long number)
{
	char words[80];
	snprintf(words, sizeof(words), format, number);
	add(text, words);
}

#include "report_names.h"
#include "report_numbers.h"
#include "report_lines.h"

/* ---- the parts of the file ---- */

static void part(struct wide_text *out, const char *title)
{
	add(out, "\n==== ");
	add(out, title);
	add(out, " ====\n");
}

/* Return the line end without trailing carriage returns and advance next past the newline. */
static size_t line_end(const char *bytes, size_t size, size_t at, size_t *next)
{
	size_t end;
	for (end = at; end < size && bytes[end] != '\n'; end++)
		;
	*next = end + 1;
	while (end > at && bytes[end - 1] == '\r')
		end--;
	return end;
}

/* Append the lines after removing private information. Omit raw stack
   dumps from test programs because they contain memory contents.
   Append the number of lines omitted if there are any. */
static void add_lines(struct wide_text *out, const char *bytes, size_t size)
{
	static const char stack[] = "port link: stack 0x"; /* raw memory, of a program linked for a test */
	size_t at, next, length;
	unsigned long skipped = 0;
	port_wide *line;
	for (at = 0; at < size; at = next)
	{
		const size_t end = line_end(bytes, size, at, &next);
		if (end - at > sizeof(stack) && memcmp(bytes + at, stack, sizeof(stack) - 1) == 0)
		{
			skipped++;
			continue;
		}
		if ((line = widened(bytes + at, end - at, &length)) != NULL)
			clean(out, line, length);
		free(line);
		add(out, "\n");
	}
	if (skipped)
		add_number(out, "(%lu lines with the stack's words are left out)\n", skipped);
}

/* what is kept of a log: its first part, which says how the game began, and
   its last, which says how it ended */
#define FIRST_PART (96 * 1024)
#define LAST_PART (384 * 1024)

/* Read up to SIZE bytes, keeping any bytes already read on EOF or error. */
static size_t read_up_to(int file, char *bytes, size_t size)
{
	size_t total = 0;
	ssize_t got;
	while (total < size && (got = read(file, bytes + total, size - total)) > 0)
		total += (size_t)got;
	return total;
}

/* Reads a file's beginning and end into one buffer for the caller to free. A short file goes
   entirely in the first part. *first, *last and *left_out count bytes. *age is in minutes.
   Returns NULL if the file cannot be opened, its status read or the buffer allocated. */
static char *file_parts(const char *path, size_t *first, size_t *last, size_t *left_out, long *age)
{
	struct stat status;
	const int file = open(path, O_RDONLY);
	char *bytes;
	size_t all;
	if (file < 0)
		return NULL;
	if (fstat(file, &status) != 0 || !(bytes = (char *)malloc(FIRST_PART + LAST_PART)))
	{
		close(file);
		return NULL;
	}
	*age = (long)((time(NULL) - status.st_mtim.tv_sec) / 60);
	all = read_up_to(file, bytes, FIRST_PART + LAST_PART);
	*first = all;
	*last = *left_out = 0;
	if (all == FIRST_PART + LAST_PART && status.st_size > (off_t)all)
	{
		/* the end instead of what follows the first part */
		size_t tail = 0, skip;
		*first = FIRST_PART;
		while (*first && bytes[*first - 1] != '\n')
			--*first;
		if (lseek(file, status.st_size - LAST_PART, SEEK_SET) >= 0)
			tail = read_up_to(file, bytes + FIRST_PART, LAST_PART);
		for (skip = 0; skip < tail && bytes[FIRST_PART + skip] != '\n'; skip++)
			;
		skip += skip < tail;
		*last = tail - skip;
		memmove(bytes + *first, bytes + FIRST_PART + skip, *last);
		*left_out = (size_t)status.st_size - *first - *last;
	}
	close(file);
	return bytes;
}

static void learn_copy(const char *bytes, size_t size)
{
	static const char words[] = "port runtime: your copy of the game: ";
	const size_t length = sizeof(words) - 1;
	size_t at, next, wide_size;
	for (at = 0; at + length < size; at = next)
	{
		const size_t end = line_end(bytes, size, at, &next);
		/* Skip a bare label followed by LF. If a bare label ends in CR LF,
		   the test below accepts it and line_end leaves an empty path. */
		if (memcmp(bytes + at, words, length) == 0 && bytes[at + length] != '\n')
		{
			port_wide *wide = widened(bytes + at + length, end - at - length, &wide_size);
			if (wide)
				put_folder(wide, "(your copy of the game)", 0);
			free(wide);
			return;
		}
	}
}

static void add_file(struct wide_text *out, const char *own, const char *name, const char *title)
{
	char path[1400], line[200];
	size_t first, last, left_out;
	long age;
	char *bytes;
	snprintf(path, sizeof(path), "%s\\%s", own, name);
	bytes = file_parts(path, &first, &last, &left_out, &age);
	snprintf(line, sizeof(line), "%s (%s)", title, name);
	part(out, line);
	if (!bytes)
	{
		add(out, "(there is none)\n");
		return;
	}
	if (age >= 0)
		add_number(out, age < 120 ? "(written %lu minutes before this report)\n" : "(written %lu hours before this report)\n",
			(unsigned long)(age < 120 ? age : age / 60));
	learn_copy(bytes, first);
	add_lines(out, bytes, first);
	if (left_out)
		add_number(out, "(%lu KB of this file are left out here)\n", (unsigned long)(left_out >> 10));
	add_lines(out, bytes + first, last);
	free(bytes);
}

void port_build_named(const char *path, char *name)
{
	static const char before[] = "port build: ";
	static char block[65536];
	const int file = *path ? open(path, O_RDONLY) : -1;
	size_t matched = 0, length = 0;
	ssize_t got, i;
	*name = 0;
	if (file < 0)
		return;
	while ((got = read(file, block, sizeof(block))) > 0)
		for (i = 0; i < got; i++)
		{
			const char c = block[i];
			if (before[matched])
			{
				/* On a mismatch, only the current byte can start a new match.
				   The marker "port build: " contains no other 'p'. */
				matched = c == before[matched] ? matched + 1 : c == before[0];
				length = 0;
				continue;
			}
			if (length && (c == '\n' || c == '"'))
			{
				name[length] = 0;
				close(file);
				return;
			}
			if (length < PORT_BUILD_NAME_SIZE - 1 && ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
					(length && c && strchr(" .()-", c))))
				name[length++] = c;
			else
				matched = c == before[0];
		}
	close(file);
	*name = 0;
}

/* Identifies the game's executable in the report and compares its build
   name with the one in play.cmd. The file size and the checksum computed
   here as cksum computes it help identify a build and detect a changed or
   incomplete file. Save the executable's address range so the report can
   recognize addresses in the program on a crash's stack. */
static void add_program(struct wide_text *out, const char *own, const char *image)
{
	enum { FIRST_BLOCK_THRESHOLD = 0x400, PE_HEADER_OFFSET_LIMIT = 0x300 };
	char play[PORT_HOST_WIDE_SIZE], build[PORT_BUILD_NAME_SIZE], start_build[PORT_BUILD_NAME_SIZE];
	static unsigned char block[65536];
	unsigned long sum = 0, table[256], i, bit;
	unsigned long long size = 0, rest;
	const char *name = strrchr(image, '\\');
	char line[300];
	ssize_t got;
	const int file = *image ? open(image, O_RDONLY) : -1;
	if (file < 0)
	{
		add(out, "The game's program is not here, or cannot be opened.\n");
		return;
	}
	for (i = 0; i < 256; i++)
	{
		unsigned long word = i << 24;
		for (bit = 0; bit < 8; bit++)
			word = word << 1 ^ (word & 0x80000000ul ? 0x04c11db7ul : 0);
		table[i] = word;
	}
	while ((got = read(file, block, sizeof(block))) > 0)
	{
		if (!size && got > FIRST_BLOCK_THRESHOLD)
		{
			/* The first offset is relative to the file, the other two to its PE header. */
			enum { PE_HEADER_OFFSET = 0x3c, PE_IMAGE_BASE_OFFSET = 0x34, PE_IMAGE_SIZE_OFFSET = 0x50 };
			const unsigned long header = *(const unsigned long *)(block + PE_HEADER_OFFSET);
			if (header < PE_HEADER_OFFSET_LIMIT)
			{
				base_in_file = *(const unsigned long *)(block + header + PE_IMAGE_BASE_OFFSET);
				span = *(const unsigned long *)(block + header + PE_IMAGE_SIZE_OFFSET);
			}
		}
		for (i = 0; i < (unsigned long)got; i++)
			sum = sum << 8 ^ table[(sum >> 24 ^ block[i]) & 255];
		size += (unsigned long long)got;
	}
	close(file);
	for (rest = size; rest; rest >>= 8)
		sum = sum << 8 ^ table[(sum >> 24 ^ (unsigned long)rest) & 255];
	snprintf(line, sizeof(line), "The game's program: %s, %lu bytes, checksum %lu (cksum)\n", name ? name + 1 : image,
		(unsigned long)size, ~sum & 0xfffffffful);
	add(out, line);
	snprintf(play, sizeof(play), "%s\\play.cmd", own);
	port_build_named(image, build);
	port_build_named(play, start_build);
	if (*start_build && strcmp(build, start_build) != 0)
		snprintf(line, sizeof(line), "NOT OF ONE BUILD: the program is %s, play.cmd is %s\n", *build ? build : "one with no name", start_build);
	else
		snprintf(line, sizeof(line), "The build's name: %s\n", *build ? build : "none");
	add(out, line);
}

static void add_settings(struct wide_text *out)
{
	static const char *const whose[] = {"", "a start file", "settings.txt", "the environment"};
	enum port_setting_from from;
	const char *name, *value;
	size_t length;
	int at = 0, count = 0;
	while ((name = port_settings_differing(&at, &value, &from)) != NULL)
	{
		port_wide *wide;
		if (strcmp(name, "HALO2_PORT_DRIVE_D") == 0)
			continue; /* (the check says whether a copy is available) */
		add(out, name);
		add(out, " = ");
		if ((wide = widened(value, strlen(value), &length)) != NULL)
			clean(out, wide, length);
		free(wide);
		add(out, " (");
		add(out, whose[from]);
		add(out, ")\n");
		count++;
	}
	if (!count)
		add(out, "none: every setting is as the game has it by itself\n");
}

/* Writes the report as UTF-8 with Windows line endings.
   Returns 0 on success or -1 on failure. A partial file may remain. */
static int write_text(const char *path, const struct wide_text *text)
{
	const int need = WideCharToMultiByte(UTF_8, 0, text->at, (int)text->length, NULL, 0, NULL, NULL);
	char *bytes = need > 0 ? (char *)malloc((size_t)need) : NULL;
	FILE *file = bytes ? fopen(path, "wb") : NULL;
	int good = file != NULL, at, end;
	if (bytes)
		WideCharToMultiByte(UTF_8, 0, text->at, (int)text->length, bytes, need, NULL, NULL);
	for (at = 0; file && at < need; at = end + 1)
	{
		for (end = at; end < need && bytes[end] != '\n'; end++)
			;
		good &= fwrite(bytes + at, 1, (size_t)(end - at), file) == (size_t)(end - at) && fwrite("\r\n", 1, 2, file) == 2;
	}
	if (file)
		good &= fclose(file) == 0;
	free(bytes);
	return good ? 0 : -1;
}

static struct wide_text own_settings;

void port_report_begin(const char *own, const char *saves)
{
	learn_names(own, saves);
	add_settings(&own_settings);
}

int port_report_write(const char *path, const char *own, const char *image, const char *check)
{
	enum { VERSION_SIZE_LIMIT = 2000 };
	struct wide_text out = {NULL, 0, 0, 0};
	char line[200], version[1400];
	size_t first, last, left_out;
	const time_t now = time(NULL);
	struct tm parts;
	long age;
	char *bytes;
	int answer;
	add(&out, REPORT_HEAD);
	if (port_host_localtime_r(&now, &parts))
	{
		snprintf(line, sizeof(line), "\nMade on %04d-%02d-%02d at %02d:%02d by make-report.cmd.\n", parts.tm_year + 1900, parts.tm_mon + 1,
			parts.tm_mday, parts.tm_hour, parts.tm_min);
		add(&out, line);
	}
	part(&out, "The build");
	snprintf(version, sizeof(version), "%s\\version.txt", own);
	bytes = file_parts(version, &first, &last, &left_out, &age);
	if (bytes && first < VERSION_SIZE_LIMIT)
		add_lines(&out, bytes, first);
	else
		add(&out, "(version.txt is not here, so the source it was made from is not known)\n");
	free(bytes);
	add_program(&out, own, image);
	part(&out, "Settings that are not the game's own");
	add_wide(&out, own_settings.at, own_settings.length);
	/* Read both logs before window.txt to learn the copy's folder.
	   Put the window's text before the logs in the report. */
	{
		struct wide_text log = {NULL, 0, 0, 0};
		add_file(&log, own, "log.txt", "The last game");
		add_file(&log, own, "log-before.txt", "The game before it");
		add_file(&out, own, "window.txt", "What the last game's window said as it opened");
		add_wide(&out, log.at, log.length);
		out.failed |= log.failed;
		free(log.at);
	}
	part(&out, "The check of this PC");
	add_lines(&out, check, strlen(check));
	answer = out.failed ? -1 : write_text(path, &out);
	free(out.at);
	return answer;
}
