/* Listener registration and collision filter replacement take a single byte by value.
   The callers in havok_world_creation.cpp and havok_world_object_dispatch.cpp construct it. */

#ifndef HAVOK_WORLD_OPTION_H
#define HAVOK_WORLD_OPTION_H

#include "base_definitions.h"

struct s_havok_world_option
{
	byte is_enabled;
};

#endif
