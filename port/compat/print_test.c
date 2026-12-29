/* Prints numbers through the runtime's _vsnprintf for msvc_runtime_test.py, one per line.
   Each input line gives the kind (i for an integer, f for a double), the format (underscores for spaces)
   and the hexadecimal bits. On Linux each integer gets the host's answer after a tab. host_format
   translates Microsoft's size modifiers and pointer format so the Linux formatter gives a comparable answer.
   A Windows program prints no host answer. The older Windows library lacks support for C99's ll modifier.
   File descriptors avoid differences between the Windows libraries' streams. */
#include <stdarg.h>
#include <stddef.h>
#ifdef _WIN32
int __cdecl _read(int handle, void *data, unsigned int count);
int __cdecl _write(int handle, const void *data, unsigned int count);
int __cdecl _vsnprintf(char *buffer, size_t count, const char *format, va_list arguments);
#else
#include <stdio.h>
#include <unistd.h>
#define __cdecl
#define _read read
#define _write write
int _vsnprintf(char *buffer, size_t count, const char *format, va_list arguments);
#endif

enum { LINE_SIZE = 256, TEXT_SIZE = 2048 };

static int print(char *text, const char *format, ...)
{
	va_list arguments;
	int result;
	va_start(arguments, format);
	result = _vsnprintf(text, TEXT_SIZE, format, arguments);
	va_end(arguments);
	return result;
}

/* Reads the next input line without its line ending. Returns 1 for a line,
   0 at EOF and -1 for a read error or a line too long for the buffer. */
static int next_line(char *line)
{
	static char input[1 << 16];
	static int input_length, input_next;
	int length = 0;
	for (;;) {
		char c;
		if (input_next == input_length) {
			input_length = (int)_read(0, input, sizeof(input));
			input_next = 0;
			if (input_length < 0)
				return -1;
			if (!input_length) {
				line[length] = 0;
				return length != 0;
			}
		}
		c = input[input_next++];
		if (c == '\n') {
			line[length] = 0;
			return 1;
		}
		if (c == '\r')
			continue;
		if (length == LINE_SIZE - 1)
			return -1;
		line[length++] = c;
	}
}

/* Write length bytes to standard output and return 1 if all are written.
   Return 0 on a write error, a negative length or a length of TEXT_SIZE
   or more. _vsnprintf can fill the buffer without terminating it. */
static int write_text(const char *text, int length)
{
	if (length < 0 || length >= TEXT_SIZE)
		return 0;
	while (length) {
		int sent = (int)_write(1, text, (unsigned int)length);
		if (sent <= 0)
			return 0;
		text += sent;
		length -= sent;
	}
	return 1;
}

/* Terminate the format in place, restore its spaces and return the
   hexadecimal value that follows it. */
static unsigned long long read_number(char *format)
{
	unsigned long long bits = 0;
	char *c = format;
	for (; *c && *c != ' '; c++)
		if (*c == '_')
			*c = ' ';
	if (*c)
		*c++ = 0;
	for (; *c; c++)
		bits = bits * 16 + (unsigned)(*c <= '9' ? *c - '0' : (*c | 0x20) - 'a' + 10);
	return bits;
}

/* Return 1 if Microsoft's 64-bit integer modifier starts here. */
static int is_i64(const char *format)
{
	return format[0] == 'I' && format[1] == '6' && format[2] == '4';
}

/* Returns 1 if the format takes a 64-bit argument, as I64 and ll do.
   Returns 0 for every other size and %p, which take 32 bits. */
static int is_wide(const char *format)
{
	for (; *format; format++)
		if (is_i64(format) || (format[0] == 'l' && format[1] == 'l'))
			return 1;
	return 0;
}

static int print_double(char *text, const char *format, unsigned long long bits)
{
	union { unsigned long long bits; double value; } number;
	number.bits = bits;
	return print(text, format, number.value);
}

static int print_integer(char *text, const char *format, unsigned long long bits)
{
	if (is_wide(format))
		return print(text, format, (long long)bits);
	return print(text, format, (int)(unsigned int)bits);
}

#ifndef _WIN32
/* Translate the format for the host's snprintf. Replace I64 with ll
   and drop I32 and I. Print pointers with %X and a default precision of 8. */
static void host_format(const char *format, char *host)
{
	int precision = 0;
	for (; *format; format++) {
		if (*format == '.')
			precision = 1;
		if (is_i64(format)) {
			*host++ = 'l';
			*host++ = 'l';
			format += 2;
		} else if (format[0] == 'I' && format[1] == '3' && format[2] == '2') {
			format += 2;
		} else if (*format == 'p') {
			if (!precision) {
				*host++ = '.';
				*host++ = '8';
			}
			*host++ = 'X';
		} else if (*format != 'I') {
			*host++ = *format;
		}
	}
	*host = 0;
}

static int write_host_integer(const char *format, unsigned long long bits)
{
	char host[3 * LINE_SIZE], text[TEXT_SIZE]; /* p expands to .8X */
	int length;
	host_format(format, host);
	if (is_wide(format))
		length = snprintf(text, sizeof(text), host, (long long)bits);
	else
		length = snprintf(text, sizeof(text), host, (int)(unsigned int)bits);
	return write_text("\t", 1) && write_text(text, length);
}
#endif

int __cdecl main(void)
{
	static char line[LINE_SIZE], text[TEXT_SIZE];
	int read_status;
	while ((read_status = next_line(line)) > 0) {
		char *format = line + 2;
		if ((line[0] != 'i' && line[0] != 'f') || line[1] != ' ')
			return 1;
		unsigned long long bits = read_number(format);
		int length = line[0] == 'f' ? print_double(text, format, bits) : print_integer(text, format, bits);
		if (!write_text(text, length))
			return 1;
#ifndef _WIN32
		if (line[0] == 'i' && !write_host_integer(format, bits))
			return 1;
#endif
		if (!write_text("\n", 1))
			return 1;
	}
	return read_status < 0;
}
