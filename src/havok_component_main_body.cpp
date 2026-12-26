// @flags /O2 /Ob1 /Gr

#include "base_definitions.h"
#include "havok_component_main_body.h"

// Checks the main body index of a physics component. This view of s_havok_component exposes
// main_rigid_body_index at +0x18 and rigid_bodies.size at +0x74.
struct s_small_index
{
	byte unknown00[0x18];
	signed char index;
	byte unknown19[0x5b];
	long count;
};

__declspec(noinline) short havok_component_main_body_index(const s_small_index *component);

// An index outside the component's rigid body array counts as NONE.
// @retail 0x000b67a0
inline short havok_component_main_body_index(const s_small_index *component)
{
	signed char index = component->index;
	if (index >= 0 && index < component->count)
	{
		return index;
	}
	return NONE;
}
