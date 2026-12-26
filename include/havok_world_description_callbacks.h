/* The Havok world descriptor uses these callbacks to read and apply simulation settings. */

#ifndef HAVOK_WORLD_DESCRIPTION_CALLBACKS_H
#define HAVOK_WORLD_DESCRIPTION_CALLBACKS_H

class c_havok_world_settings_reader;
struct s_havok_world_settings_snapshot;
class c_havok_world_settings_writer;

/* The snapshot includes gravity, broad phase bounds, solver settings and collision options. It expresses
   the penetration increment as a fraction of the penetration limit, which must be nonzero.
   The destination's weld alignment limit stays unchanged. */
void __cdecl havok_world_export_settings(
	c_havok_world_settings_reader const *object, s_havok_world_settings_snapshot *out);

/* The world updates gravity, sleep test intervals and solver settings. It recalculates the step factors
   from a nonzero iteration count. Broad phase bounds and collision options stay unchanged. */
void __cdecl havok_world_apply_settings(c_havok_world_settings_writer *object, void const *record);

#endif
