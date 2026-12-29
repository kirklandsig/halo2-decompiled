/* Supply Microsoft's case-insensitive string comparisons. They fold
   only ASCII capitals. On ELF supply the wide string and character
   functions too, since the game uses 16-bit characters and the host
   uses 32.
   Part of msvc_runtime.c. */

static unsigned int port_lower(unsigned int c)
{
	return c - 'A' < 26u ? c + ('a' - 'A') : c;
}

int _strnicmp(const char *a, const char *b, size_t count)
{
	for (; count; count--) {
		unsigned int ca = port_lower((unsigned char)*a++);
		unsigned int cb = port_lower((unsigned char)*b++);
		if (ca != cb || !ca)
			return (int)ca - (int)cb;
	}
	return 0;
}

int _wcsicmp(const port_wchar *a, const port_wchar *b)
{
	for (;;) {
		unsigned int ca = port_lower(*a++);
		unsigned int cb = port_lower(*b++);
		if (ca != cb || !ca)
			return (int)ca - (int)cb;
	}
}

#if defined(__ELF__)

size_t port_wcslen(const port_wchar *text)
{
	const port_wchar *end = text;
	while (*end)
		end++;
	return (size_t)(end - text);
}

/* Copy up to count wide characters from source and return destination.
   Pad short copies with zeros. A full copy needs no terminator. */
port_wchar *port_wcsncpy(port_wchar *destination, const port_wchar *source, size_t count)
{
	size_t i = 0;
	for (; i < count && source[i]; i++)
		destination[i] = source[i];
	for (; i < count; i++)
		destination[i] = 0;
	return destination;
}

/* Append up to count wide characters from source and return destination.
   The limit excludes the terminator, which always follows the text. */
port_wchar *port_wcsncat(port_wchar *destination, const port_wchar *source, size_t count)
{
	port_wchar *end = destination + port_wcslen(destination);
	while (count-- && *source)
		*end++ = *source++;
	*end = 0;
	return destination;
}

int port_wcscmp(const port_wchar *a, const port_wchar *b)
{
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return (int)*a - (int)*b;
}

int port_wcsncmp(const port_wchar *a, const port_wchar *b, size_t count)
{
	for (; count; count--, a++, b++)
		if (*a != *b || !*a)
			return (int)*a - (int)*b;
	return 0;
}

port_wchar *port_wcschr(const port_wchar *text, port_wchar c)
{
	for (;; text++) {
		if (*text == c)
			return (port_wchar *)text;
		if (!*text)
			return NULL;
	}
}

unsigned short port_towlower(unsigned short c)
{
	return (unsigned short)port_lower(c);
}

int port_iswspace(unsigned short c)
{
	return c == ' ' || (c >= '\t' && c <= '\r');
}

/* Return true for ASCII digits and letters and for the virtual
   keyboard's accented letters. Exclude the multiplication and
   division signs in the middle of the accented letter range. */
int port_iswalnum(unsigned short c)
{
	return (c >= '0' && c <= '9') || port_lower(c) - 'a' < 26u ||
	       (c >= 0xc0 && c <= 0x17f && c != 0xd7 && c != 0xf7);
}
#endif /* ELF host */
