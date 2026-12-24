// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates an object of 0x260 bytes from
// its description, with a fixed size argument of 0x4f4c.
#include "world_3101c0.h"

typedef char assert_allocation_311140[sizeof(c_havok_world) == 0x260 ? 1 : -1];

// Allocates and constructs a physics world from the supplied settings.
// @retail 0x311140
c_havok_world *__cdecl havok_world_create_from_description(s_havok_world_settings const &description)
{
	return new c_havok_world(description, 0x4f4c);
}
