// @flags /O2 /Gr
/* Copies, appends and formats the game's strings of 16-bit characters and converts between Unicode,
   ASCII and UTF-8. Start at unicode_string_append for buffer operations and utf8_string_to_utf16_string
   for decoding. Text layout uses unicode_escape_character_lookup to interpret escapes and
   unicode_line_break_allowed to decide where a line may break. */

#include "base_definitions.h"
#include "unicode_characters.h"
#include <stdarg.h>
#include <wchar.h>
#include <xtl.h>
#include "unicode_strings.h"

enum
{
	k_last_ascii_character = 0x7f,
	k_lowercase_e_acute = 0xe9,
	k_uppercase_e_acute = 0xc9,
	k_lowercase_o_acute = 0xf3,
	k_uppercase_o_acute = 0xd3,

	k_carriage_return = 0xd,
	k_tab = 9,
	k_escape_warning_interval_ms = 60000
};

// The byte patterns of UTF-8. The top bits of the lead byte give the length of a sequence. The payload is the rest
// of the lead byte and the low six bits of each byte after it.
enum
{
	k_utf8_high_bit = 0x80,
	k_utf8_continuation_mask = 0xc0,
	k_utf8_continuation_prefix = 0x80,
	k_utf8_continuation_bits = 6,
	k_utf8_two_byte_shift = 6,
	k_utf8_three_byte_shift = 12,
	k_utf8_four_byte_shift = 18,
	k_utf8_payload_mask = 0x3f,
	k_utf8_two_byte_mask = 0xe0,
	k_utf8_two_byte_prefix = 0xc0,
	k_utf8_three_byte_mask = 0xf0,
	k_utf8_three_byte_prefix = 0xe0,
	k_utf8_four_byte_mask = 0xf8,
	k_utf8_four_byte_prefix = 0xf0,
	k_utf8_two_byte_maximum = 0x7ff,
	k_utf8_three_byte_maximum = 0xffff,
	k_utf8_four_byte_maximum = 0x1fffff
};

/* a range of characters, both ends included */
struct s_unicode_range
{
	word first;
	word last;
};

/* the character after the '|' of an escape and what the escape stands for */
struct s_unicode_escape
{
	word character;
	long replacement;
};

// The time in milliseconds after which the next warning about an unknown escape is due. The first unknown escape
// after it sets a new one, a minute later, although no warning is printed.
dword g_unicode_escape_warning_time;

// Appends as much of source as fits, reserving one character for the terminator, and returns destination.
// The destination must already be terminated within maximum_count.
// @retail 0x13fa70
word *unicode_string_append(word *destination, const word *source, long maximum_count)
{
	word *write = destination;

	while (*write)
	{
		write++;
		maximum_count--;
	}

	while (*source && maximum_count > 1)
	{
		*write++ = *source++;
		maximum_count--;
	}

	*write = 0;
	return destination;
}

/* Copies at most maximum_count - 1 characters, fills the rest with zeros and always terminates the copy. */
// @retail 0x13fac0
void unicode_string_copy(word *destination, const word *source, long maximum_count)
{
	wcsncpy((wchar_t *)destination, (const wchar_t *)source, maximum_count - 1);
	destination[maximum_count - 1] = 0;
}

// Changes a string to upper case in place through last_index, which is included, and returns it. Only ASCII
// letters and e and o with an acute accent change. If the string goes on after last_index, the character behind
// last_index is still read.
// @retail 0x13fae0
word *unicode_string_upper(word *string, long last_index)
{
	word *cursor = string;

	while (*cursor && last_index >= 0)
	{
		word character = *cursor;

		if (character >= 'a' && character <= 'z')
		{
			character -= 'a' - 'A';
		}
		else if (character > k_last_ascii_character)
		{
			long value = character;
			switch (value)
			{
			case k_lowercase_e_acute:
				value = k_uppercase_e_acute;
				break;
			case k_lowercase_o_acute:
				value = k_uppercase_o_acute;
				break;
			}
			character = (word)value;
		}

		*cursor = (word)character;
		cursor++;
		last_index--;
	}

	return string;
}

/* Formats into the buffer and returns the length, or a negative number if the text does not fit. A text that
   fills the buffer is not terminated. */
// @retail 0x13fb50
int unicode_string_format_get_length(word *buffer, long maximum_count, const word *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	return _vsnwprintf((wchar_t *)buffer, maximum_count, (const wchar_t *)format, arguments);
}

/* Formats into the buffer, cuts off what does not fit and always terminates the text. */
// @retail 0x13fb70
void unicode_string_snprintf(word *buffer, long maximum_count, const word *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnwprintf((wchar_t *)buffer, maximum_count - 1, (const wchar_t *)format, arguments);
	buffer[maximum_count - 1] = 0;
}

// Converts a Unicode string to ASCII, replacing characters outside ASCII with '?'.
// @retail 0x13fb90
void unicode_string_to_ascii(const word *source, char *destination, long maximum_count)
{
	const word *read = source;
	char *write = destination;
	long remaining = maximum_count;

	while (remaining > 0)
	{
		word character = *read;

		if (remaining == 1)
		{
			*write = 0;
		}
		else if (character <= k_last_ascii_character)
		{
			*write = (char)character;
		}
		else
		{
			*write = '?';
		}

		read++;
		write++;
		remaining--;

		if (!character || remaining <= 0)
		{
			break;
		}
	}
}

// Looks up the character or text alignment code that an escape stands for. The caller has already consumed
// '|'. An unknown escape returns the bar and clears found.
// @retail 0x13fbd0
long unicode_escape_character_lookup(word character, bool *found)
{
	bool valid = false;
	s_unicode_escape table[] =
	{
		{ '|', '|' },
		{ 'l', _text_character_left },
		{ 'r', _text_character_right },
		{ 'c', _text_character_center },
		{ 'n', k_carriage_return },
		{ 't', k_tab },
		{ 0, 0 }
	};
	dword result;
	result = '|';

	for (long i = 0; table[i].character; ++i)
	{
		if (character == table[i].character)
		{
			valid = true;
			result = table[i].replacement;
			break;
		}
	}

	if (!valid && character)
	{
		unsigned long now = GetTickCount();
		if (now > g_unicode_escape_warning_time)
		{
			g_unicode_escape_warning_time = now + k_escape_warning_interval_ms;
		}
	}

	*found = valid;
	return result;
}

// Converts an ASCII string to Unicode, replacing bytes outside ASCII with a hollow square.
// @retail 0x13fc90
void ascii_string_to_unicode(const char *source, word *destination, long maximum_count)
{
	word *write = destination;
	const char *read = source;
	long remaining = maximum_count;

	while (remaining > 0)
	{
		char character = *read;

		if (remaining == 1)
		{
			*write = 0;
		}
		else if ((byte)character <= k_last_ascii_character)
		{
			*write = (short)character;
		}
		else
		{
			*write = k_hollow_square;
		}

		if (!*read)
		{
			break;
		}

		write++;
		read++;
		remaining--;
	}
}

/* Tells whether the low 16 bits of a character lie in one of the ranges. A binary search, so the ranges must be
   sorted. The ranges pointer is read through ranges_reference to match the original's code. */
// @retail 0x13fcd0
bool unicode_ranges_contain(long range_count, utf32 character, const s_unicode_range *ranges)
{
	const s_unicode_range *const *ranges_reference = &ranges;
	bool result = false;
	long low = 0;
	long high = range_count - 1;
	long code_point = character.value;
	const s_unicode_range *sorted_ranges = *ranges_reference;

	while (low <= high)
	{
		long mid = (low + high) / 2;

		if ((word)code_point < sorted_ranges[mid].first)
		{
			high = mid - 1;
		}
		else if ((word)code_point > sorted_ranges[mid].last)
		{
			low = mid + 1;
		}
		else
		{
			result = true;
			break;
		}
	}

	return result;
}

bool unicode_character_is_east_asian(utf32 character);
bool unicode_character_cannot_begin_line(utf32 character);
bool unicode_character_cannot_end_line(utf32 character);

// White space, after which a line may break. This includes even the nonbreaking spaces at 0xa0 and 0x202f.
s_unicode_range const g_unicode_white_space_ranges[] =
{
	{ 0x9, 0xd },
	{ 0x20, 0x20 },
	{ 0x85, 0x85 },
	{ 0xa0, 0xa0 },
	{ 0x1680, 0x1680 },
	{ 0x180e, 0x180e },
	{ 0x2000, 0x200a },
	{ 0x2028, 0x2028 },
	{ 0x2029, 0x2029 },
	{ 0x202f, 0x202f },
	{ 0x205f, 0x205f },
	{ 0x3000, 0x3000 }
};

/* Tells whether a line may break between two characters. The previous one must be white space or either of them
   East Asian. The previous one must also be allowed to end a line and the other to begin one. Nothing may break
   after a zero character. */
// @retail 0x13fd20
bool unicode_line_break_allowed(utf32 previous, utf32 character)
{
	bool result = false;

	if (previous.value)
	{
		bool cannot_start_next_line = unicode_character_cannot_begin_line(character);
		bool cannot_end_previous_line = unicode_character_cannot_end_line(previous);
		if ((unicode_ranges_contain(NUMBEROF(g_unicode_white_space_ranges),
			previous, g_unicode_white_space_ranges) ||
			unicode_character_is_east_asian(previous) || unicode_character_is_east_asian(character)) &&
			!cannot_start_next_line && !cannot_end_previous_line)
		{
			result = true;
		}
	}

	return result;
}

/* Tells whether a character counts as East Asian for line breaks: Hangul jamo, the broad range from CJK
   punctuation through Hangul syllables, compatibility ideographs, and fullwidth and halfwidth forms
   through 0xffdc. */
// @retail 0x13fd90
bool unicode_character_is_east_asian(utf32 character)
{
	long code_point = character.value;

	if ((code_point >= 0x1100 && code_point <= 0x11ff) ||
		(code_point >= 0x3000 && code_point <= 0xd7af) ||
		(code_point >= 0xf900 && code_point <= 0xfaff) ||
		(code_point >= 0xff00 && code_point <= 0xffdc))
	{
		return true;
	}

	return false;
}

// Tells whether a character may not begin a line. Closing punctuation, units and small kana stay with the
// preceding character.
// @retail 0x13fde0
bool unicode_character_cannot_begin_line(utf32 character)
{
	bool result = false;

	switch ((dword)character.value)
	{
	// ASCII punctuation
	case 0x21:
	case 0x22:
	case 0x25:
	case 0x29:
	case 0x2c:
	case 0x2e:
	case 0x3a:
	case 0x3b:
	case 0x3f:
	case 0x5d:
	case 0x7d:
	// Symbols and closing punctuation
	case 0xb0:
	case 0xb7:
	case 0x2013:
	case 0x2014:
	case 0x2019:
	case 0x201d:
	case 0x2022:
	case 0x2026:
	case 0x2027:
	case 0x2032:
	case 0x2033:
	case 0x2103:
	case 0x3001:
	case 0x3002:
	case 0x3009:
	case 0x300b:
	case 0x300d:
	case 0x300f:
	case 0x3011:
	case 0x3015:
	case 0x301e:
	// Small hiragana and katakana, and the prolonged sound mark
	case 0x3041:
	case 0x3043:
	case 0x3045:
	case 0x3047:
	case 0x3049:
	case 0x3063:
	case 0x3083:
	case 0x3085:
	case 0x3087:
	case 0x308e:
	case 0x30a1:
	case 0x30a3:
	case 0x30a5:
	case 0x30a7:
	case 0x30a9:
	case 0x30c3:
	case 0x30e3:
	case 0x30e5:
	case 0x30e7:
	case 0x30ee:
	case 0x30fc:
	// Presentation forms and width variants
	case 0xfe30:
	case 0xfe50:
	case 0xfe51:
	case 0xfe52:
	case 0xfe54:
	case 0xfe55:
	case 0xfe56:
	case 0xfe57:
	case 0xfe5a:
	case 0xfe5c:
	case 0xfe5e:
	case 0xff01:
	case 0xff05:
	case 0xff09:
	case 0xff0c:
	case 0xff0e:
	case 0xff1a:
	case 0xff1b:
	case 0xff1f:
	case 0xff3d:
	case 0xff5d:
	case 0xff61:
	case 0xff64:
	case 0xff70:
	case 0xff9e:
	case 0xff9f:
	case 0xffe0:
		result = true;
		break;
	}

	return result;
}

// Tells whether a character may not end a line. Opening punctuation and currency signs stay with the following
// character.
// @retail 0x140260
bool unicode_character_cannot_end_line(utf32 character)
{
	bool result = false;

	switch ((dword)character.value)
	{
	// ASCII quotation mark, dollar sign, opening brackets and backslash
	case 0x22:
	case 0x24:
	case 0x28:
	case 0x5b:
	case 0x5c:
	case 0x7b:
	// Opening quotation marks and brackets
	case 0x2018:
	case 0x201c:
	case 0x2035:
	case 0x3008:
	case 0x300a:
	case 0x300c:
	case 0x300e:
	case 0x3010:
	case 0x3014:
	case 0x301d:
	// Width variants and the pound, yen and won signs
	case 0xfe59:
	case 0xfe5b:
	case 0xfe5d:
	case 0xff04:
	case 0xff08:
	case 0xff3b:
	case 0xff5b:
	case 0xffe1:
	case 0xffe5:
	case 0xffe6:
		result = true;
		break;
	}

	return result;
}

/* Tells whether a character is in the private use area, which the game uses for codes of its own. */
// @retail 0x140420
bool unicode_character_is_private_use(word character)
{
	bool result = false;

	if (character >= k_first_private_use_character && character <= k_last_private_use_character)
	{
		result = true;
	}

	return result;
}

// Decodes UTF-8 into the game's Unicode string, keeping only the low 16 bits of each character.
// Checks only the byte patterns, so overlong encodings (longer than the character needs) pass and malformed
// sequences are skipped.
// @retail 0x140440
void utf8_string_to_utf16_string(const char *source, word *destination, long destination_count)
{
	const byte *bytes = (const byte *)source;
	long source_index = 0;
	long destination_index = 0;

	while (source[source_index])
	{
		dword code_point;
		long sequence_length;
		bool valid = true;
		dword lead = bytes[source_index];

		// Use the lead byte to select a sequence length and extract the first payload bits.
		if (!(lead & k_utf8_high_bit))
		{
			code_point = lead;
			sequence_length = 1;
		}
		else if ((lead & k_utf8_two_byte_mask) == k_utf8_two_byte_prefix)
		{
			code_point = lead & ~(dword)k_utf8_two_byte_mask;
			sequence_length = 2;
		}
		else if ((lead & k_utf8_three_byte_mask) == k_utf8_three_byte_prefix)
		{
			code_point = lead & ~(dword)k_utf8_three_byte_mask;
			sequence_length = 3;
		}
		else if ((lead & k_utf8_four_byte_mask) == k_utf8_four_byte_prefix)
		{
			code_point = lead & ~(dword)k_utf8_four_byte_mask;
			sequence_length = 4;
		}
		else
		{
			valid = false;
		}

		/* Each byte that follows adds six bits. */
		if (valid)
		{
			for (long i = 1; valid && i < sequence_length; i++)
			{
				dword continuation = bytes[source_index + i];

				code_point = (code_point << k_utf8_continuation_bits) | (continuation & ~(dword)k_utf8_continuation_mask);
				if ((continuation & k_utf8_continuation_mask) != k_utf8_continuation_prefix)
				{
					valid = false;
				}
			}
		}

		// Retry after the lead on failure, even if some continuation bytes were valid.
		if (valid)
		{
			source_index += sequence_length;
		}
		else
		{
			source_index++;
		}

		// (dword)NONE is the largest dword, so the test accepts every decoded value and the '?' branch is
		// unreachable. A character above 0xffff keeps only its low 16 bits.
		if (valid && destination_index < destination_count)
		{
			if (code_point <= (dword)NONE)
			{
				destination[destination_index] = (word)code_point;
			}
			else
			{
				destination[destination_index] = '?';
			}
			destination_index++;
		}
	}

	// A full buffer sacrifices its last character for the terminator.
	if (destination_index < destination_count)
	{
		destination[destination_index] = 0;
	}
	else if (destination_index > 0)
	{
		destination[destination_index - 1] = 0;
	}
}

/* Writes a character as UTF-8 and returns its length in bytes, or 0 if it is above 0x1fffff. Bytes that do
   not fit in the buffer are left out, but the length counts them. No terminator is written. */
// @retail 0x1405a0
long utf8_encode_character(dword code_point, byte *buffer, long buffer_size)
{
	long length;
	dword first_byte;

	// Position the prefix above the payload before shifting out the continuation bits.
	if (code_point <= k_last_ascii_character)
	{
		first_byte = code_point;
		length = 1;
	}
	else if (code_point <= k_utf8_two_byte_maximum)
	{
		first_byte = (code_point | (k_utf8_two_byte_prefix << k_utf8_two_byte_shift)) >> k_utf8_two_byte_shift;
		length = 2;
	}
	else if (code_point <= k_utf8_three_byte_maximum)
	{
		first_byte = (code_point | (k_utf8_three_byte_prefix << k_utf8_three_byte_shift)) >> k_utf8_three_byte_shift;
		length = 3;
	}
	else if (code_point <= k_utf8_four_byte_maximum)
	{
		first_byte = (code_point | (k_utf8_four_byte_prefix << k_utf8_four_byte_shift)) >> k_utf8_four_byte_shift;
		length = 4;
	}
	else
	{
		length = 0;
	}

	if (length > 0 && buffer_size > 0)
	{
		buffer[0] = (byte)first_byte;
	}

	for (long i = 1; i < buffer_size && i < length; i++)
	{
		buffer[i] = (byte)(((code_point >> (k_utf8_continuation_bits * (length - i) - k_utf8_continuation_bits)) &
			k_utf8_payload_mask) | k_utf8_continuation_prefix);
	}

	return length;
}
