/* Shared decoding for graphics settings that enable a shortcut and its check.
   Each caller keeps its own first-use actions and cached mode. */
#ifndef PORT_GRAPHICS_SETTINGS_H
#define PORT_GRAPHICS_SETTINGS_H

#include <stdlib.h>
#include <string.h>

/* Return 0 for "0", 2 for "check" and 1 for any other value, including an unset or empty one. */
static inline int port_graphics_check_mode(char const *value)
{
	if (value && !strcmp(value, "0"))
		return 0;
	return value && !strcmp(value, "check") ? 2 : 1;
}

/* Return 1 unless the environment setting is "0". Cache the result in
   *cached, which the caller initializes to -1.
   Several bands can read the setting at once. They all compute the
   same value, and no other data is published with it. */
static inline int port_graphics_enabled(int *cached, char const *name)
{
	int on = __atomic_load_n(cached, __ATOMIC_RELAXED);
	if (on < 0)
	{
		on = port_graphics_check_mode(getenv(name)) != 0;
		__atomic_store_n(cached, on, __ATOMIC_RELAXED);
	}
	return on;
}

#endif
