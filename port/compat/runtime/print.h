/* Format narrow and 16-bit text with Microsoft's argument and buffer
   rules. Start at port_format. It counts all characters even after
   the buffer fills. An exact fit has no terminator and only an
   overflow returns -1.
   On AArch64, port_values_fscanf also unpacks the game's destination
   addresses for the host's fscanf.
   Part of msvc_runtime.c. */

struct port_output {
	void *buffer;
	int wide;
	size_t count;
	size_t length; /* characters produced, written or not */
};

static void port_put(struct port_output *out, unsigned int c)
{
	if (out->length < out->count) {
		if (out->wide)
			((port_wchar *)out->buffer)[out->length] = (port_wchar)c;
		else
			((char *)out->buffer)[out->length] = (char)c;
	}
	out->length++;
}

static void port_pad(struct port_output *out, unsigned int c, int count)
{
	while (count-- > 0)
		port_put(out, c);
}

enum { port_size_64 = '6' }; /* ll or I64 */
struct port_spec {
	char flags[8];  /* the flag characters, in order */
	int minus, zero;
	int width;      /* 0 when none */
	int precision;  /* any negative value means unspecified */
	int size;       /* 'h', 'l', 'L', '6' (64 bits) or 0 */
	unsigned int conversion;
};

static int port_has_flag(const struct port_spec *spec, char c)
{
	return strchr(spec->flags, c) != NULL;
}

/* Append a flag once, leaving the next byte of the zeroed array as the terminator. */
static void port_add_flag(struct port_spec *spec, int *count, char flag)
{
	if (*count < (int)sizeof(spec->flags) - 1 && !port_has_flag(spec, flag))
		spec->flags[(*count)++] = flag;
}

/* Write the formatted floating-point number with padding to the
   requested width. Zero padding follows the sign, even for infinity
   and NaN. */
static void port_put_float(struct port_output *out, const struct port_spec *spec, const char *text)
{
	int length = (int)strlen(text);
	int pad = spec->width > length ? spec->width - length : 0;
	if (!spec->minus && !spec->zero)
		port_pad(out, ' ', pad);
	if (text[0] == '-' || text[0] == '+' || text[0] == ' ')
		port_put(out, (unsigned char)*text++);
	if (!spec->minus && spec->zero)
		port_pad(out, '0', pad);
	while (*text)
		port_put(out, (unsigned char)*text++);
	if (spec->minus)
		port_pad(out, ' ', pad);
}

/* Return true if the conversion reads a signed value and allows a sign prefix. */
static int port_integer_is_signed(unsigned int conversion)
{
	return conversion == 'd' || conversion == 'i';
}

/* Write an integer with its sign or prefix and field padding.
   Build the digits backward. Precision sets the minimum digit count
   and overrides zero padding. The sign or hex prefix precedes zeros. */
static void port_put_integer(struct port_output *out, const struct port_spec *spec,
                             unsigned int conversion, unsigned long long magnitude, int negative)
{
	char digits[24];
	char prefix[3];
	const char *letters = conversion == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
	unsigned int base = conversion == 'o' ? 8 : conversion == 'x' || conversion == 'X' ? 16 : 10;
	const int is_signed = port_integer_is_signed(conversion);
	int count = 0, zeros, spaces, prefix_length = 0;
	int i;

	for (; magnitude; magnitude /= base)
		digits[count++] = letters[magnitude % base];
	if (!count && spec->precision != 0)
		digits[count++] = '0';
	zeros = spec->precision > count ? spec->precision - count : 0;
	if (conversion == 'o' && port_has_flag(spec, '#') && !zeros &&
	    (!count || digits[count - 1] != '0'))
		zeros = 1;

	if (is_signed && negative)
		prefix[prefix_length++] = '-';
	else if (is_signed && port_has_flag(spec, '+'))
		prefix[prefix_length++] = '+';
	else if (is_signed && port_has_flag(spec, ' '))
		prefix[prefix_length++] = ' ';
	else if (base == 16 && port_has_flag(spec, '#') && count && digits[count - 1] != '0') {
		prefix[prefix_length++] = '0';
		prefix[prefix_length++] = (char)conversion;
	}

	/* Width and precision are capped so this fits in an int. */
	spaces = spec->width - prefix_length - zeros - count;
	if (spec->zero && !spec->minus && spec->precision < 0 && spaces > 0) {
		zeros += spaces;
		spaces = 0;
	}
	if (!spec->minus)
		port_pad(out, ' ', spaces);
	for (i = 0; i < prefix_length; i++)
		port_put(out, (unsigned char)prefix[i]);
	port_pad(out, '0', zeros);
	for (i = count - 1; i >= 0; i--)
		port_put(out, (unsigned char)digits[i]);
	if (spec->minus)
		port_pad(out, ' ', spaces);
}

/* Read one unsigned byte or 16-bit character from a string or format. */
static unsigned int port_text_unit(const void *text, int wide, size_t i)
{
	return wide ? ((const port_wchar *)text)[i] : ((const unsigned char *)text)[i];
}

static void port_put_string(struct port_output *out, const struct port_spec *spec,
                            const void *text, int wide_text)
{
	static const char null_text[] = "(null)";
	size_t length = 0;
	size_t i;
	int pad;
	if (!text) {
		text = null_text;
		wide_text = 0;
	}
	while ((spec->precision < 0 || length < (size_t)spec->precision) &&
	       port_text_unit(text, wide_text, length))
		length++;
	pad = spec->width > (int)length ? spec->width - (int)length : 0;
	if (!spec->minus)
		port_pad(out, spec->zero ? '0' : ' ', pad);
	for (i = 0; i < length; i++) {
		unsigned int c = port_text_unit(text, wide_text, i);
		/* The C locale has only 256 single-byte characters. */
		if (!out->wide && c > 0xff)
			c = '?';
		port_put(out, c);
	}
	if (spec->minus)
		port_pad(out, ' ', pad);
}

#include "print_float.h"

/* The largest width or precision, whether it comes from digits or an argument. */
#define PORT_MOST_WIDTH 0x1000000

static int port_most_width(int value)
{
	return value > PORT_MOST_WIDTH ? PORT_MOST_WIDTH : value;
}

static int port_format_number(const void *format, int wide, size_t *i)
{
	int value = 0;
	unsigned int c;
	while ((c = port_text_unit(format, wide, *i)) >= '0' && c <= '9') {
		value = port_most_width(value * 10 + (int)(c - '0'));
		(*i)++;
	}
	return value;
}

/* On AArch64 the game passes a four-byte address into its argument
   list. Pointers in that list are also four bytes. Align each value
   to its own width, including doubles and 64-bit integers. */
#if defined(__aarch64__)
typedef unsigned int port_values;
static void *port_value(port_values *values, unsigned int size)
{
	unsigned int at = (*values + size - 1) & -size;
	*values = at + size;
	return (void *)(size_t)at;
}
#define PORT_VALUE(values, type) (*(type *)port_value(&(values), sizeof(type)))
#define PORT_ADDRESS(values, type) ((type *)(size_t)PORT_VALUE(values, unsigned int))
#else
typedef va_list port_values;
#define PORT_VALUE(values, type) va_arg(values, type)
#define PORT_ADDRESS(values, type) va_arg(values, type *)
#endif

/* Decode the length modifier into spec->size. Return the index of the
   next character, or i if there is no modifier. */
static size_t port_read_size(const void *format, int wide, size_t i, struct port_spec *spec)
{
	unsigned int c = port_text_unit(format, wide, i);
	if (c == 'h' || c == 'w' || c == 'L') {
		spec->size = c == 'w' ? 'l' : (int)c;
		return i + 1;
	}
	if (c == 'l') {
		int twice = port_text_unit(format, wide, i + 1) == 'l';
		spec->size = twice ? port_size_64 : 'l';
		return i + 1 + (size_t)twice;
	}
	if (c == 'I') {
		unsigned int d1 = port_text_unit(format, wide, i + 1);
		unsigned int d2 = d1 ? port_text_unit(format, wide, i + 2) : 0;
		if (d1 == '6' && d2 == '4') {
			spec->size = port_size_64;
			return i + 3;
		}
		/* I alone means 32 bits, as I32 does */
		return d1 == '3' && d2 == '2' ? i + 3 : i + 1;
	}
	return i;
}

/* Reads a conversion specification starting just after % and returns the index of the conversion letter.
   Each * in the width or precision consumes an argument. */
static inline size_t port_read_spec(const void *format, int wide, size_t i, port_values *arguments,
                                    struct port_spec *spec)
{
	unsigned int c;
	int flag_count = 0;
	memset(spec, 0, sizeof(*spec));
	spec->precision = -1;
	for (;;) {
		c = port_text_unit(format, wide, i);
		if (c != '-' && c != '+' && c != ' ' && c != '#' && c != '0')
			break;
		port_add_flag(spec, &flag_count, (char)c);
		i++;
	}
	if (port_text_unit(format, wide, i) == '*') {
		spec->width = PORT_VALUE(*arguments, int);
		/* A negative width implies the '-' flag. Cap it before negating. */
		if (spec->width < 0) {
			spec->width = spec->width < -PORT_MOST_WIDTH ? PORT_MOST_WIDTH : -spec->width;
			port_add_flag(spec, &flag_count, '-');
		}
		spec->width = port_most_width(spec->width);
		i++;
	} else {
		spec->width = port_format_number(format, wide, &i);
	}

	if (port_text_unit(format, wide, i) == '.') {
		i++;
		if (port_text_unit(format, wide, i) == '*') {
			spec->precision = port_most_width(PORT_VALUE(*arguments, int));
			i++;
		} else {
			spec->precision = port_format_number(format, wide, &i);
		}
	}
	spec->minus = port_has_flag(spec, '-');
	spec->zero = port_has_flag(spec, '0');
	i = port_read_size(format, wide, i, spec);
	spec->conversion = port_text_unit(format, wide, i);
	return i;
}

/* Determines whether a character or string argument is wide.
   %c and %s use the output's character type, %C and %S the other type.
   An explicit h (narrow) or l or w (wide) takes precedence. */
static int port_wide_argument(const struct port_spec *spec, int wide)
{
	if (spec->size == 'h')
		return 0;
	if (spec->size == 'l')
		return 1;
	return (spec->conversion == 'c' || spec->conversion == 's') == (wide != 0);
}

static void port_convert_character(struct port_output *out, struct port_spec *spec, unsigned int value)
{
	port_wchar one[2];
	one[0] = (port_wchar)(value & (port_wide_argument(spec, out->wide) ? 0xffff : 0xff));
	one[1] = 0;
	spec->precision = -1;
	if (one[0]) {
		port_put_string(out, spec, one, 1);
	} else {
		/* port_put_string would treat this character as an empty string. */
		const int pad = spec->width > 1 ? spec->width - 1 : 0;
		if (!spec->minus)
			port_pad(out, ' ', pad);
		port_put(out, 0);
		if (spec->minus)
			port_pad(out, ' ', pad);
	}
}

/* Read and write an integer argument for d, i, o, u, x or X.
   Use 64 bits for I64 and ll, 16 for h and 32 for any other size. */
static void port_convert_integer(struct port_output *out, struct port_spec *spec, port_values *arguments)
{
	const int is_signed = port_integer_is_signed(spec->conversion);
	unsigned long long magnitude;
	long long value;
	int negative;
	if (spec->size == port_size_64) {
		value = PORT_VALUE(*arguments, long long);
	} else {
		value = PORT_VALUE(*arguments, int);
		if (spec->size == 'h')
			value = is_signed ? (short)value : (unsigned short)value;
		else if (!is_signed)
			value = (unsigned int)value;
	}
	negative = is_signed && value < 0;
	magnitude = negative ? 0 - (unsigned long long)value : (unsigned long long)value;
	port_put_integer(out, spec, spec->conversion, magnitude, negative);
}

static inline void port_convert(struct port_output *out, struct port_spec *spec, port_values *arguments)
{
	switch (spec->conversion) {
	case 'c':
	case 'C':
		port_convert_character(out, spec, (unsigned int)PORT_VALUE(*arguments, int));
		break;
	case 's':
	case 'S':
		port_put_string(out, spec, PORT_ADDRESS(*arguments, const void), port_wide_argument(spec, out->wide));
		break;
	case 'd':
	case 'i':
	case 'o':
	case 'u':
	case 'x':
	case 'X':
		port_convert_integer(out, spec, arguments);
		break;
	case 'e':
	case 'E':
	case 'f':
	case 'g':
	case 'G':
		port_format_float(out, PORT_VALUE(*arguments, double), spec);
		break;
	case 'p':
		/* A pointer defaults to eight uppercase hex digits. */
		if (spec->precision < 0)
			spec->precision = 8;
		port_put_integer(out, spec, 'X', (unsigned long)(size_t)PORT_ADDRESS(*arguments, void), 0);
		break;
	case 'n':
		if (spec->size == 'h')
			*PORT_ADDRESS(*arguments, short) = (short)out->length;
		else
			*PORT_ADDRESS(*arguments, int) = (int)out->length;
		break;
	default:
		/* "%%", and an unknown conversion's letter as it stands */
		port_put(out, spec->conversion);
		break;
	}
}

static int port_format(void *buffer, int wide, size_t count, const void *format, port_values arguments)
{
	struct port_output out = {buffer, wide, buffer ? count : 0, 0};
	size_t i = 0;
	for (;;) {
		struct port_spec spec;
		unsigned int c = port_text_unit(format, wide, i++);
		if (!c)
			break;
		if (c != '%') {
			port_put(&out, c);
			continue;
		}
		i = port_read_spec(format, wide, i, &arguments, &spec);
		if (!spec.conversion)
			break;
		i++;
		port_convert(&out, &spec, &arguments);
	}

	if (out.length < count) {
		port_put(&out, 0);
		return (int)out.length - 1;
	}
	if (out.length == count)
		return (int)count;
	return -1;
}

int _vsnprintf(char *buffer, size_t count, const char *format, port_values arguments)
{
	return port_format(buffer, 0, count, format, arguments);
}

int _vsnwprintf(port_wchar *buffer, size_t count, const port_wchar *format, port_values arguments)
{
	return port_format(buffer, 1, count, format, arguments);
}

#if defined(__aarch64__)
/* arm64.py redirects variadic calls here with the game's argument list. */
int port_values_sprintf(char *buffer, const char *format, port_values values)
{
	return port_format(buffer, 0, (size_t)0x7fffffff, format, values);
}

#define PORT_PRINTF_MAX_BYTES (64 * 1024 * 1024)

int port_values_printf(const char *format, port_values values)
{
	size_t room = 1024;
	char *text = malloc(room);
	int length = -1;
	/* port_format says -1 as long as the text does not fit */
	while (text && (length = port_format(text, 0, room, format, values)) < 0 && room < PORT_PRINTF_MAX_BYTES) {
		free(text);
		room *= 4;
		text = malloc(room);
	}
	if (length > 0)
		length = (int)fwrite(text, 1, (size_t)length, stdout);
	free(text);
	return length;
}

/* Unpack up to eight four-byte destination addresses for the host's
   fscanf. Neither %% nor a suppressed conversion (%*) takes an address. */
int port_values_fscanf(FILE *file, const char *format, port_values values)
{
	const unsigned int *at = (const unsigned int *)(size_t)values;
	void *to[8] = {0};
	int places = 0, i;
	for (i = 0; format[i]; i++) {
		if (format[i] != '%')
			continue;
		if (format[i + 1] == '%')
			i++;
		else if (format[i + 1] != '*' && places < 8)
			places++;
	}
	for (i = 0; i < places; i++)
		to[i] = (void *)(size_t)at[i];
#ifdef PORT_APP
	/* The first field of the game's stream record is the host FILE pointer. */
	file = *(FILE **)file;
#endif
	return fscanf(file, format, to[0], to[1], to[2], to[3], to[4], to[5], to[6], to[7]);
}
#endif
