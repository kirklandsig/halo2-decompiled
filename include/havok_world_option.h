/* A yes or no that two methods of the physics world take as a single byte by value. When the world
   enables the contact threshold, the option says whether to register the listener that flags new
   contacts below the signed separation limit for rejection. When the collision filter is replaced,
   it says whether to recheck existing pairs and overlaps. The callers in havok_world_creation.cpp and
   havok_world_object_dispatch.cpp construct it. */

#ifndef HAVOK_WORLD_OPTION_H
#define HAVOK_WORLD_OPTION_H

#include "base_definitions.h"

struct s_havok_world_option
{
	byte is_enabled;
};

#endif
