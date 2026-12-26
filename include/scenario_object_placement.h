/* The scenario pairs each object placement with a palette entry. Some objects live across the map,
   others appear and disappear as the player moves between structure BSPs. */

#ifndef SCENARIO_OBJECT_PLACEMENT_H
#define SCENARIO_OBJECT_PLACEMENT_H

#include "base_definitions.h"
#include "layout_checks.h"

/* One entry in the scenario palette for an object type. Several placements can share the same tag. */
struct s_scenario_palette_entry
{
	byte unknown00[4];
	long tag_index; /* NONE if the tag is missing. */
	byte unknown08[0x28 - 0x8];
};
CHECK_OFFSET(s_scenario_palette_entry, tag_index, 0x4);
CHECK_SIZE(s_scenario_palette_entry, 0x28);

struct s_scenario_object_placement;
struct s_scenario_block;
struct s_object_placement_data;

/* Test the loaded BSP against the placement mask, or the origin BSP for unnamed, local objects.
   Forcing a spawn allows manual creation but still respects the BSP test. */
bool __fastcall object_placement_can_spawn_here(s_scenario_object_placement const *record, bool force);

/* Restore an object hidden by a BSP switch to the loaded BSP. Leave other hidden objects alone. */
void __fastcall object_placement_restore_hidden(long object_index);

/* Hide or delete objects that cannot stay in the next BSP (NONE on unload). Keep objects tied to players
   and restore returning objects hidden by an earlier switch. Skip the walk if the BSP hasn't changed. */
void __stdcall object_placement_on_bsp_change(short bsp_index);

/* Return true if the placement can be built from its palette tag. A missing tag still leaves the
   scenario identifier and index in placement. Multiplayer scenery can override the creation flag by game type.
   start_at_rest requests sleeping physics for units, machines, crates and creatures. */
bool __fastcall object_placement_build_from_scenario(
	s_scenario_block *palette, long type, long placement_index, s_scenario_object_placement const *record,
	bool start_at_rest, s_object_placement_data *placement);

/* Spawn eligible map-wide objects. With skip_existing, skip identifiers already in the world. */
void __fastcall object_placement_spawn_map_objects(bool skip_existing);

/* Mark existing placements by type and index before spawning missing objects for the new BSP. Named and
   persistent objects belong to the map load. */
void __fastcall object_placement_spawn_missing_bsp_objects();

/* Spawn missing objects unless the current cutscene suppresses placement. */
void object_placement_on_bsp_load(void);

#endif
