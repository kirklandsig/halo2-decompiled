/* The objects that a scenario places in its map, and the functions that create them and that hide, restore or
   delete them as the player moves between structure BSPs, the sections of the map.
   A placement selects the object's tag through an entry of a palette, the list of tags for its object type. A
   palette index of NONE means there is no entry. A persistent object is one that a BSP switch hides instead of
   deleting when it cannot stay. Units, items, machines, controls, crates and creatures are persistent, and so is
   scenery whose model has damage data. */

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

/* An array in the scenario. The element type depends on the block. */
struct s_scenario_block
{
	long count;
	byte *elements;
};
CHECK_SIZE(s_scenario_block, 8);

enum { k_placement_tint_color_count = 4 };

// Walk a placement array by the object type's scenario_datum_size (object_dispatch.h).
// The first 0x34 bytes are common. Only units, weapons, scenery and crates use the model and tint fields.
// The 0x5c bytes here fit scenery. See s_scenery_placement in scenery.cpp for its fields from 0x4c.
// A weapon takes 0x54 bytes. See s_scenario_weapon_view in weapons.cpp for its rounds and flags from 0x4c.
// Only scenery uses multiplayer_flags.
// In flags, bit 0 prevents automatic creation, bit 6 prevents creation and bit 8 starts the physics at rest.
// In multiplayer_flags, bits 0 to 6 allow capture the flag, slayer, oddball, king of the hill, juggernaut,
// territories and assault. For these multiplayer engines, the mask replaces bit 6 of flags unless
// multiplayer_flags equals 0 or 0x7f.
struct s_scenario_object_placement
{
	short palette_index;
	short name_index;
	dword flags;
	point3f position;
	vector3f rotation; /* Yaw, pitch and roll in radians. */
	real scale; /* object_placement_build_from_scenario uses 1 unless this is positive. */
	byte unknown24[2];
	word bsp_mask;
	/* The eight bytes of an s_placement_identifier (placement_identifier.h) start here.
	   object_find_by_identifier compares the origin BSP only for _placement_source_with_origin_bsp. */
	long unique_id;
	union
	{
		long origin_bsp_type_source; /* The three fields below, copied to a new object together. */
		struct
		{
			short origin_bsp_index; /* NONE for a placement that belongs to no BSP. */
			char type;
			char source;
		};
	};
	char bsp_policy; /* e_scenario_bsp_policy in scenario_object_placement.cpp. */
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

/* Tells whether a placement can spawn in the loaded BSP. An explicit BSP mask must include it. Otherwise
   named and map-wide placements can spawn anywhere. Other placements need a matching origin BSP or NONE. force
   bypasses the flag that prevents automatic creation. */
bool __fastcall object_placement_can_spawn_here(s_scenario_object_placement const *record, bool force);

/* Shows an object that a BSP switch hid and assigns it to the loaded BSP. Other hidden objects are unchanged. */
void __fastcall object_placement_restore_hidden(long object_index);

/* Keeps, hides, deletes or restores objects on a change of BSP (NONE on unload). Children and objects with
   no placement source are skipped. Objects tied to players stay. An object hidden by an earlier switch
   can return if it can stay. Other hidden objects remain hidden. Of the visible objects that cannot stay,
   named and persistent objects are hidden. The rest are deleted unless replicated on a distributed client. */
void __stdcall object_placement_on_bsp_change(short bsp_index);

/* Fills placement with object creation data and returns true if the placement can be built from its palette tag.
   Returns false if creation is disabled or the type definition, palette entry or tag is missing.
   If only the tag is missing, the function still writes the identifier, scenario index and physics-at-rest flag.
   Multiplayer scenery can override the creation flag by game type. The scenario can put any object
   at rest. start_at_rest also requests this for units, machines, crates and creatures. */
bool __fastcall object_placement_build_from_scenario(
	s_scenario_block *palette, long type, long placement_index, s_scenario_object_placement const *record,
	bool start_at_rest, s_object_placement_data *placement);

/* Creates the objects of a loaded map: automatic placements that are named, persistent or have a BSP policy
   other than origin only. With skip_existing set, identifiers already in the world are skipped. */
void __fastcall object_placement_spawn_map_objects(bool skip_existing);

/* Creates the objects of the loaded BSP that do not exist yet. Named and persistent objects belong to the
   map load. */
void __fastcall object_placement_spawn_missing_bsp_objects();

/* Creates the loaded BSP's missing objects unless the current cutscene suppresses placement. */
void object_placement_on_bsp_load(void);

#endif
