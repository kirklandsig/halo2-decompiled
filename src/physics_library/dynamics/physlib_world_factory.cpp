// @flags /O2 /GL- /GX
// The world class descriptor uses this factory to build a physics world from its settings.
// The game also constructs a world directly in physlib_world_creation.cpp.
#include "physlib_world.h"
#include "physlib_world_factory.h"
#include "layout_checks.h"

CHECK_SIZE(c_physlib_world, 0x260);

// Returns a new world built from the settings. k_physlib_world_version is the number that the constructor
// expects from its caller. With any other it reports an error.
// @retail 0x311140
c_physlib_world *__cdecl physlib_world_create_from_description(s_physlib_world_settings const &description)
{
	return new c_physlib_world(description, k_physlib_world_version);
}
