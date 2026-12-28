/* Builds report.txt for check-pc.exe. Start with port_report_begin, which records the names to hide
   and the player's settings before the check changes them. port_report_write assembles the report
   and writes UTF-8.

   For the rules that remove private information, start at clean. It takes a line of wide text.
   hide applies rules for particular log messages. clean_line then checks paths, identifiers,
   addresses and names. Stable numbers let a reader follow an item across log lines.
   pc_check_test.py and linux/report_checks.py use the same report cases. */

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

/* ---- names that are replaced ---- */

struct name
{
	port_wide text[NAME_ROOM];
	size_t length;
	const char *word;
	int cut; /* a folder below which other folders are the player's: the line ends there */
};

#define NAMES 32
static struct name folders[NAMES], names[NAMES];
static int folder_count, name_count;

/* the words in which a user's or a PC's name says nothing of anybody, or is
   one of the lines' own */
static const char PLAIN[] = REPORT_PLAIN_WORDS;

static port_wide folded(port_wide letter)
{
	if (letter == '/')
		return '\\';
	if (letter >= 0x80)
		return RtlUpcaseUnicodeChar(letter);
	if (letter >= 'a' && letter <= 'z')
		return (port_wide)(letter + ('A' - 'a'));
	return letter;
}

static int is_digit(port_wide c) { return c >= '0' && c <= '9'; }
static int is_word_character(port_wide c)
{
	return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80;
}
static int is_hex(port_wide c) { return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
static int is_slash(port_wide c) { return c == '\\' || c == '/'; }

static size_t wide_length(const port_wide *text)
{
	size_t length = 0;
	while (text[length])
		length++;
	return length;
}

static int begins(const port_wide *line, size_t length, size_t at, const port_wide *name, size_t size)
{
	size_t i;
	if (at > length || length - at < size)
		return 0;
	for (i = 0; i < size; i++)
		if (folded(line[at + i]) != folded(name[i]))
			return 0;
	return 1;
}

static int begins_words(const port_wide *line, size_t length, size_t at, const char *words)
{
	size_t i;
	for (i = 0; words[i]; i++)
		if (at + i >= length || folded(line[at + i]) != folded((unsigned char)words[i]))
			return 0;
	return 1;
}

/* Records a name and its replacement, longest names first so a folder
   matches before its parent. If the name is already present, keep the
   first replacement. Cut the line if either entry calls for it. */
static void put_name(struct name *list, int *count, const port_wide *text, size_t length, const char *word, int cut)
{
	int i, at;
	if (!length || length >= NAME_ROOM)
		return;
	for (i = 0; i < *count; i++)
		if (list[i].length == length && begins(text, length, 0, list[i].text, length))
		{
			list[i].cut |= cut;
			return;
		}
	if (*count == NAMES)
		return;
	for (at = 0; at < *count && list[at].length >= length; at++)
		;
	for (i = *count; i > at; i--)
		list[i] = list[i - 1];
	memset(&list[at], 0, sizeof(list[at]));
	memcpy(list[at].text, text, length * sizeof(*text));
	list[at].length = length;
	list[at].word = word;
	list[at].cut = cut;
	++*count;
}

/* Returns true for a path that names a folder below a root.
   A drive or network share alone says nothing about the folders on it. */
static int is_folder(const port_wide *path, size_t length)
{
	size_t at = 0;
	if (begins_words(path, length, 0, "\\\\?\\"))
		at = begins_words(path, length, 4, "UNC\\") ? 8 : 4;
	if (at == 8 || begins_words(path, length, at, "\\\\"))
	{
		int parts = 0;
		for (; at < length; at++)
			if (!is_slash(path[at]) && (!at || is_slash(path[at - 1])))
				parts++;
		return parts > 2;
	}
	return length > at + 1 && (is_slash(path[at]) || (length > at + 3 && path[at + 1] == ':' && is_slash(path[at + 2])));
}

/* a folder, by its name as it is given, its long and its short one */
static void put_folder(const port_wide *path, const char *word, int cut)
{
	port_wide other[NAME_ROOM];
	size_t length;
	int form;
	for (form = 0; form < 3; form++)
	{
		if (form)
		{
			const unsigned long got = form == 1 ? GetLongPathNameW(path, other, NAME_ROOM) : GetShortPathNameW(path, other, NAME_ROOM);
			if (!got || got >= NAME_ROOM)
				continue;
		}
		else if (wide_length(path) < NAME_ROOM)
			memcpy(other, path, (wide_length(path) + 1) * sizeof(*other));
		else
			continue;
		length = wide_length(other);
		while (length && (is_slash(other[length - 1]) || other[length - 1] == ' '))
			length--;
		if (is_folder(other, length))
			put_name(folders, &folder_count, other, length, word, cut);
		else if (!form)
			return;
	}
}

static int one_of(const port_wide *name, size_t length, const char *at)
{
	size_t i, word;
	for (; *at; at += word + (at[word] == ' '))
	{
		word = strcspn(at, " ");
		for (i = 0; word == length && i < length && folded(name[i]) == folded((unsigned char)at[i]); i++)
			;
		if (word == length && i == length)
			return 1;
	}
	return 0;
}

/* a person's or a PC's name, and with PARTS each word of it */
static void put_person(const port_wide *name, const char *word, int parts)
{
	const size_t length = wide_length(name);
	size_t at = 0, end;
	if (length >= 2 && !one_of(name, length, PLAIN))
		put_name(names, &name_count, name, length, word, 0);
	while (parts && at < length)
	{
		while (at < length && !is_word_character(name[at]))
			at++;
		for (end = at; end < length && is_word_character(name[end]); end++)
			;
		if (end >= at + 2 && !one_of(name + at, end - at, PLAIN))
			put_name(names, &name_count, name + at, end - at, word, 0);
		at = end;
	}
}

static int environment(const char *name, port_wide *value)
{
	port_wide wide[64];
	size_t i = 0;
	unsigned long length;
	do
		wide[i] = (unsigned char)name[i];
	while (name[i++]);
	length = GetEnvironmentVariableW(wide, value, NAME_ROOM);
	return length > 0 && length < NAME_ROOM;
}

/* what stands for a letter nobody can read */
#define UNREAD 0xfffd

/* Converts bytes to wide text, trying UTF-8 and then the Windows code page. If both fail,
   it keeps ASCII and replaces each other byte with UNREAD. The caller frees the result.
   *length excludes the terminating zero. */
static port_wide *widened(const char *from, size_t size, size_t *length)
{
	unsigned int letters = UTF_8;
	int need = size ? MultiByteToWideChar(letters, MB_ERR_INVALID_CHARS, from, (int)size, NULL, 0) : 0, i;
	port_wide *text;
	if (size && need <= 0 && GetACP() != UTF_8)
	{
		letters = CP_ACP;
		need = MultiByteToWideChar(letters, MB_ERR_INVALID_CHARS, from, (int)size, NULL, 0);
	}
	text = (port_wide *)malloc(((need > 0 ? (size_t)need : size) + 1) * sizeof(*text));
	if (!text)
		return NULL;
	if (need > 0)
		MultiByteToWideChar(letters, 0, from, (int)size, text, need);
	else
		for (need = (int)size, i = 0; i < need; i++)
			text[i] = (unsigned char)from[i] < 0x80 ? (port_wide)from[i] : UNREAD;
	text[need] = 0;
	*length = (size_t)need;
	return text;
}

static void put_folder_of(const char *path, const char *word)
{
	size_t length;
	port_wide *wide = path && *path ? widened(path, strlen(path), &length) : NULL;
	if (wide)
		put_folder(wide, word, 0);
	free(wide);
}

/* the last part of a path */
static const port_wide *last_part(const port_wide *path)
{
	const port_wide *at, *last = path;
	for (at = path; *at; at++)
		if (is_slash(*at) && at[1])
			last = at + 1;
	return last;
}

/* Records the user's home folder and name to hide in the report. Under Wine it also
   records the host's home folder, given as \??\unix/... or \??\Z:\...
   It takes the last part of each path for the user's name. */
static void learn_home(void)
{
	port_wide value[NAME_ROOM], drive[NAME_ROOM + 4];
	if (environment("USERPROFILE", value))
	{
		put_folder(value, "(home)", 1);
		put_person(last_part(value), "(user)", 0);
	}
	if (environment("WINEHOMEDIR", value) && wide_length(value) > 8)
	{
		const int has_unix_prefix = value[4] == 'u' && value[7] == 'x';
		const port_wide *path = value + (has_unix_prefix ? 8 : 4);
		drive[0] = 'Z';
		drive[1] = ':';
		memcpy(drive + (has_unix_prefix ? 2 : 0), path, (wide_length(path) + 1) * sizeof(*value));
		put_folder(drive, "(home)", 1);
		put_folder(drive + 2, "(home)", 1);
		put_person(last_part(value), "(user)", 0);
	}
}

static void learn_pc(void)
{
	enum { ComputerNameMax = 8 };
	static const char *const settings[] = {"USERDOMAIN", "USERDOMAIN_ROAMINGPROFILE", "COMPUTERNAME"};
	int (__stdcall *name_of)(int, port_wide *, unsigned long *) = NULL;
	port_wide value[NAME_ROOM];
	unsigned long size = NAME_ROOM;
	void *library;
	size_t i;
	int kind;
	for (i = 0; i < sizeof(settings) / sizeof(settings[0]); i++)
		if (environment(settings[i], value))
			put_person(value, "(this PC)", 0);
	if (GetComputerNameW(value, &size))
		put_person(value, "(this PC)", 0);
	/* its name on the network, which may be longer (3: whole, 1: its first part) */
	library = dlopen("kernel32.dll", RTLD_NOW);
	if (library)
		*(void **)&name_of = dlsym(library, "GetComputerNameExW");
	for (kind = 0; name_of && kind < ComputerNameMax; kind++)
	{
		size = NAME_ROOM;
		if (name_of(kind, value, &size) && size)
			put_person(value, "(this PC)", 0);
	}
}

static void learn_user(void)
{
	enum { NameDisplay = 3 };
	unsigned char (__stdcall *name_of)(int, port_wide *, unsigned long *) = NULL;
	port_wide value[NAME_ROOM];
	unsigned long size = NAME_ROOM;
	void *library;
	if (environment("USERNAME", value))
		put_person(value, "(user)", 0);
	if (environment("WINEUSERNAME", value))
		put_person(value, "(user)", 0);
	/* the name Windows shows for the user, a person's as a rule. (The test has
	   no way to give Wine's user one, so it names it) */
	if (environment("PORT_PC_CHECK_NAME", value))
		put_person(value, "(user)", 1);
	library = dlopen("secur32.dll", RTLD_NOW);
	if (library)
		*(void **)&name_of = dlsym(library, "GetUserNameExW");
	if (name_of && name_of(NameDisplay, value, &size) && size)
		put_person(value, "(user)", 1);
}

static void learn_names(const char *own, const char *saves)
{
	put_folder_of(own, "(the port's folder)");
	put_folder_of(saves, "(saves)");
	put_folder_of(port_setting("HALO2_PORT_DRIVE_D"), "(your copy of the game)");
	learn_home();
	learn_user(); /* before the PC, which may have the same name: the first word stays */
	learn_pc();
}

/* ---- one line made clean ---- */

/* Number each kind separately. Repeated matches keep their number.
   Items that do not fit in the table get a label without a number. */
enum replacement_kind { AN_ADDRESS, A_NUMBER, A_MAP_FILE, A_FILM_FILE, REPLACEMENT_KINDS };
static const char *const replacement_labels[REPLACEMENT_KINDS] = {"address", "number", "map file", "film file"};
#define MAX_REPLACEMENTS 128
static struct
{
	port_wide text[120];
	size_t length;
	enum replacement_kind kind;
	unsigned long number;
} replacements[MAX_REPLACEMENTS];
static unsigned long replacement_numbers[REPLACEMENT_KINDS];
static int replacement_count;

static void put_replacement(struct wide_text *out, enum replacement_kind kind, const port_wide *text, size_t length)
{
	int i;
	for (i = 0; i < replacement_count; i++)
		if (replacements[i].kind == kind && replacements[i].length == length &&
			begins(text, length, 0, replacements[i].text, length))
			break;
	if (i == replacement_count && i < MAX_REPLACEMENTS &&
		length <= sizeof(replacements[0].text) / sizeof(replacements[0].text[0]))
	{
		memcpy(replacements[i].text, text, length * sizeof(*text));
		replacements[i].length = length;
		replacements[i].kind = kind;
		replacements[i].number = ++replacement_numbers[kind];
		replacement_count++;
	}
	add(out, "(");
	add(out, replacement_labels[kind]);
	if (i < replacement_count)
		add_number(out, " %lu", replacements[i].number);
	add(out, ")");
}

static int all_hex(const port_wide *line, size_t length, size_t at, size_t count)
{
	size_t i;
	for (i = 0; i < count; i++)
		if (at + i >= length || !is_hex(line[at + i]))
			return 0;
	return 1;
}

/* Only ASCII letters and digits join an address, number or path to the
   surrounding text. Japanese and Chinese text may have no spaces around it. */
static int is_letter_or_digit(port_wide c) { return c < 0x80 && is_word_character(c); }
static int is_of_word(port_wide c)
{
	return c != ' ' && c != '\t' && c != ',' && c != ';' && c != '"' && c != '\'' && c != '(' && c != ')';
}

static size_t run_of(const port_wide *line, size_t length, size_t at, int (*in)(port_wide))
{
	size_t end = at;
	while (end < length && in(line[end]))
		end++;
	return end - at;
}

static size_t spaces(const port_wide *line, size_t length, size_t at)
{
	while (at < length && (line[at] == ' ' || line[at] == '\t'))
		at++;
	return at;
}

/* the length of "serial number: " and its like, 0 where no such words are */
static size_t serial_words(const port_wide *line, size_t length, size_t at)
{
	size_t i = at, after, separator_start;
	int allows_space = 1;
	if (begins_words(line, length, at, "serial"))
	{
		i += 6;
		allows_space = 0;
	}
	else if (begins_words(line, length, at, "s/n"))
		i += 3;
	else if (begins_words(line, length, at, "sn"))
		i += 2;
	else
		return 0;
	after = i + (i < length && (line[i] == ' ' || line[i] == '_' || line[i] == '-'));
	if (begins_words(line, length, after, "number"))
	{
		i = after + 6;
		allows_space = 1;
	}
	else if (begins_words(line, length, after, "no") || begins_words(line, length, after, "nr"))
	{
		i = after + 2;
		i += i < length && line[i] == '.';
		allows_space = 1;
	}
	i += i < length && (line[i] == '"' || line[i] == '\'');
	after = spaces(line, length, i);
	separator_start = after;
	while (after < length && (line[after] == ':' || line[after] == '=' || line[after] == '#'))
		after++;
	if (after == separator_start)
	{
		if (begins_words(line, length, after, "is "))
			after += 3;
		else if (!allows_space || after == i)
			return 0;
	}
	after = spaces(line, length, after);
	after += after < length && (line[after] == '"' || line[after] == '\'' || line[after] == '(');
	return after - at;
}

/* Finds a serial number after its label and gives its length if it contains a digit. */
static size_t announced_number(const port_wide *line, size_t length, size_t at, size_t *keep)
{
	size_t found, i;
	*keep = serial_words(line, length, at);
	found = *keep ? run_of(line, length, at + *keep, is_of_word) : 0;
	for (i = 0; i < found; i++)
		if (is_digit(line[at + *keep + i]))
			return found;
	return 0;
}

static size_t device_number(const port_wide *line, size_t length, size_t at, size_t *keep)
{
	*keep = 0;
	if (begins_words(line, length, at, "usb-"))
		*keep = 4;
	else if (begins_words(line, length, at, "by-") && !begins_words(line, length, at, "by-hand.txt"))
		*keep = 3;
	else if (begins_words(line, length, at, "vid_"))
	{
		const size_t end = at + 4 + run_of(line, length, at + 4, is_hex);
		if (begins_words(line, length, end, "&pid_"))
			*keep = end + 5 + run_of(line, length, end + 5, is_hex) - at;
	}
	return *keep ? run_of(line, length, at + *keep, is_of_word) : 0;
}

/* S-1-5-21-... */
static size_t account_number(const port_wide *line, size_t length, size_t at)
{
	size_t end = at + 3, groups = 0;
	if (!begins_words(line, length, at, "S-1-"))
		return 0;
	for (; end + 1 < length && line[end] == '-' && is_digit(line[end + 1]); groups++)
		end += 1 + run_of(line, length, end + 1, is_digit);
	return groups > 1 ? end - at : 0;
}

/* letters and digits in groups: 8-4-4-4-12, a disk's 4-4, a product's fives */
static size_t grouped_number(const port_wide *line, size_t length, size_t at)
{
	size_t size[8] = {0}, groups = 0, fives = 0, end;
	int hex = 1;
	for (end = at; groups < 8; end++)
	{
		size[groups] = run_of(line, length, end, is_letter_or_digit);
		hex &= run_of(line, length, end, is_hex) == size[groups];
		end += size[groups++];
		if (end + 1 >= length || line[end] != '-' || !is_letter_or_digit(line[end + 1]))
			break;
	}
	if (end < length && is_letter_or_digit(line[end]))
		return 0;
	while (fives < groups && size[fives] == 5)
		fives++;
	if ((hex && groups == 5 && size[0] == 8 && size[1] == 4 && size[2] == 4 && size[3] == 4 && size[4] == 12) ||
		(hex && groups == 2 && size[0] == 4 && size[1] == 4) || (groups >= 4 && fives == groups))
		return end - at;
	return 0;
}

/* Finds a possible identifier made of capital letters and digits and gives its length.
   It requires a letter beyond F and excludes color formats such as R32G32B32A32. */
static size_t capitals_number(const port_wide *line, size_t length, size_t at)
{
	enum { MIN_IDENTIFIER_LENGTH = 10, MIN_IDENTIFIER_DIGITS = 3 };
	int digits = 0, has_letter_beyond_f = 0, looks_like_color_format = 1;
	size_t end;
	for (end = at; end < length && (is_digit(line[end]) || (line[end] >= 'A' && line[end] <= 'Z')); end++)
	{
		digits += is_digit(line[end]);
		has_letter_beyond_f |= line[end] >= 'G';
		looks_like_color_format &= is_digit(line[end]) ? end > at : end + 1 < length && is_digit(line[end + 1]);
	}
	if (end - at < MIN_IDENTIFIER_LENGTH || digits < MIN_IDENTIFIER_DIGITS ||
		!has_letter_beyond_f || looks_like_color_format)
		return 0;
	return end == length || !is_letter_or_digit(line[end]) ? end - at : 0;
}

/* Match disk, device and account identifiers at AT. Return the length
   to hide, or 0 for no match. Where present, *keep counts the characters
   to copy before the identifier. */
static size_t identifier_length(const port_wide *line, size_t length, size_t at, size_t *keep)
{
	size_t found = announced_number(line, length, at, keep);
	if (!found)
		found = device_number(line, length, at, keep);
	if (found)
		return found;
	*keep = 0;
	found = account_number(line, length, at);
	if (!found)
		found = grouped_number(line, length, at);
	return found ? found : capitals_number(line, length, at);
}

/* a row of single bytes that begins at AT: six or more with a space between
   them, or four with 0x; its length, or 0 */
static size_t byte_row(const port_wide *line, size_t length, size_t at)
{
	const size_t sign = at + 1 < length && line[at] == '0' && (line[at + 1] == 'x' || line[at + 1] == 'X') ? 2 : 0;
	size_t end = at, next = at, count = 0;
	while (all_hex(line, length, next + sign, 2) &&
		(!sign || (line[next] == '0' && (line[next + 1] == 'x' || line[next + 1] == 'X'))) &&
		(next + sign + 2 == length || !is_letter_or_digit(line[next + sign + 2])))
	{
		end = next + sign + 2;
		count++;
		next = end + (sign && end < length && line[end] == ',');
		if (next >= length || line[next++] != ' ')
			break;
	}
	return count >= (sign ? 4u : 6u) ? end - at : 0;
}

static int is_of_page(port_wide c) { return c != ' ' && c != '\t' && c != '"' && c != '\'' && c != '<' && c != '>'; }
static int is_of_host(port_wide c) { return is_letter_or_digit(c) || c == '-'; }

/* the length of a page's address, or of a computer's name in a home network */
static size_t name_address(const port_wide *line, size_t length, size_t at)
{
	size_t end = at, found, part = at, last = at;
	while (end < length && (is_letter_or_digit(line[end]) || line[end] == '+' || line[end] == '.' || line[end] == '-'))
		end++;
	if (end > at && !is_digit(line[at]) && begins_words(line, length, end, "://") &&
		(found = run_of(line, length, end + 3, is_of_page)) != 0)
	{
		for (end += 3 + found; strchr(".,;:)", (char)line[end - 1]) && line[end - 1] < 0x80; end--)
			;
		return end - at;
	}
	/* The last part names the network. A lone .box or .private may
	   just as well be a file's ending. */
	end = at + run_of(line, length, at, is_of_host);
	while (end > at && end + 1 < length && line[end] == '.' && is_of_host(line[end + 1]))
	{
		last = part;
		part = end + 1;
		end = part + run_of(line, length, part, is_of_host);
	}
	if (part == at || (end < length && line[end] == '_'))
		return 0;
	if (one_of(line + part, end - part, "local lan home localdomain internal intranet localnet homenet homelan homegroup router") ||
		(last > at && (one_of(line + part, end - part, "box private") ||
			one_of(line + last, end - last, "home.arpa mshome.net speedport.ip"))))
		return end - at;
	return 0;
}

static size_t email_length(const port_wide *line, size_t length, size_t at)
{
	size_t end, i;
	/* a mailbox: a name, the sign, a place with a dot */
	for (end = at; end < length && (is_word_character(line[end]) || line[end] == '.' || line[end] == '_' ||
			line[end] == '%' ||
		line[end] == '+' || line[end] == '-'); end++)
		;
	if (end > at && end < length && line[end] == '@')
	{
		int dot = 0;
		for (i = end + 1; i < length && (is_word_character(line[i]) || line[i] == '.' || line[i] == '-'); i++)
			dot |= line[i] == '.' && i > end + 1 && line[i - 1] != '.' && i + 2 < length &&
				is_word_character(line[i + 1]) && !is_digit(line[i + 1]) && is_word_character(line[i + 2]);
		while (line[i - 1] == '.' || line[i - 1] == '-')
			i--;
		if (dot)
			return i - at;
	}
	return 0;
}

static size_t hex_bytes_length(const port_wide *line, size_t length, size_t at)
{
	size_t end = at + run_of(line, length, at, is_hex), i;
	if (end - at >= 12 && (end == length || !is_letter_or_digit(line[end])))
		return end - at;
	if (begins_words(line, length, at, "0x") && (i = run_of(line, length, at + 2, is_hex)) >= 12 &&
		(at + 2 + i == length || !is_letter_or_digit(line[at + 2 + i])))
		return 2 + i;
	return byte_row(line, length, at);
}

enum { MAC_PAIRS = 6, MAC_LENGTH = MAC_PAIRS * 3 - 1 };

/* Whether six pairs of hexadecimal digits begin at AT, with any of these separators between them.
   The caller decides what may follow the address. */
static int matches_mac(const port_wide *line, size_t length, size_t at, const char *separators)
{
	size_t pair;
	if (at > length || length - at < MAC_LENGTH)
		return 0;
	for (pair = 0; pair < MAC_PAIRS; pair++)
	{
		if (pair)
		{
			const port_wide separator = line[at++];
			if (!separator || separator >= 0x80 || !strchr(separators, (char)separator))
				return 0;
		}
		if (!all_hex(line, length, at, 2))
			return 0;
		at += 2;
	}
	return 1;
}

static size_t ipv6_or_mac_length(const port_wide *line, size_t length, size_t at)
{
	size_t end, i, digits, marks;
	int twice, group_too_long;
	/* groups of hexadecimal digits: a network card's number has six of two, an
	   address eight, or fewer and "::" */
	for (end = at; end < length && (is_hex(line[end]) || line[end] == ':'); end++)
		;
	if (end == length || !is_letter_or_digit(line[end]))
	{
		if (end > at + 1 && line[end - 1] == ':' && line[end - 2] != ':')
			end--; /* a sentence's own */
		for (i = at, marks = digits = 0, twice = group_too_long = 0; i < end; i++)
		{
			digits = line[i] == ':' ? 0 : digits + 1;
			marks += line[i] == ':';
			twice |= i > at && line[i] == ':' && line[i - 1] == ':';
			group_too_long |= digits > 4;
		}
		if (end - at == MAC_LENGTH && matches_mac(line, end, at, ":"))
			return MAC_LENGTH;
		if (!group_too_long && end - at > 2 && (twice || marks == 7))
		{
			/* (an older address may stand at its end, ::ffff:1.2.3.4) */
			while (twice && end + 1 < length && line[end] == '.' && is_digit(line[end + 1]))
				for (end++; end < length && is_digit(line[end]); end++)
					;
			return end - at;
		}
	}
	if (matches_mac(line, length, at, "-_") &&
		(at + MAC_LENGTH == length || !is_letter_or_digit(line[at + MAC_LENGTH])))
		return MAC_LENGTH;
	return 0;
}

static size_t ipv4_length(const port_wide *line, size_t length, size_t at)
{
	size_t i, count, digits;
	unsigned long value;
	/* four numbers with dots between them */
	for (i = at, count = 0; count < 4; count++)
	{
		for (value = 0, digits = 0; i < length && is_digit(line[i]) && digits < 4; i++, digits++)
			value = value * 10 + (unsigned long)(line[i] - '0');
		if (!digits || digits > 3 || value > 255)
			return 0;
		if (count < 3 && (i >= length || line[i++] != '.'))
			return 0;
	}
	return i < length && (is_letter_or_digit(line[i]) || (line[i] == '.' && i + 1 < length && is_digit(line[i + 1]))) ? 0 : i - at;
}

/* Match in report order. Byte dumps are omitted, while addresses get
   a stable number so the same address can be recognized across lines. */
static size_t address_length(const port_wide *line, size_t length, size_t at, int *bytes)
{
	size_t found;
	*bytes = 0;
	found = email_length(line, length, at);
	if (!found)
		found = name_address(line, length, at);
	if (found)
		return found;
	found = hex_bytes_length(line, length, at);
	if (found)
	{
		*bytes = 1;
		return found;
	}
	found = ipv6_or_mac_length(line, length, at);
	return found ? found : ipv4_length(line, length, at);
}

/* whether the folder that begins at AT is one of the system's own */
static int is_systems(const port_wide *line, size_t length, size_t at)
{
	static const char *const own[] = {"\\Windows\\", "\\Program Files\\", "\\Program Files (x86)\\", "\\ProgramData\\Microsoft\\"};
	size_t i;
	for (i = 0; i < sizeof(own) / sizeof(own[0]); i++)
		if (begins_words(line, length, at + 2, own[i]))
			return 1;
	return 0;
}

/* Returns true if the text at AT looks like a host path to hide.
   Wine logs can contain paths from the host system. Common system
   directories such as /usr and /lib are exempt. */
static int is_host_path_to_hide(const port_wide *line, size_t length, size_t at)
{
	size_t end;
	if (at + 1 >= length || line[at] != '/' || line[at + 1] == ' ' || line[at + 1] == ',' || line[at + 1] == ';')
		return 0;
	for (end = at + 1; end < length && ((line[end] >= 'a' && line[end] <= 'z') || is_digit(line[end])); end++)
		;
	if ((end == length || is_slash(line[end]) || !is_of_word(line[end])) &&
		one_of(line + at + 1, end - at - 1, "usr lib lib32 lib64 etc dev proc sys bin sbin"))
		return 0;
	return 1;
}

#define LEFT_OUT "(a folder: the rest of this line is left out)"

static int is_of_file(port_wide c) { return is_of_word(c) && !is_slash(c) && c != ':'; }

/* the map files every copy of the game has, named by the port itself */
static int is_needed(const port_wide *name, size_t length)
{
	return one_of(name, length, "mainmenu shared single_player_shared");
}

/* the length of a map file's name without its ".map" that begins at AT, or 0 */
static size_t map_name(const port_wide *line, size_t length, size_t at)
{
	size_t end = at + run_of(line, length, at, is_of_file);
	for (; end > at + 4; end--)
		if (begins_words(line, end, end - 4, ".map") && (end == length || !is_letter_or_digit(line[end])))
			return end - 4 - at;
	return 0;
}

static size_t find_words(const port_wide *line, size_t length, size_t at, const char *words)
{
	while (at < length && !begins_words(line, length, at, words))
		at++;
	return at;
}

/* Some log lines quote names with spaces or text from the game's files.
   ONLY selects lines by prefix. Replace the text between FROM and TO
   with WORDS. NULL selects a numbered map or film label. */
#define FILM_LINE "film: "
#define FILM_END ".bik: "
#define MAP_END ".map"
#define NAMELESS "(its name is left out)"
struct rule { const char *only, *from, *to, *words; };
static const struct rule rules[] = {
	{LOG_DATA, " game data: the font ", " is missing from ", NAMELESS},
	{LOG_DATA, " game data: the font ", " in ", NAMELESS},
	{LOG_DATA, " of another build of the game (", "): ", "left out"},
	{LOG_DATA, " map files (", " and others)", NULL},
	{LOG_DATA, " game data: ", MAP_END " ", NULL},
	{FILM_LINE, FILM_LINE, FILM_END, NULL}, /* (with the console's folder: the rest of the line says what happened) */
	{"", " map for \"", "\" (", NAMELESS},
	{"", " mouse map \"", "\" (", NAMELESS}
};

/* Checks whether the report should hide a map name and removes ".map" from its length.
   It leaves the name alone if it contains a slash or an opening parenthesis or names
   a file that every copy of the game has. */
static int is_map_to_hide(const port_wide *line, size_t start, size_t *size)
{
	size_t at;
	const size_t end = start + *size;
	if (*size > 4 && begins_words(line, end, end - 4, MAP_END))
		*size -= 4;
	for (at = start; at < end; at++)
		if (is_slash(line[at]) || line[at] == '(')
			return 0;
	return !is_needed(line + start, *size);
}

/* Finds the name a rule calls for replacing in a line, or returns 0 if there is none.
   *start and *size select the name. *rest says where to resume copying the line,
   skipping the file extension too. */
static int rule_finds(const struct rule *rule, const port_wide *line, size_t length,
	size_t *start, size_t *size, size_t *rest)
{
	size_t end;
	if (!begins_words(line, length, 0, rule->only))
		return 0;
	*start = find_words(line, length, 0, rule->from);
	if (*start == length)
		return 0;
	*start += strlen(rule->from);
	end = find_words(line, length, *start, rule->to);
	if (end == length)
		return 0;
	*size = end - *start;
	/* (a file's name goes with its ending) */
	*rest = rule->to[0] == '.' ? end + 4 : end;
	if (strcmp(rule->only, FILM_LINE) == 0)
		return 1;
	if (!rule->words)
		return is_map_to_hide(line, *start, size);
	/* the port's own words there, or this report's */
	return !(*size == 7 && begins_words(line, end, *start, "default")) && !begins_words(line, end, *start, "(its name ");
}

/* Returns a copy of LINE with the names found by the rules replaced.
   The caller frees the copy. If no rule matches, return NULL and leave
   *length unchanged. The copy has *length characters and no terminating
   zero. If a replacement runs out of memory, set *length to zero so the
   caller omits the line. Free any buffer returned in that case too. */
static port_wide *hide(const port_wide *line, size_t *length)
{
	port_wide *last = NULL;
	size_t i;
	for (i = 0; i < sizeof(rules) / sizeof(rules[0]); i++)
	{
		struct wide_text out = {NULL, 0, 0, 0};
		size_t start, size, rest;
		if (!rule_finds(&rules[i], line, *length, &start, &size, &rest))
			continue;
		add_wide(&out, line, start);
		if (rules[i].words)
			add(&out, rules[i].words);
		else
			put_replacement(&out, strcmp(rules[i].only, FILM_LINE) == 0 ? A_FILM_FILE : A_MAP_FILE, line + start, size);
		add_wide(&out, line + rest, *length - rest);
		if (out.failed)
		{
			/* (no memory: the line is left out, which gives nothing away) */
			free(out.at);
			*length = 0;
			return last ? last : (port_wide *)calloc(1, sizeof(*last));
		}
		free(last);
		line = last = out.at;
		*length = out.length;
	}
	return last;
}

#define STACK_PREFIX "; stack words:"
enum { STACK_WORD_WIDTH = sizeof(" 0x00000000") - 1 };

static size_t base, span;

/* Copies the stack words that point inside the program and reports how many
   it leaves out. Returns the position after the last word it scans.
   add_program reads the image base and size from the executable. */
static size_t add_stack_words(struct wide_text *out, const port_wide *line, size_t length, size_t at)
{
	unsigned long left = 0;
	size_t i;
	while (at + STACK_WORD_WIDTH <= length && line[at] == ' ' && line[at + 1] == '0' && line[at + 2] == 'x')
	{
		unsigned long word = 0;
		for (i = at + sizeof(" 0x") - 1; i < at + STACK_WORD_WIDTH; i++)
			word = word << 4 | (unsigned long)(is_digit(line[i]) ? line[i] - '0' : (folded(line[i]) - 'A' + 10) & 15);
		if (word - base < span)
			add_wide(out, line + at, STACK_WORD_WIDTH);
		else
			left++;
		at += STACK_WORD_WIDTH;
	}
	add_number(out, " (%lu that are no place in the program are left out)", left);
	return at;
}

/* Returns true if the path can end at AT. A period may end the sentence
   or be part of a longer folder name. A space may belong to the name
   too if a slash follows in the next few words. */
static int path_end(const port_wide *line, size_t length, size_t at)
{
	if (at < length && line[at] == '.')
		at++;
	if (at == length)
		return 1;
	if (line[at] != ' ')
		return line[at] < 128 && strchr("\t,\"':;)]}>", (char)line[at]);
	for (at++; at < length && (line[at] >= 128 || !strchr("\t,\"':;]}>", (char)line[at])); at++)
		if (is_slash(line[at]))
			return line[at - 1] == ' ';
	return 1;
}

static int file_letter(port_wide c) { return is_letter_or_digit(c) || c == '-' || c == '_'; }

/* Below a known folder, only names the port gives its folders, and at
   most one plain file. Leave the file to the usual rules for maps, etc. */
static int may_follow(const port_wide *line, size_t length, size_t at)
{
	size_t end, i;
	int j;
	while (at < length)
	{
		end = at + run_of(line, length, at, file_letter);
		if (end == at)
			return 0;
		if (one_of(line + at, end - at, "maps bink fonts drives d n t u z cache sgf halo2-port"))
		{
			if (end < length && is_slash(line[end]))
			{
				at = end + 1;
				continue;
			}
			if (path_end(line, length, end))
				return 1;
		}
		while (end < length && (line[end] == ' ' || file_letter(line[end])))
			end++;
		if (end + 1 >= length || line[end] != '.' || !is_letter_or_digit(line[end + 1]))
			return 0;
		end += 1 + run_of(line, length, end + 1, is_letter_or_digit);
		for (i = at; i < end; i++)
			for (j = 0; j < name_count; j++)
				if (begins(line, end, i, names[j].text, names[j].length))
					return 0;
		return path_end(line, length, end);
	}
	return 1;
}

/* Each cleaner returns the next position, or at if nothing matched.
   For an unsafe path omit the rest of the line too. A space can be part
   of a folder name, so there is no reliable place to resume. */
static size_t clean_path_at(struct wide_text *out, const port_wide *line, size_t length, size_t at)
{
	int i;
	if (begins_words(line, length, at, "\\\\?\\") && at + 5 < length && line[at + 5] == ':')
	{
		add_wide(out, line + at, 4); /* what a long path has in front */
		at += 4;
		return at;
	}
	for (i = 0; i < folder_count; i++)
		if (begins(line, length, at, folders[i].text, folders[i].length))
			break;
	if (i < folder_count)
	{
		at += folders[i].length;
		if (at < length && !is_slash(line[at]) && !path_end(line, length, at))
		{
			add(out, LEFT_OUT); /* another folder with the same beginning */
			return length;
		}
		add(out, folders[i].word);
		if (at < length && is_slash(line[at]))
		{
			add_wide(out, line + at++, 1);
			if (at < length && (folders[i].cut || !may_follow(line, length, at)))
			{
				add(out, LEFT_OUT);
				return length;
			}
		}
		return at;
	}
	if (at + 2 < length && line[at + 1] == ':' && is_word_character(line[at]) && !is_digit(line[at]) &&
			is_slash(line[at + 2]))
	{
		if (!is_systems(line, length, at))
		{
			add(out, LEFT_OUT);
			return length;
		}
		add_wide(out, line + at, 3);
		at += 3;
		return at;
	}
	if (at + 2 < length && is_slash(line[at]) && is_slash(line[at + 1]))
	{
		add(out, LEFT_OUT); /* a folder on another PC */
		return length;
	}
	if (is_host_path_to_hide(line, length, at) || begins_words(line, length, at, "file://"))
	{
		add(out, LEFT_OUT);
		return length;
	}
	return at;
}

static size_t clean_identifier_at(struct wide_text *out, const port_wide *line, size_t length, size_t at, int start)
{
	size_t found, keep;
	int bytes;
	if (start && (found = map_name(line, length, at)) != 0)
	{
		if (is_needed(line + at, found))
			add_wide(out, line + at, found + 4);
		else
			put_replacement(out, A_MAP_FILE, line + at, found);
		at += found + 4;
		return at;
	}
	if (start && (found = identifier_length(line, length, at, &keep)) != 0)
	{
		add_wide(out, line + at, keep);
		put_replacement(out, A_NUMBER, line + at + keep, found);
		at += keep + found;
		return at;
	}
	if ((start || line[at] == ':') && (found = address_length(line, length, at, &bytes)) != 0)
	{
		if (bytes)
			add(out, "(bytes left out)");
		else
			put_replacement(out, AN_ADDRESS, line + at, found);
		at += found;
		return at;
	}
	return at;
}

static size_t clean_name_at(struct wide_text *out, const port_wide *line, size_t length, size_t at, int first)
{
	enum { MIN_NAME_LENGTH_INSIDE_WORD = 5 };
	size_t found;
	int i;
	for (i = 0; i < name_count; i++)
	{
		const size_t end = at + names[i].length;
		if (begins(line, length, at, names[i].text, names[i].length) &&
			(names[i].length >= MIN_NAME_LENGTH_INSIDE_WORD ||
				(first && (end == length || !is_word_character(line[end])))))
			break;
	}
	if (i < name_count)
	{
		at += names[i].length;
		add(out, names[i].word);
		return at;
	}
	/* a word with letters nobody can read may be a name */
	for (found = at; first && found < length && is_word_character(line[found]) && line[found] != UNREAD; found++)
		;
	if (first && found < length && line[found] == UNREAD)
	{
		while (at < length && is_word_character(line[at]))
			at++;
		add(out, "(a word left out)");
		return at;
	}
	return at;
}

static void clean_line(struct wide_text *out, const port_wide *line, size_t length)
{
	size_t at = 0;
	while (at < length)
	{
		/* first marks a word boundary for names. start also allows a path
		   or identifier immediately after a non-ASCII character. */
		const int first = !at || !is_word_character(line[at - 1]), start = !at || !is_letter_or_digit(line[at - 1]);
		size_t next = start ? clean_path_at(out, line, length, at) : at;
		if (next == at)
			next = clean_identifier_at(out, line, length, at, start);
		if (next == at)
			next = clean_name_at(out, line, length, at, first);
		if (next != at)
		{
			at = next;
			continue;
		}
		if (begins_words(line, length, at, STACK_PREFIX " 0x"))
		{
			add(out, STACK_PREFIX);
			at = add_stack_words(out, line, length, at + sizeof(STACK_PREFIX) - 1);
			continue;
		}
		add_wide(out, line + at, 1);
		at++;
	}
}

static void clean(struct wide_text *out, port_wide *line, size_t length)
{
	/* Drop controls before looking for names: it can join two halves of one. */
	size_t i, kept = 0;
	port_wide *shorter;
	for (i = 0; i < length; i++)
		if (line[i] >= ' ' || line[i] == '\t')
			line[kept++] = line[i];
	length = kept;
	shorter = hide(line, &length);
	clean_line(out, shorter ? shorter : line, length);
	free(shorter);
}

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

/* many lines, each made clean */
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
		/* A bare label followed by LF is skipped. A trailing CR counts as an empty path. */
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
				/* (its first letter is nowhere else in it) */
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
   name with the one in play.cmd. The file size and the checksum from the
   shell's cksum command help identify a build and detect a changed or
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
				base = *(const unsigned long *)(block + header + PE_IMAGE_BASE_OFFSET);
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
			continue; /* (every player has one, and the check says how it is) */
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
	/* (the log first in the making: its first lines name the copy's folder,
	   which the other parts may name too) */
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
