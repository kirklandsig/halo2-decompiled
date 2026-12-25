/* port/compat/print_test.c: numbers printed through the compiler layer's runtime, for msvc_runtime_test.py.

   Each line it reads has a kind, a format and the number's bits in hex, such as "f %5.2f 3ff0000000000000". An
   underscore in the format stands for a space. For a double (f) or an integer (i) it writes the text that the
   runtime's _vsnprintf makes. On Linux a tab follows an integer's text and then what the PC's own C library makes of
   it: the two have the same rules there, and Windows's older library does not know C99's sizes.

   It reads and writes without stdin and stdout, which each Windows C library gives in its own way. */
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

/* The next line without its end, or 0 at the end of the input. */
static char *next_line(char *line)
{
	static char input[1 << 16];
	static int input_length, input_next;
	int length = 0;
	for (;;) {
		char c;
		if (input_next == input_length) {
			input_length = (int)_read(0, input, sizeof(input));
			input_next = 0;
			if (input_length <= 0)
				return length ? (line[length] = 0, line) : 0;
		}
		c = input[input_next++];
		if (c == '\n') {
			line[length] = 0;
			return line;
		}
		if (c != '\r' && length < LINE_SIZE - 1)
			line[length++] = c;
	}
}

static void write_text(const char *text)
{
	int length = 0;
	while (text[length])
		length++;
	(void)!_write(1, text, (unsigned int)length);
}

/* Cuts the line behind its format, puts the spaces back and gives the number's bits. */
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

/* I64 and ll take 64 bits, every other size and %p take 32. */
static int is_wide(const char *format)
{
	for (; *format; format++)
		if ((format[0] == 'I' && format[1] == '6' && format[2] == '4') || (format[0] == 'l' && format[1] == 'l'))
			return 1;
	return 0;
}

static void print_double(char *text, const char *format, unsigned long long bits)
{
	union { unsigned long long bits; double value; } number;
	number.bits = bits;
	print(text, format, number.value);
}

static void print_integer(char *text, const char *format, unsigned long long bits)
{
	if (is_wide(format))
		print(text, format, (long long)bits);
	else
		print(text, format, (int)(unsigned int)bits);
}

#ifndef _WIN32
/* Microsoft's sizes in C99's spelling: I64 is ll, I32 and I are none, %p is %X with 8 digits unless the format says
   how many. */
static void host_format(const char *format, char *host)
{
	int precision = 0;
	for (; *format; format++) {
		if (*format == '.')
			precision = 1;
		if (format[0] == 'I' && format[1] == '6' && format[2] == '4') {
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

static void write_host_integer(const char *format, unsigned long long bits)
{
	char host[LINE_SIZE], text[TEXT_SIZE];
	host_format(format, host);
	if (is_wide(format))
		snprintf(text, sizeof(text), host, (long long)bits);
	else
		snprintf(text, sizeof(text), host, (int)(unsigned int)bits);
	write_text("\t");
	write_text(text);
}
#endif

int __cdecl main(void)
{
	static char line[LINE_SIZE], text[TEXT_SIZE];
	while (next_line(line)) {
		char *format = line + 2;
		unsigned long long bits = read_number(format);
		if (line[0] == 'f')
			print_double(text, format, bits);
		else
			print_integer(text, format, bits);
		write_text(text);
#ifndef _WIN32
		if (line[0] == 'i')
			write_host_integer(format, bits);
#endif
		write_text("\n");
	}
	return 0;
}
