/* port/runtime/gamepad_maps.h: the parts of a gamepad's map line that both
   gamepad backends read alike (gamepad_evdev.c for Linux, "Maps" there has
   the format; gamepad_windows_maps.c for Windows): its hex digits, its
   fields, a line's condition, and the lists of gamepads another program has
   in its own hands. Functions of the file that includes it. */

#ifndef PORT_GAMEPAD_MAPS_H
#define PORT_GAMEPAD_MAPS_H

#define PORT_MAP_IDS_MAX 64

static int port_hex(int c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* a field of a line, from text up to the next comma; the key and the
   value around its first colon (key_length 0 when there is no colon). The
   field's end. */
static const char *port_map_field(const char *text, const char *end, const char **key, size_t *key_length,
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

static int port_same_word(const char *text, size_t length, const char *word)
{
	return strlen(word) == length && memcmp(text, word, length) == 0;
}

/* a hint:[!]NAME:=DEFAULT condition: the environment's NAME as the
   library reads a yes or no (unset or empty: DEFAULT; "0..." or "false":
   no; anything else: yes), reversed by ! */
static int port_map_condition(const char *value, size_t length)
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
	if (n + 2 < length && value[n + 1] == '=')
		holds = atoi(value + n + 2) != 0;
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

/* a list of vendor/product pairs (0x045e/0x028e, ...); the count, or -1
   when the variable is not set */
static int port_map_ids(const char *name, unsigned int *ids)
{
	const char *text = getenv(name);
	int count = 0;
	if (!text)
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
		text = after != text ? after : text + 1;
		while (*text && *text != ',')
			text++;
		if (*text == ',')
			text++;
	}
	return count;
}

#endif
