/* port/runtime/settings_values.h: used by settings.c and windows/settings_change.c: tells whether a value is one
   that settings_table.h allows for its setting, and says in words what it has to be. */

#include "same_word.h"

/* Return the number in LENGTH bytes, or -1 for invalid input. Accept digits
   and, if POINT is set, at most one decimal point. Require at least one digit. */
static double port_number(const char *text, size_t length, int point)
{
	double value = 0, place = 1;
	size_t i, digits = 0;
	int after_point = 0;
	for (i = 0; i < length; i++)
	{
		if (text[i] == '.' && point && !after_point)
		{
			after_point = 1;
			continue;
		}
		if (text[i] < '0' || text[i] > '9')
			return -1;
		value = value * 10 + (text[i] - '0');
		if (after_point)
			place *= 10;
		digits++;
	}
	return digits ? value / place : -1;
}

/* Return 1 for a nonnegative range LOW..HIGH with LOW <= HIGH, else 0.
   A decimal point in the lower bound sets *POINT and permits a decimal
   point in both the upper bound and the setting. Thus "0..1.5" fails
   while "0.0..1.5" succeeds. */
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

/* Checks a nonempty value against one of the alternatives separated by | in
   the table. Returns 0 for a mismatch, 1 for a match or PORT_SETTING_PATH
   for a file or folder name. Callers must not pass an empty value (for
   "address", it would compare 0 == 0 and match). Only environment variables
   use open-ended ranges or a second number. This function does not check
   those forms. */
static int port_part_takes(const char *part, size_t length, const char *value)
{
	double low, high, number;
	int point;
	if (port_same_word(part, length, "*"))
		return 1;
	if (port_same_word(part, length, "file") || port_same_word(part, length, "folder"))
		return PORT_SETTING_PATH;
	if (port_same_word(part, length, "address"))
		return port_address(value) == strlen(value);
	if (port_same_word(part, length, "addresses"))
		return port_addresses(value, PORT_ADDRESS_LIMIT);
	if (!port_range(part, length, &low, &high, &point))
		return port_same_word(part, length, value);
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
		else if (port_same_word(at, length, "address"))
			port_text_put(text, "an address, four numbers with points between them");
		else if (port_same_word(at, length, "addresses"))
			port_text_put(text, "addresses, each four numbers with points between them, and a comma between two");
		else
			port_text_add(text, at, length);
		at += length;
		if (!*at)
			return;
	}
}
