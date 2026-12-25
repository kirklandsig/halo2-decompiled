// @flags /O2 /GL- /GX
// The world class descriptor uses this factory to build a physics world from its settings.
// Havok is the third-party physics library that runs the simulation.
#include "havok_world.h"
#include "havok_world_factory.h"

typedef char assert_world_size[sizeof(c_havok_world) == 0x260 ? 1 : -1];

// The constructor checks the supplied version against 0x4f4c.
// @retail 0x311140
c_havok_world *__cdecl havok_world_create_from_description(s_havok_world_settings const &description)
{
	return new c_havok_world(description, 0x4f4c);
}
