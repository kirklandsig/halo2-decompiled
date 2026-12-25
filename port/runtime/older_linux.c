/* port/runtime/older_linux.c: the game's program on a Linux system older
   than the one it was made on.

   A program asks the C library for each name with the version the name is
   from, and does not start where the library is older than the newest of
   them. On a system whose library is 2.38 or newer, the headers turn the
   plain calls that read numbers (strtol and its like, sscanf, fscanf and
   theirs) into names of 2.38. All the new names add is the binary numbers of
   the newest C standard ("0b101", where the base is 0 or 2), which nothing in
   the port reads or writes. For one such call alone the program would not
   start on Ubuntu 22.04, whose library is 2.35, nor on Debian 12, with 2.36.

   So they are defined here over the names every version has, and every part
   of the program that calls one gets these at the link: each of the family
   but those for wide text, whether the port calls it today or not, since
   nothing at the call shows that its name is a new one. What is left asks
   for 2.34 at most (README.md, "Older Linux systems"; linux/test.py checks
   it). They are the program's alone: a library it loads (the window's, the
   sound's, a driver) looks in the program first, and keeps the C library's
   own this way. */
#ifdef __linux__
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __GLIBC__
#define PORT_ALONE __attribute__((visibility("hidden")))
/* a call that reads a number: the older name, spelled here so that no header
   renames it, and the one of 2.38 over it */
#define PORT_OLDER_NUMBER(type, name) \
	type port_older_##name(const char *text, char **end, int base) __asm__(#name); \
	type port_newer_##name(const char *text, char **end, int base) __asm__("__isoc23_" #name) PORT_ALONE; \
	type port_newer_##name(const char *text, char **end, int base) \
	{ \
		return port_older_##name(text, end, base); \
	}

PORT_OLDER_NUMBER(long, strtol)
PORT_OLDER_NUMBER(unsigned long, strtoul)
PORT_OLDER_NUMBER(long long, strtoll)
PORT_OLDER_NUMBER(unsigned long long, strtoull)
PORT_OLDER_NUMBER(intmax_t, strtoimax)
PORT_OLDER_NUMBER(uintmax_t, strtoumax)

int port_older_text(const char *text, const char *format, va_list values) __asm__("__isoc99_vsscanf");
int port_older_file(FILE *file, const char *format, va_list values) __asm__("__isoc99_vfscanf");
int port_newer_vsscanf(const char *text, const char *format, va_list values) __asm__("__isoc23_vsscanf") PORT_ALONE;
int port_newer_vfscanf(FILE *file, const char *format, va_list values) __asm__("__isoc23_vfscanf") PORT_ALONE;
int port_newer_vscanf(const char *format, va_list values) __asm__("__isoc23_vscanf") PORT_ALONE;
int port_newer_sscanf(const char *text, const char *format, ...) __asm__("__isoc23_sscanf") PORT_ALONE;
int port_newer_fscanf(FILE *file, const char *format, ...) __asm__("__isoc23_fscanf") PORT_ALONE;
int port_newer_scanf(const char *format, ...) __asm__("__isoc23_scanf") PORT_ALONE;

int port_newer_vsscanf(const char *text, const char *format, va_list values)
{
	return port_older_text(text, format, values);
}

int port_newer_vfscanf(FILE *file, const char *format, va_list values)
{
	return port_older_file(file, format, values);
}

int port_newer_vscanf(const char *format, va_list values)
{
	return port_older_file(stdin, format, values);
}

int port_newer_sscanf(const char *text, const char *format, ...)
{
	va_list values;
	int read;
	va_start(values, format);
	read = port_older_text(text, format, values);
	va_end(values);
	return read;
}

int port_newer_fscanf(FILE *file, const char *format, ...)
{
	va_list values;
	int read;
	va_start(values, format);
	read = port_older_file(file, format, values);
	va_end(values);
	return read;
}

int port_newer_scanf(const char *format, ...)
{
	va_list values;
	int read;
	va_start(values, format);
	read = port_older_file(stdin, format, values);
	va_end(values);
	return read;
}
#endif
#endif
