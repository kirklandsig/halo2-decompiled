/* port/runtime/older_linux.c: lets the game's program start on a Linux system
   older than the one it was made on.

   A program does not start where the C library is older than the newest name
   it asks for. The headers of glibc 2.38 and later turn the calls that read
   numbers (strtol, sscanf and their like) into names of 2.38, so one such call
   would keep the program from Ubuntu 22.04, which has 2.35, and Debian 12,
   with 2.36. So those names are defined here, over the ones that every version
   has. All that is lost is the reading of binary numbers ("0b101"), which
   nothing in the port needs. linux/test.py checks that a test program linked
   with the runtime needs at most glibc 2.34. The packaged game may need
   glibc 2.35 (docs/linux.md, "Older Linux systems").

   The whole family is here, used today or not, since nothing at a call shows
   that its name is a new one; only the calls for wide text and those that are
   given a locale (strtol_l) are left out. The names are hidden: a library that
   the program loads keeps the C library's own. */
#ifdef __linux__
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __GLIBC__
#define PORT_HIDDEN __attribute__((visibility("hidden")))
/* a call that reads a number: the older name, spelled here so that no header
   renames it, and the one of 2.38 over it */
#define PORT_OLDER_NUMBER(type, name) \
	type port_older_##name(const char *text, char **end, int base) __asm__(#name); \
	type port_newer_##name(const char *text, char **end, int base) __asm__("__isoc23_" #name) PORT_HIDDEN; \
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

/* the calls that read by a format: the two older names (__isoc99_), and the
   six of 2.38 (__isoc23_), which are defined below over those two */
int port_older_vsscanf(const char *text, const char *format, va_list values) __asm__("__isoc99_vsscanf");
int port_older_vfscanf(FILE *file, const char *format, va_list values) __asm__("__isoc99_vfscanf");
int port_newer_vsscanf(const char *text, const char *format, va_list values) __asm__("__isoc23_vsscanf") PORT_HIDDEN;
int port_newer_vfscanf(FILE *file, const char *format, va_list values) __asm__("__isoc23_vfscanf") PORT_HIDDEN;
int port_newer_vscanf(const char *format, va_list values) __asm__("__isoc23_vscanf") PORT_HIDDEN;
int port_newer_sscanf(const char *text, const char *format, ...) __asm__("__isoc23_sscanf") PORT_HIDDEN;
int port_newer_fscanf(FILE *file, const char *format, ...) __asm__("__isoc23_fscanf") PORT_HIDDEN;
int port_newer_scanf(const char *format, ...) __asm__("__isoc23_scanf") PORT_HIDDEN;

int port_newer_vsscanf(const char *text, const char *format, va_list values)
{
	return port_older_vsscanf(text, format, values);
}

int port_newer_vfscanf(FILE *file, const char *format, va_list values)
{
	return port_older_vfscanf(file, format, values);
}

int port_newer_vscanf(const char *format, va_list values)
{
	return port_older_vfscanf(stdin, format, values);
}

int port_newer_sscanf(const char *text, const char *format, ...)
{
	va_list values;
	int read;
	va_start(values, format);
	read = port_older_vsscanf(text, format, values);
	va_end(values);
	return read;
}

int port_newer_fscanf(FILE *file, const char *format, ...)
{
	va_list values;
	int read;
	va_start(values, format);
	read = port_older_vfscanf(file, format, values);
	va_end(values);
	return read;
}

int port_newer_scanf(const char *format, ...)
{
	va_list values;
	int read;
	va_start(values, format);
	read = port_older_vfscanf(stdin, format, values);
	va_end(values);
	return read;
}
#endif
#endif
