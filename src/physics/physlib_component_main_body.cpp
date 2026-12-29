// @flags /O2 /Ob1 /Gr
// Looks up the main rigid body of an object's physics component, the one that supplies the object's pose.

#include "base_definitions.h"
#include "physlib_component_main_body.h"
#include "physlib_components.h"

// Declared noinline here and defined inline below to match the original's code.
__declspec(noinline) short physlib_component_main_body_index(const s_physlib_component *component);

// Returns the index of the component's main rigid body, or NONE if there is none or it falls outside the
// rigid body array.
// @retail 0x000b67a0
inline short physlib_component_main_body_index(const s_physlib_component *component)
{
	signed char index = component->main_rigid_body_index;
	if (index >= 0 && index < component->rigid_bodies.size)
	{
		return index;
	}
	return NONE;
}
