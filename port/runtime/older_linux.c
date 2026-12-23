/* port/runtime/older_linux.c: the game's program on a Linux system older
   than the one it was made on.

   A program asks the C library for each name with the version the name is
   from, and does not start where the library is older than the newest of
   them. On a system whose library is 2.38 or newer, the headers turn three
   plain calls (strtol, strtoul, sscanf) into names of 2.38. All the new
   names add is the binary numbers of the newest C standard ("0b101", where
   the base is 0 or 2), which nothing in the port reads or writes. For these
   three alone the program did not start on Ubuntu 22.04, whose library is
   2.35, and on Debian 12, with 2.36.

   So the three are defined here over the names every version has, and every
   part of the program that calls them gets these at the link. What is left
   asks for 2.34 at most (README.md, "Older Linux systems"; test.py checks
   it). */
#ifdef __linux__
#include <limits.h>
#include <stdarg.h>

#ifdef __GLIBC__
/* the older names, spelled here so that no header renames them */
long port_older_long(const char *text, char **end, int base) __asm__("strtol");
unsigned long port_older_unsigned(const char *text, char **end, int base) __asm__("strtoul");
int port_older_scan(const char *text, const char *format, va_list values) __asm__("__isoc99_vsscanf");

/* and the three of 2.38 */
long port_long_from_text(const char *text, char **end, int base) __asm__("__isoc23_strtol");
unsigned long port_unsigned_from_text(const char *text, char **end, int base) __asm__("__isoc23_strtoul");
int port_scan_text(const char *text, const char *format, ...) __asm__("__isoc23_sscanf");

long port_long_from_text(const char *text, char **end, int base)
{
	return port_older_long(text, end, base);
}

unsigned long port_unsigned_from_text(const char *text, char **end, int base)
{
	return port_older_unsigned(text, end, base);
}

int port_scan_text(const char *text, const char *format, ...)
{
	va_list values;
	int read;
	va_start(values, format);
	read = port_older_scan(text, format, values);
	va_end(values);
	return read;
}
#endif
#endif
