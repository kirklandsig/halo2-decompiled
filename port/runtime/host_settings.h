/* port/runtime/host_settings.h: a setting's value, as plain C calls for the
   port's host code.

   A setting's value is the environment's. A player may put some settings
   into the settings file (settings.txt) instead. settings_table.h lists all
   settings and says which of them the file may have. At startup settings.c
   reads the file and puts its values into the environment. A value that is
   there already stays, with the few exceptions that settings.c names. With
   neither, the value is the one the reading code has built in.

   The header stands alone and includes no platform type, so host code and game
   objects can include it, and a program without settings.c too. */
#ifndef PORT_HOST_SETTINGS_H
#define PORT_HOST_SETTINGS_H

#include "host_paths.h" /* PORT_HOST_CALL */

#if defined(_WIN32) || defined(__cplusplus)
#ifdef __cplusplus
extern "C" {
#endif
char *PORT_HOST_CALL getenv(const char *name);
unsigned long PORT_HOST_CALL strtoul(const char *text, char **end, int base);
#ifdef __cplusplus
}
#endif
#else
#include <stdlib.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Returns the value of a setting, or null when it is missing or empty. The
   caller then uses its built-in value. A value of the file has been checked
   against the table; the environment's comes as it is, and the caller says
   what it cannot use. The text belongs to the environment and may change with it.
   Any thread may ask. */
static inline const char *port_setting(const char *name)
{
	const char *value = getenv(name);
	return value && *value ? value : (const char *)0;
}

/* whether a setting that is on by itself was turned off, by the value 0 */
static inline int port_setting_off(const char *name)
{
	const char *value = port_setting(name);
	return value && value[0] == '0' && !value[1];
}

/* whether a setting that is off by itself was turned on, by the value 1 */
static inline int port_setting_on(const char *name)
{
	const char *value = port_setting(name);
	return value && value[0] == '1' && !value[1];
}

/* Returns the setting as an unsigned long, or USUAL if it is missing,
   empty or has characters left after conversion. strtoul accepts leading
   whitespace and a sign. A leading 0x selects hexadecimal and a leading
   0 selects octal. On overflow the result is strtoul's value, even if
   it sets errno. */
static inline unsigned long port_setting_number(const char *name, unsigned long usual)
{
	const char *value = port_setting(name);
	char *end;
	unsigned long number;
	if (!value)
		return usual;
	number = strtoul(value, &end, 0);
	return *end ? usual : number;
}

#ifdef __cplusplus
}
#endif

#endif
