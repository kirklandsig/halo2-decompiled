// @flags /O2 /GL-
// These callbacks read the settings of a Havok world and apply new ones. They belong to the world's type
// descriptor, the record that Havok uses to create objects from descriptions and write them back.

#include "havok_world_description_callbacks.h"

// Copies the world's gravity, broad phase bounds, sleep test intervals, solver settings and collision options
// into the snapshot.
// The broad phase searches for bodies whose bounding boxes overlap.
// The penetration limit must be nonzero. The snapshot stores the penetration increment as a fraction
// of that limit. The destination's weld alignment limit stays unchanged.
// @retail 0x3111a0
void __cdecl havok_world_export_settings(c_havok_world_settings_reader const *object, s_havok_world_settings_snapshot *out)
{
	object->havok_world_get_description(out);
}

// Applies gravity, sleep test intervals and solver settings from the record to the world.
// The record is a world description with the layout of s_havok_world_settings.
// The solver iteration count must be nonzero. The world recalculates the step factors
// and keeps its current broad phase bounds.
// @retail 0x3111b0
void __cdecl havok_world_apply_settings(c_havok_world_settings_writer *object, void const *record)
{
	object->havok_world_apply_description(record);
}
