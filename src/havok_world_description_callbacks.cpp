// @flags /O2 /GL-
// The Havok world descriptor uses these callbacks to read and apply simulation settings.

#include "havok_world_description_callbacks.h"

struct s_havok_world_collision_input;
struct s_havok_world_settings_snapshot;

class c_havok_world_settings_reader
{
public:
	s_havok_world_collision_input *link;
	void havok_world_get_description(s_havok_world_settings_snapshot *out) const;
};

// The snapshot includes gravity, broad phase bounds, solver settings and collision options.
// It expresses the penetration increment as a fraction of the penetration limit and
// leaves the destination's weld alignment limit unchanged.
// @retail 0x3111a0
void __cdecl havok_world_export_settings(c_havok_world_settings_reader const *object, s_havok_world_settings_snapshot *out)
{
	object->havok_world_get_description(out);
}

class c_havok_world_settings_writer
{
public:
	void havok_world_apply_description(void const *record);
};

// The world updates gravity, sleep test intervals and solver settings. It recalculates the step factors
// and keeps its current broad phase bounds.
// @retail 0x3111b0
void __cdecl havok_world_apply_settings(c_havok_world_settings_writer *object, void const *record)
{
	object->havok_world_apply_description(record);
}
