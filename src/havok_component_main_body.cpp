// @flags /O2 /Ob1 /Gr

#include "base_definitions.h"
#include "havok_component_main_body.h"
#include "havok_components.h"

__declspec(noinline) short havok_component_main_body_index(const s_havok_component *component);

// An index outside the component's rigid body array counts as NONE.
// @retail 0x000b67a0
inline short havok_component_main_body_index(const s_havok_component *component)
{
	signed char index = component->main_rigid_body_index;
	if (index >= 0 && index < component->rigid_bodies.size)
	{
		return index;
	}
	return NONE;
}
