/* The scenario supplies placements and palettes for each object type. */

#ifndef SCENARIO_OBJECT_PLACEMENT_H
#define SCENARIO_OBJECT_PLACEMENT_H

#include "base_definitions.h"
#include "layout_checks.h"

/* Each 0x28-byte palette entry identifies a tag. */
struct s_scenario_palette_entry
{
	byte unknown00[4];
	long tag_index;
	byte unknown08[0x28 - 0x8];
};
CHECK_OFFSET(s_scenario_palette_entry, tag_index, 0x4);
CHECK_SIZE(s_scenario_palette_entry, 0x28);

struct s_scenario_object_placement;
struct s_scenario_block;
struct s_object_placement_data;

/* Creation on demand bypasses the automatic placement flag. An explicit BSP mask still applies. */
bool __fastcall object_placement_can_spawn_here(s_scenario_object_placement const *datum, bool force);

void __fastcall object_placement_restore_hidden(long object_index);

/* Objects tied to players stay through a switch. Only objects hidden by a previous switch can become
   visible again here. */
void __stdcall object_placement_on_bsp_change(short bsp_index);

/* Build placement data from the palette tag and scenario overrides. For scenery, a multiplayer game type
   mask can override the usual creation flag. */
bool __fastcall object_placement_build_from_scenario(
	s_scenario_block *palette, long type, long unknown10, s_scenario_object_placement const *datum,
	bool unknown, s_object_placement_data *data);

/* The caller can skip objects whose unique identifiers are already present. */
void __fastcall object_placement_spawn_map_objects(bool skip_existing);

/* Mark existing placements by type and index before spawning missing objects for the new BSP. Named and
   persistent objects belong to the map load. */
void __fastcall object_placement_spawn_missing_bsp_objects();

/* Skip placement only when both cutscene flags at offsets 5 and 7 are set. */
void object_placement_on_bsp_load(void);

#endif
