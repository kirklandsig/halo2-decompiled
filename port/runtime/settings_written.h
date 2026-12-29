/* port/runtime/settings_written.h: part of settings.c: writes the settings file where there is none, and
   adds to it what a newer version of the game has.

   Start with port_settings_start, the last function here. It has port_settings_new make the file, or
   port_settings_add put the missing settings at the end of one that is there. Both end what they write with
   the mark, a number for this version's list of settings (port_settings_list). Nothing is added to a file
   whose last mark has that number already, or to one without a mark. */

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

/* Cuts the file to its first BEFORE bytes, writes TEXT behind them, flushes
   the file and closes it. Returns 0, or errno's number for the first error.
   port_file_flush ignores EINVAL and EBADF from fsync.
   With BEFORE 0 the file is a new one, and nothing is cut.
   A disk may refuse the bytes only at flush or close. After a failed write or
   flush an addition is cut off again. The first error is kept even if the
   disk refuses that too. */
static int port_settings_write(int file, const struct port_text *text, off_t before)
{
	int e;
	if (before && (ftruncate(file, before) != 0 || lseek(file, before, SEEK_SET) < 0))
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

/* how many bytes a code unit of the file has: 2 in UTF-16, else 1 */
static size_t port_letter_size(enum port_letters letters)
{
	return letters == PORT_LETTERS_LITTLE || letters == PORT_LETTERS_BIG ? 2 : 1;
}

/* Cuts the zeros at the end of the file off TEXT and off *LENGTH, the file's length in bytes. Returns 1, also when there
   are none. Returns 0 and changes nothing if other letters follow the zeros: what is behind them cannot be told, and
   nothing is to be added.
   A power cut during an addition leaves such zeros: the system had the file's new length on the disk by then, and not
   yet the bytes. */
static int port_settings_drop_zeros(struct port_text *text, size_t *length, enum port_letters letters)
{
	const size_t kept = strlen(text->data);
	size_t end = kept;
	while (end < text->length && !text->data[end])
		end++;
	if (end < text->length)
		return 0;
	*length -= (text->length - kept) * port_letter_size(letters);
	text->length = kept;
	return 1;
}

/* Appends missing settings when the list of names changes. The new text
   replaces any trailing zeros left by a power cut during an earlier addition.
   If port_write_whole or port_file_flush reports an error,
   port_settings_write tries to cut the file back to the end of the
   text before those zeros. */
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
		length % port_letter_size(letters) != 0 ||
		!port_settings_drop_zeros(&text, &length, letters))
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
