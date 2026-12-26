// @flags /O2 /Ob1 /arch:SSE /Gr
/* Finds the interface through which the particle code reads a tag. The two interfaces are in
   visual_effects_particle_interfaces.cpp. The /Ob1 above belongs to the function: with other flags its callers do
   not take it in line where the original does. */

#include "particle_tag_interface.h"
#include "effects.h"

/* Returns the interface for a particle or particle model tag, set to that tag, or null for a tag of
   another group. There is one interface object of each kind, so the next call for that kind changes it. */
// @retail 0x137bd0
c_particle_tag_interface *particle_get_tag_interface(long tag_index)
{
	return particle_object_for_tag(tag_index);
}
