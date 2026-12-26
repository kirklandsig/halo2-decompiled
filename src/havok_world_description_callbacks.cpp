// @flags /O2 /GL-
// The Havok world descriptor uses these callbacks to read and apply simulation settings.

#include "havok_world_description_callbacks.h"

// Copies the world's gravity, broad phase bounds, solver settings and collision options into the snapshot.
// The penetration limit must be nonzero. The snapshot stores the penetration increment as a fraction
// of that limit. The destination's weld alignment limit stays unchanged.
// @retail 0x3111a0
void __cdecl havok_world_export_settings(c_havok_world_settings_reader const *object, s_havok_world_settings_snapshot *out)
{
	object->havok_world_get_description(out);
}

// The world updates gravity, sleep test intervals and solver settings. It recalculates the step factors
// from a nonzero iteration count and keeps its current broad phase bounds.
// @retail 0x3111b0
void __cdecl havok_world_apply_settings(c_havok_world_settings_writer *object, void const *record)
{
	object->havok_world_apply_description(record);
}
