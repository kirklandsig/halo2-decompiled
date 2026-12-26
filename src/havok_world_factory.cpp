// @flags /O2 /GL- /GX
// The world class descriptor uses this factory to build a physics world from its settings.
// The game also constructs a world directly in havok_world_creation.cpp.
#include "havok_world.h"
#include "havok_world_factory.h"
#include "layout_checks.h"

CHECK_SIZE(c_havok_world, 0x260);

// Returns a new world built from the settings. k_havok_world_version is the number that the constructor
// expects from its caller. With any other it reports an error.
// @retail 0x311140
c_havok_world *__cdecl havok_world_create_from_description(s_havok_world_settings const &description)
{
	return new c_havok_world(description, k_havok_world_version);
}
