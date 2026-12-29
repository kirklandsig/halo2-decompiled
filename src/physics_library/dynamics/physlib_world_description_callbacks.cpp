// @flags /O2 /GL-
// These callbacks read the settings of a physics world and apply new ones. They belong to the world's type descriptor,
// the record that the physics library uses to create objects from descriptions and write them back.

#include "physlib_world_description_callbacks.h"

// Copies the world's gravity, broad phase bounds, sleep test intervals, solver settings and collision options
// into the snapshot.
// The broad phase searches for bodies whose bounding boxes overlap.
// The penetration limit must be nonzero. The snapshot stores the penetration increment as a fraction
// of that limit. The destination's weld alignment limit stays unchanged.
// @retail 0x3111a0
void __cdecl physlib_world_export_settings(c_physlib_world_settings_reader const *world, s_physlib_world_settings_snapshot *out)
{
	world->physlib_world_get_description(out);
}

// Applies gravity, sleep test intervals and solver settings from the description to the world.
// The description has the layout of s_physlib_world_settings in physlib_world_settings.h.
// The solver iteration count must be nonzero. The world recalculates the step factors
// and keeps its current broad phase bounds.
// @retail 0x3111b0
void __cdecl physlib_world_apply_settings(c_physlib_world_settings_writer *world, void const *description)
{
	world->physlib_world_apply_description(description);
}
