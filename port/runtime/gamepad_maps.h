/* Shared controller map parsing. Both backends read the same fields,
   platform conditions and ignore lists. Each binds the resulting controls
   to its own device codes. See docs/gamepads.md for the map format. Include it after
   the C library's calls: <stdio.h>, <stdlib.h> and <string.h>, on Windows
   host_windows.h. */

#ifndef PORT_GAMEPAD_MAPS_H
#define PORT_GAMEPAD_MAPS_H

#define PORT_MAP_IDS_MAX 64
#define PORT_MAP_FILE_MAX_BYTES (16 * 1024 * 1024)

/* The controller identifier (GUID) starts each map line, two hex digits per byte and a comma.
   After the bus and name checksum it holds either a name including its final zero or
   the vendor and product in four-byte slots, the version and two driver bytes. */
enum
{
	PORT_GUID_BYTES = 16,
	PORT_GUID_DIGITS = 2 * PORT_GUID_BYTES,
	PORT_GUID_FIELD_LENGTH = PORT_GUID_DIGITS + 1,

	PORT_GUID_BUS = 0,
	PORT_GUID_CRC = 2,
	PORT_GUID_VENDOR = 4,
	PORT_GUID_PRODUCT = 8,
	PORT_GUID_VERSION = 12,
	PORT_GUID_DRIVER = 14,
	PORT_GUID_IDS_BYTES = PORT_GUID_VERSION - PORT_GUID_VENDOR,
	PORT_GUID_NAME = PORT_GUID_VENDOR,
	PORT_GUID_NAME_BYTES = PORT_GUID_BYTES - PORT_GUID_NAME
};

/* Read a two-byte number in the GUID's little-endian order. */
static inline unsigned short port_guid_read(const unsigned char *guid, int offset)
{
	return (unsigned short)(guid[offset] | guid[offset + 1] << 8);
}

static inline int port_hex(int c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* Split the next mapping field at its first colon. Return a pointer to
   the next comma or to END, the first byte outside the input.
   KEY and VALUE point into the input. If the field has no colon,
   both lengths are zero and VALUE points to the end of the field. */
static inline const char *port_map_field(const char *text, const char *end, const char **key, size_t *key_length,
	const char **value, size_t *value_length)
{
	const char *comma = memchr(text, ',', (size_t)(end - text));
	const char *colon;
	if (!comma)
		comma = end;
	colon = memchr(text, ':', (size_t)(comma - text));
	*key = text;
	*key_length = colon ? (size_t)(colon - text) : 0;
	*value = colon ? colon + 1 : comma;
	*value_length = colon ? (size_t)(comma - colon - 1) : 0;
	return comma;
}

static inline int port_same_word(const char *text, size_t length, const char *word)
{
	return strlen(word) == length && memcmp(text, word, length) == 0;
}

/* Return 1 if a mapping's hint condition holds. The field has the form
   hint:[!]NAME:=DEFAULT. Read NAME from the environment as the library
   does. An unset or empty variable uses the numeric default, which is
   zero if omitted. A value starting with '0' or equal to "false" in any
   letter case means no. Any other nonempty value means yes.
   A leading ! reverses the result. */
static inline int port_map_condition(const char *value, size_t length)
{
	char name[128], setting[8];
	const char *found;
	size_t n;
	int negate = 0, holds = 0, i;
	if (length && *value == '!')
	{
		negate = 1;
		value++;
		length--;
	}
	for (n = 0; n < length && value[n] != ':'; n++)
		;
	if (n == 0 || n >= sizeof(name))
		return 0;
	memcpy(name, value, n);
	name[n] = 0;
	/* the default's digits, up to the field's end: a file's last line may have no line ending */
	if (n + 2 < length && value[n + 1] == '=')
		for (n += 2; n < length && value[n] >= '0' && value[n] <= '9'; n++)
			holds |= value[n] != '0';
	found = getenv(name);
	if (found && *found)
	{
		for (i = 0; i < (int)sizeof(setting) - 1 && found[i]; i++)
			setting[i] = (char)(found[i] >= 'A' && found[i] <= 'Z' ? found[i] - 'A' + 'a' : found[i]);
		setting[i] = 0;
		holds = !(found[0] == '0' || strcmp(setting, "false") == 0);
	}
	return negate ? !holds : holds;
}

/* Converts the file text in place and returns its new length in bytes.
   Windows editors may add a byte order mark. Remove a UTF-8 mark and
   leave the remaining bytes alone. For UTF-16 with a mark in either byte
   order, keep ASCII characters and replace each other 16-bit value with
   '?'. Only a mapping's name can need those characters. The Linux backend
   prints the name in the log. Leave unmarked text unchanged. */
static inline size_t port_map_plain(char *text, size_t length)
{
	const unsigned char *from = (const unsigned char *)text;
	size_t i;
	int big_endian;
	if (length >= 3 && from[0] == 0xef && from[1] == 0xbb && from[2] == 0xbf)
	{
		memmove(text, text + 3, length - 3);
		return length - 3;
	}
	if (length < 2 || !((from[0] == 0xff && from[1] == 0xfe) || (from[0] == 0xfe && from[1] == 0xff)))
		return length;
	big_endian = from[0] == 0xfe;
	for (i = 1; 2 * i + 1 < length; i++)
	{
		const unsigned char high = from[2 * i + !big_endian];
		const unsigned char low = from[2 * i + big_endian];
		text[i - 1] = (char)(high || low >= 0x80 ? '?' : low);
	}
	return i - 1;
}

/* Reads and closes a controller map file and returns its null-terminated
   text for the caller to free. Returns NULL for an empty or oversized file
   or a failure before the read. A short read returns the text converted
   from the bytes it gets. */
static inline char *port_map_file_text(FILE *file)
{
	char *text = NULL;
	const long length = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
	if (length > 0 && length <= PORT_MAP_FILE_MAX_BYTES && fseek(file, 0, SEEK_SET) == 0)
		text = (char *)malloc((size_t)length + 1);
	if (text)
	{
		const size_t count = fread(text, 1, (size_t)length, file);
		const size_t plain_length = port_map_plain(text, count);
		text[plain_length] = 0;
	}
	fclose(file);
	return text;
}

/* what a line is to this system's program */
enum port_map_kind
{
	PORT_MAP_NOTHING,    /* an empty one or a remark */
	PORT_MAP_UNREADABLE, /* one without 32 hex digits and a comma in front */
	PORT_MAP_ELSEWHERE,  /* one for another system */
	PORT_MAP_OTHER_WAY,  /* one that numbers a pad's parts as another way to read pads does */
	PORT_MAP_NOT_NOW,    /* one whose condition does not hold */
	PORT_MAP_GOOD,
	PORT_MAP_KINDS
};

/* Classifies the mapping line from *line up to END for the platform named
   by SYSTEM. Returns PORT_MAP_GOOD if the line passes the checks, or the
   reason it does not. Advances *line past leading spaces and tabs.
   The 16 bytes of guid are complete unless the result is PORT_MAP_NOTHING
   or PORT_MAP_UNREADABLE. */
static enum port_map_kind port_map_line(const char **line, const char *end, const char *system, unsigned char guid[PORT_GUID_BYTES])
{
	const char *at = *line, *field;
	int i;
	while (at < end && (*at == ' ' || *at == '\t'))
		at++;
	*line = at;
	if (at == end || *at == '#')
		return PORT_MAP_NOTHING;
	if (end - at < PORT_GUID_FIELD_LENGTH || at[PORT_GUID_DIGITS] != ',')
		return PORT_MAP_UNREADABLE;
	for (i = 0; i < PORT_GUID_BYTES; i++)
	{
		const int high = port_hex(at[2 * i]), low = port_hex(at[2 * i + 1]);
		if (high < 0 || low < 0)
			return PORT_MAP_UNREADABLE;
		guid[i] = (unsigned char)(high << 4 | low);
	}
	for (field = at + PORT_GUID_FIELD_LENGTH; field < end; field++)
	{
		const char *key, *value;
		size_t key_length, value_length;
		field = port_map_field(field, end, &key, &key_length, &value, &value_length);
		if (port_same_word(key, key_length, "platform") && !port_same_word(value, value_length, system))
			return PORT_MAP_ELSEWHERE;
		if (port_same_word(key, key_length, "hint") && !port_map_condition(value, value_length))
			return PORT_MAP_NOT_NOW;
	}
	/* In a GUID with vendor and product IDs, a nonzero byte 14 marks a
	   different way of numbering the controls. In a GUID based on a name,
	   this byte can be part of the name. Windows rejects a nonzero byte 14
	   here. Linux compares it with the device's GUID in port_evdev_find_map. */
	return guid[PORT_GUID_DRIVER] && strcmp(system, "Windows") == 0 ? PORT_MAP_OTHER_WAY : PORT_MAP_GOOD;
}

/* Warn the player when the port's mapping setting NAME has no usable
   line for this system. Otherwise the setting could have no effect
   without any explanation. Stay silent if a line passes the checks
   or a hint condition prevents its use. */
static inline void port_map_tell(const char *name, const char *text, size_t length, const char *system)
{
	const char *end = text + length, *line_end;
	unsigned char guid[PORT_GUID_BYTES];
	int seen[PORT_MAP_KINDS] = {0};
	for (; text < end; text = line_end + 1)
	{
		for (line_end = text; line_end < end && *line_end != '\n' && *line_end != '\r'; line_end++)
			;
		seen[port_map_line(&text, line_end, system, guid)]++;
	}
	if (seen[PORT_MAP_GOOD] || seen[PORT_MAP_NOT_NOW])
		return;
	if (seen[PORT_MAP_ELSEWHERE])
		fprintf(stderr, "port runtime: gamepads: %s has lines for another system alone. Copy the gamepad's line that has "
			"platform:%s in it\n", name, system);
	else if (seen[PORT_MAP_OTHER_WAY])
		fprintf(stderr, "port runtime: gamepads: %s has lines alone that number the buttons in another way than this game reads "
			"them. Copy the gamepad's line whose first word ends in 0000\n", name);
	else
		fprintf(stderr, "port runtime: gamepads: %s has no line that can be read. Copy the gamepad's line whole: its first word "
			"has 32 digits and letters from a to f, and a comma behind it\n", name);
}

/* Reads a list of vendor/product pairs (0x045e/0x028e, ...) from the environment variable NAME into IDS, which has room for
   PORT_MAP_IDS_MAX: the vendor in the upper 16 bits, the product in the lower. Skips an empty place in the list. Returns the
   count, or -1 when the variable is not set or is empty. (A start script may clear a variable by leaving it empty.) */
static inline int port_map_ids(const char *name, unsigned int *ids)
{
	const char *text = getenv(name);
	int count = 0;
	if (!text || !*text)
		return -1;
	while (*text && count < PORT_MAP_IDS_MAX)
	{
		char *after;
		unsigned long vendor = strtoul(text, &after, 0), product;
		if (after != text && *after == '/')
		{
			const char *start = after + 1;
			product = strtoul(start, &after, 0);
			if (after != start)
				ids[count++] = (unsigned int)((vendor & 0xffff) << 16 | (product & 0xffff));
		}
		text = after;
		while (*text && *text != ',')
			text++;
		if (*text == ',')
			text++;
	}
	return count;
}

#endif
