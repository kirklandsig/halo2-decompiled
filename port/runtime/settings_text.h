/* port/runtime/settings_text.h reads settings as UTF-8, splits the text
   into lines and encodes it for writing. Both settings.c and
   windows/settings_change.c use the growing buffer struct port_text.

   Start with port_file_bytes and port_letters_read, then port_line_read
   for each line. The file encoding (enum port_letters) is UTF-8 with or
   without a byte order mark, or UTF-16 with one. To write the text back,
   use port_letters_put for the original encoding and port_settings_replace
   to install a complete copy if the original still has the same bytes. */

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

/* ---- the file's lines ---- */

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

enum port_line_kind { PORT_LINE_EMPTY, PORT_LINE_REMARK, PORT_LINE_SETTING, PORT_LINE_BAD };

struct port_line
{
	enum port_line_kind kind;
	const char *from, *to; /* trimmed line, from the first byte to one past the last */
	const char *next; /* the next one's start, or NULL after the last */
	const char *name, *value;
	size_t name_length, value_length; /* value excludes one pair of surrounding quotes */
};

static int port_is_name(char letter)
{
	return (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') || letter == '_';
}

/* Set FROM and TO around the line at AT, excluding outer blanks and the
   line ending. Set NEXT just past LF, CR or CRLF, or to NULL if none follows. */
static void port_line_bounds(const char *at, const char *end, struct port_line *line)
{
	const char *last = at;
	while (last < end && *last != '\n' && *last != '\r')
		last++;
	if (last == end)
		line->next = NULL;
	else
		line->next = last + (last + 1 < end && last[0] == '\r' && last[1] == '\n' ? 2 : 1);
	while (at < last && port_is_blank(*at))
		at++;
	while (last > at && port_is_blank(last[-1]))
		last--;
	line->from = at;
	line->to = last;
}

/* Classifies the line at AT as blank, a comment, a setting or a bad line.
   END points just past the text. For a setting, the name and value point
   into that text. Use their lengths to read them. NEXT points to the
   following line or is NULL after the last line. */
static void port_line_read(const char *at, const char *end, struct port_line *line)
{
	const char *last, *equals;
	port_line_bounds(at, end, line);
	at = line->from;
	last = line->to;
	line->name = line->value = NULL;
	line->name_length = line->value_length = 0;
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

/* the longest settings file the game reads, in bytes */
#define PORT_SETTINGS_MOST (1024 * 1024)

enum port_letters { PORT_LETTERS_PLAIN, PORT_LETTERS_MARKED, PORT_LETTERS_LITTLE, PORT_LETTERS_BIG };

/* Reads a regular file of at most PORT_SETTINGS_MOST bytes into a new
   null-terminated buffer for the caller to free, and stores its byte count
   in *length. Returns NULL on failure and stores an error number in *error:
   errno from open or read, EIO for early EOF, EINVAL if fstat fails,
   the file is not regular or it exceeds PORT_SETTINGS_MOST, or ENOMEM
   if allocation fails. Ignore *error on success and *length on failure. */
static char *port_file_bytes(const char *path, size_t *length, int *error)
{
	struct stat status;
	char *bytes = NULL;
	size_t got = 0;
	ssize_t now;
	int file = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
	*error = errno;
	if (file < 0)
		return NULL;
	*error = EINVAL;
	if (fstat(file, &status) == 0 && S_ISREG(status.st_mode) && status.st_size <= PORT_SETTINGS_MOST)
	{
		bytes = (char *)malloc((size_t)status.st_size + 1);
		*error = ENOMEM;
	}
	while (bytes && got < (size_t)status.st_size)
	{
		now = read(file, bytes + got, (size_t)status.st_size - got);
		if (now < 0 && errno == EINTR)
			continue;
		if (now <= 0)
		{
			*error = now ? errno : EIO;
			free(bytes);
			bytes = NULL;
			break;
		}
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

/* Appends the file's text without its byte order mark, converting UTF-16
   to UTF-8. It copies UTF-8 bytes without checking them and encodes
   unpaired UTF-16 surrogates even though the result is invalid UTF-8.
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

/* how many bytes a code unit of the file has: 2 in UTF-16, else 1 */
static size_t port_letter_size(enum port_letters letters)
{
	return letters == PORT_LETTERS_LITTLE || letters == PORT_LETTERS_BIG ? 2 : 1;
}

static void port_unit_add(struct port_text *text, unsigned long unit, enum port_letters letters)
{
	char bytes[2];
	bytes[letters == PORT_LETTERS_BIG] = (char)unit;
	bytes[letters != PORT_LETTERS_BIG] = (char)(unit >> 8);
	port_text_add(text, bytes, sizeof(bytes));
}

/* Append UTF-8 text in the file's encoding without a byte order mark.
   When converting to UTF-16, a first byte below 0xc0 or a lead byte
   with too few bytes left becomes one code unit by itself. The decoder
   does not check continuation bytes or reject lead bytes above 0xf7. */
static void port_letters_put(struct port_text *text, const char *data, size_t length, enum port_letters letters)
{
	size_t i = 0;
	if (port_letter_size(letters) == 1)
	{
		port_text_add(text, data, length);
		return;
	}
	while (i < length)
	{
		const unsigned char first = (unsigned char)data[i];
		size_t count = first < 0xc0 ? 1 : first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4, k;
		unsigned long letter = first;
		if (count > length - i)
			count = 1;
		if (count > 1)
			for (letter = first & (0x7f >> count), k = 1; k < count; k++)
				letter = letter << 6 | ((unsigned char)data[i + k] & 0x3f);
		i += count;
		if (letter < 0x10000)
			port_unit_add(text, letter, letters);
		else
		{
			port_unit_add(text, 0xd800 + ((letter - 0x10000) >> 10), letters);
			port_unit_add(text, 0xdc00 + ((letter - 0x10000) & 0x3ff), letters);
		}
	}
}

/* ---- writing the file ---- */

#ifdef _WIN32
#define PORT_LINE_END "\r\n"
#else
#define PORT_LINE_END "\n"
#endif

/* Keep the first line's ending, or use this system's if there is none. */
static const char *port_line_end(const struct port_text *text)
{
	const char *at = text->data + strcspn(text->data, "\r\n");
	if (!*at)
		return PORT_LINE_END;
	return *at == '\n' ? "\n" : at[1] == '\n' ? "\r\n" : "\r";
}

/* A disk may refuse the bytes only at flush or close. */
static int port_settings_write(int file, const struct port_text *text)
{
	int e = port_write_whole(file, text->data, text->length);
	if (!e)
		e = port_file_flush(file);
	if (close(file) != 0 && !e)
		e = errno;
	return e;
}

/* Opens a new file beside PATH and writes its name to PART. Never
   truncates another writer's, even one left by an interrupted start. */
static int port_settings_part(const char *path, char *part, size_t room)
{
	int attempt, file;
	for (attempt = 0; attempt < 100; attempt++)
	{
		snprintf(part, room, "%s.part%d", path, attempt);
		file = open(part, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
		if (file >= 0 || errno != EEXIST)
			return file;
	}
	return -1;
}

/* Return 0 if PATH holds the LENGTH bytes at OLD, or OLD is NULL and
   PATH is absent. Return EAGAIN for a new, nonregular or different file.
   Pass on errors such as ENOENT if the old file is gone. An editor may
   have saved another file of the same length within the same clock tick. */
static int port_settings_check_original(const char *path, const char *old, size_t length)
{
	struct stat status;
	size_t size;
	char *now;
	int e;
	if (lstat(path, &status) != 0)
		return !old && errno == ENOENT ? 0 : errno;
	if (!old || !S_ISREG(status.st_mode))
		return EAGAIN;
	now = port_file_bytes(path, &size, &e);
	if (!now)
		return e;
	e = size == length && !memcmp(old, now, size) ? 0 : EAGAIN;
	free(now);
	return e;
}

#ifdef _WIN32
static char *port_settings_target(const char *path) { return NULL; }
static void port_copy_permissions(int file, const char *path) {}
static void port_settings_flush_folder(char *part) {}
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

/* Try to make the rename of PART last through a power cut.
   Some systems cannot flush a folder. By now the new file is in place.
   Cut PART after its last slash, or use "." if it has none. */
static void port_settings_flush_folder(char *part)
{
	char *slash = strrchr(part, '/');
	int folder;
	if (slash)
		slash[1] = 0;
	folder = open(slash ? part : ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (folder < 0)
		return;
	(void)fsync(folder);
	close(folder);
}
#endif

/* Replace the file at PATH by BYTES, if it still holds the LENGTH bytes at
   OLD, or if OLD is NULL and there is none. The new file is written beside it
   and takes its place when it is whole and on the disk. Returns 0 or errno's
   number, and then the old file is as it was. EAGAIN: it has changed. */
static int port_settings_replace(const char *path, const char *old, size_t length, const struct port_text *bytes)
{
	char *target, *part;
	size_t room;
	int file, e = 0;
	if (bytes->length > PORT_SETTINGS_MOST)
		return EINVAL;
	if (old)
	{
		/* In a folder that can be written, a rename would replace a read-only file, too. */
		file = open(path, O_WRONLY | O_CLOEXEC);
		if (file < 0)
			return errno;
		close(file);
	}
	target = port_settings_target(path);
	if (target)
		path = target;
	room = strlen(path) + sizeof(".part99");
	part = (char *)malloc(room);
	if (!part)
		e = ENOMEM;
	else if ((file = port_settings_part(path, part, room)) < 0)
		e = errno;
	else
	{
		if (old)
			port_copy_permissions(file, path);
		e = port_settings_write(file, bytes);
		if (!e)
			e = port_settings_check_original(path, old, length);
		if (!e && rename(part, path) != 0)
			e = errno;
		if (e)
			unlink(part);
		else
			port_settings_flush_folder(part);
	}
	free(part);
	free(target);
	return e;
}
