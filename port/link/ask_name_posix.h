/* Turns each '\'' of a text into one '. A terminal puts ' around the name of a dropped file and writes a ' within it so, as
   a shell needs it: the marks end, \' follows, and they begin again. Returns the text's new length. */
static size_t join_marked_parts(char *text, size_t length)
{
	static const char between[] = "'\\''";
	const size_t size = sizeof(between) - 1;
	size_t from, to = 0;
	for (from = 0; from < length; from++)
	{
		if (length - from >= size && memcmp(text + from, between, size) == 0)
			from += size - 1;
		text[to++] = text[from];
	}
	return to;
}

/* A terminal can escape a dropped name with quotes or backslashes.
   Remove a file URI prefix only after decoding the escapes. */
static void unquote_name(char *name, size_t *first, size_t *end, char quote)
{
	static const char scheme[] = "file://";
	const size_t length = sizeof(scheme) - 1;
	if (quote == '\'')
		*end = *first + join_marked_parts(name + *first, *end - *first);
	else if (!quote)
	{
		size_t from, to = *first;
		for (from = *first; from < *end; from++)
			if (name[from] != '\\' || ++from < *end)
				name[to++] = name[from];
		*end = to;
	}
	if (*end - *first > length && strncmp(name + *first, scheme, length) == 0)
		*first += length;
}
