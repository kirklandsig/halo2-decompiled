/* Listener registration and collision filter replacement take a single byte by value. */

#ifndef HAVOK_WORLD_OPTION_H
#define HAVOK_WORLD_OPTION_H

#include "base_definitions.h"

struct s_havok_world_option
{
	byte is_enabled;

	/* Only callers supply constructors. The receiving functions read a plain byte. */
#ifdef HAVOK_WORLD_OPTION_CONSTRUCTORS
	HAVOK_WORLD_OPTION_CONSTRUCTORS
#endif
};

#endif
