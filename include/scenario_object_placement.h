/* The scenario pairs each object placement with a palette entry. Some objects live across the map,
   others appear and disappear as the player moves between structure BSPs. */

#ifndef SCENARIO_OBJECT_PLACEMENT_H
#define SCENARIO_OBJECT_PLACEMENT_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

/* One entry in the scenario palette for an object type. Several placements can share the same tag. */
struct s_scenario_palette_entry
{
	byte unknown00[4];
	long tag_index; /* NONE if the tag is missing. */
	byte unknown08[0x28 - 0x8];
};
CHECK_OFFSET(s_scenario_palette_entry, tag_index, 0x4);
CHECK_SIZE(s_scenario_palette_entry, 0x28);

struct s_scenario_block
{
	long count;
	byte *elements;
};
CHECK_SIZE(s_scenario_block, 8);

enum { k_placement_tint_color_count = 4 };

// Each type supplies its own stride. s_scenery_placement in scenery.cpp describes the tail
// from 0x4c for scenery, the only type that uses multiplayer_flags.
struct s_scenario_object_placement
{
	short palette_index;
	short name_index;
	dword flags;
	point3f position;
	vector3f rotation;
	real scale;
	byte unknown24[2];
	word bsp_mask;
	/* object_find_by_identifier reads all eight bytes of s_placement_identifier starting here. */
	long unique_id;
	short origin_bsp_index;
	char type;
	char source;
	char bsp_policy;
	byte unknown31[3];
	long model_choice_id;
	long tint_mask;
	dword tint_colors[k_placement_tint_color_count];
	byte type_specific[0x5a - 0x4c];
	word multiplayer_flags;
};

CHECK_OFFSET(s_scenario_object_placement, name_index, 2);
CHECK_OFFSET(s_scenario_object_placement, unique_id, 0x28);
CHECK_OFFSET(s_scenario_object_placement, origin_bsp_index, 0x2c);
CHECK_OFFSET(s_scenario_object_placement, type, 0x2e);
CHECK_OFFSET(s_scenario_object_placement, source, 0x2f);
CHECK_OFFSET(s_scenario_object_placement, type_specific, 0x4c);
CHECK_OFFSET(s_scenario_object_placement, multiplayer_flags, 0x5a);
CHECK_SIZE(s_scenario_object_placement, 0x5c);

struct s_object_placement_data;

/* An explicit BSP mask must include the loaded BSP. Otherwise named and map-wide placements can
   spawn anywhere. Other placements need a matching origin BSP or NONE.
   force bypasses the flag that prevents automatic creation. */
bool __fastcall object_placement_can_spawn_here(s_scenario_object_placement const *record, bool force);

/* Restore an object hidden by a BSP switch to the loaded BSP. Other hidden objects are unchanged. */
void __fastcall object_placement_restore_hidden(long object_index);

/* On a change of BSP (NONE on unload), skip children and objects with no placement source.
   Keep objects tied to players and restore returning objects hidden by an earlier switch.
   Hide named and persistent objects that cannot stay. Delete the rest unless replicated on a client. */
void __stdcall object_placement_on_bsp_change(short bsp_index);

/* Return true if the placement can be built from its palette tag. If the palette entry exists but
   its tag is NONE, return false after writing the identifier, scenario index and physics-at-rest flag.
   Multiplayer scenery can override the creation flag by game type. The scenario can put any object
   at rest. start_at_rest also requests this for units, machines, crates and creatures. */
bool __fastcall object_placement_build_from_scenario(
	s_scenario_block *palette, long type, long placement_index, s_scenario_object_placement const *record,
	bool start_at_rest, s_object_placement_data *placement);

/* Spawn automatic placements that are named, persistent or have a BSP policy other than origin only.
   With skip_existing, skip identifiers already in the world. */
void __fastcall object_placement_spawn_map_objects(bool skip_existing);

/* Mark existing placements by type and index before spawning missing objects for the new BSP. Named and
   persistent objects belong to the map load. */
void __fastcall object_placement_spawn_missing_bsp_objects();

/* Spawn missing objects unless the current cutscene suppresses placement. */
void object_placement_on_bsp_load(void);

#endif
