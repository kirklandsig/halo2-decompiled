#ifndef SCENARIO_SQUADS_H
#define SCENARIO_SQUADS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "vector_magnitudes.h"
#include "path_point_positions.h"

/* A starting location of a squad. placement_index is the placed vehicle that the actor comes out of, or NONE.
   vehicle_seat_mode is the kind of seat in a vehicle of its own: 6 creates the vehicle without the actor, and
   7 the actor without a vehicle. */
#pragma pack(push, 2)
struct s_squad_starting_location
{
	long location_name;
	s_path_node_position position;
	vector2f facing;
	byte flags;
	byte unknown1d[0x3];
	short character_type_index;
	short primary_weapon_index;
	short secondary_weapon_index;
	byte unknown26[2];
	short vehicle_type_index;
	union { word vehicle_seat_mode; short signed_vehicle_seat_mode; };
	short grenade_type;
	short creature_count;
	long variant;
	long vehicle_variant;
	real movement_distance;
	short placement_index;
	short movement_mode;
	char command_script_name[32];
	short command_script_index;
	byte unknown62[0x2];
};
#pragma pack(pop)
CHECK_LAYOUT(__alignof(s_squad_starting_location) == 2);
CHECK_SIZE(s_squad_starting_location, 0x64);
CHECK_OFFSET(s_squad_starting_location, primary_weapon_index, 0x22);
CHECK_OFFSET(s_squad_starting_location, secondary_weapon_index, 0x24);
CHECK_OFFSET(s_squad_starting_location, grenade_type, 0x2c);
CHECK_OFFSET(s_squad_starting_location, variant, 0x30);
CHECK_OFFSET(s_squad_starting_location, movement_distance, 0x38);
CHECK_OFFSET(s_squad_starting_location, movement_mode, 0x3e);
CHECK_OFFSET(s_squad_starting_location, location_name, 0x0);
CHECK_OFFSET(s_squad_starting_location, position, 0x4);
CHECK_OFFSET(s_squad_starting_location, facing, 0x14);
CHECK_OFFSET(s_squad_starting_location, flags, 0x1c);
CHECK_OFFSET(s_squad_starting_location, character_type_index, 0x20);
CHECK_OFFSET(s_squad_starting_location, vehicle_type_index, 0x28);
CHECK_OFFSET(s_squad_starting_location, vehicle_seat_mode, 0x2a);
CHECK_OFFSET(s_squad_starting_location, vehicle_variant, 0x34);
CHECK_OFFSET(s_squad_starting_location, placement_index, 0x3c);
CHECK_OFFSET(s_squad_starting_location, command_script_name, 0x40);
CHECK_OFFSET(s_squad_starting_location, command_script_index, 0x60);

/* The squad supplies a command script for starting locations without a valid script of their own. */
struct s_squad_placement_definition
{
	byte unknown00[0x20];
	dword flags;
	union
	{
		short team;
		byte team_byte;
	};
	union
	{
		short parent;
		word parent_group;
	};
	byte unknown28[0x4];
	short normal_count;
	short legendary_count;
	short substitution_mode;
	byte unknown32[0x2];
	short vehicle_type_index;
	short character_type_index;
	short starting_zone;
	byte unknown3a[0x2];
	short primary_weapon_index;
	short secondary_weapon_index;
	short grenade_type;
	short order_index;
	long vehicle_variant;
	long count;
	s_squad_starting_location *entries;
	char command_script_name[32];
	short command_script_index;
	byte unknown72[0x2];
};
CHECK_SIZE(s_squad_placement_definition, 0x74);
CHECK_OFFSET(s_squad_placement_definition, normal_count, 0x2c);
CHECK_OFFSET(s_squad_placement_definition, legendary_count, 0x2e);
CHECK_OFFSET(s_squad_placement_definition, flags, 0x20);
CHECK_OFFSET(s_squad_placement_definition, team, 0x24);
CHECK_OFFSET(s_squad_placement_definition, team_byte, 0x24);
CHECK_OFFSET(s_squad_placement_definition, parent, 0x26);
CHECK_OFFSET(s_squad_placement_definition, parent_group, 0x26);
CHECK_OFFSET(s_squad_placement_definition, substitution_mode, 0x30);
CHECK_OFFSET(s_squad_placement_definition, vehicle_type_index, 0x34);
CHECK_OFFSET(s_squad_placement_definition, character_type_index, 0x36);
CHECK_OFFSET(s_squad_placement_definition, starting_zone, 0x38);
CHECK_OFFSET(s_squad_placement_definition, primary_weapon_index, 0x3c);
CHECK_OFFSET(s_squad_placement_definition, secondary_weapon_index, 0x3e);
CHECK_OFFSET(s_squad_placement_definition, grenade_type, 0x40);
CHECK_OFFSET(s_squad_placement_definition, order_index, 0x42);
CHECK_OFFSET(s_squad_placement_definition, vehicle_variant, 0x44);
CHECK_OFFSET(s_squad_placement_definition, count, 0x48);
CHECK_OFFSET(s_squad_placement_definition, entries, 0x4c);
CHECK_OFFSET(s_squad_placement_definition, command_script_name, 0x50);
CHECK_OFFSET(s_squad_placement_definition, command_script_index, 0x70);

struct s_squad_tree_group_definition
{
	byte unknown00[0x20];
	short parent;
	short order_index;
};
CHECK_SIZE(s_squad_tree_group_definition, 0x24);
CHECK_OFFSET(s_squad_tree_group_definition, parent, 0x20);
CHECK_OFFSET(s_squad_tree_group_definition, order_index, 0x22);

struct s_squad_selection
{
	union
	{
		short type;
		word unsigned_type;
	};
	byte unknown02[0x2];
	short palette_index;
	short entry_index;
};
CHECK_SIZE(s_squad_selection, 0x8);
CHECK_OFFSET(s_squad_selection, type, 0x0);
CHECK_OFFSET(s_squad_selection, unsigned_type, 0x0);
CHECK_OFFSET(s_squad_selection, palette_index, 0x4);
CHECK_OFFSET(s_squad_selection, entry_index, 0x6);

struct s_candidate_range_list
{
	long count;
	s_squad_selection *entries;
};
CHECK_SIZE(s_candidate_range_list, 0x8);
CHECK_OFFSET(s_candidate_range_list, count, 0x0);
CHECK_OFFSET(s_candidate_range_list, entries, 0x4);

struct s_ai_order_trigger_reference
{
	union
	{
		dword flags;
		struct
		{
			long inverted : 1;
			dword others : 31;
		};
	};
	union { short trigger_index; word unsigned_trigger_index; };
	short unknown06;
};
CHECK_SIZE(s_ai_order_trigger_reference, 0x8);
CHECK_OFFSET(s_ai_order_trigger_reference, flags, 0x0);
CHECK_OFFSET(s_ai_order_trigger_reference, trigger_index, 0x4);
CHECK_OFFSET(s_ai_order_trigger_reference, unsigned_trigger_index, 0x4);

struct s_ai_order_transition
{
	short next_order_index;
	short combine_mode;
	real delay_seconds;
	short dialogue;
	short unknown0a;
	long count;
	s_ai_order_trigger_reference *entries;
};
CHECK_SIZE(s_ai_order_transition, 0x14);
CHECK_OFFSET(s_ai_order_transition, next_order_index, 0x0);
CHECK_OFFSET(s_ai_order_transition, combine_mode, 0x2);
CHECK_OFFSET(s_ai_order_transition, delay_seconds, 0x4);
CHECK_OFFSET(s_ai_order_transition, dialogue, 0x8);
CHECK_OFFSET(s_ai_order_transition, count, 0xc);
CHECK_OFFSET(s_ai_order_transition, entries, 0x10);

struct s_order_area_switch
{
	short combine_mode;
	short dialogue;
	union
	{
		long count;
		short short_count;
	};
	s_ai_order_trigger_reference *entries;
};
CHECK_SIZE(s_order_area_switch, 0xc);
CHECK_OFFSET(s_order_area_switch, combine_mode, 0x0);
CHECK_OFFSET(s_order_area_switch, dialogue, 0x2);
CHECK_OFFSET(s_order_area_switch, count, 0x4);
CHECK_OFFSET(s_order_area_switch, short_count, 0x4);
CHECK_OFFSET(s_order_area_switch, entries, 0x8);

/* An order of the scenario. Its flags are at +0x24: 1 keeps it when the group gets another order, 2 keeps the
   squad awake, 0x10 makes a player's unit the target, and 0x20 uses the areas of the squad at +0x4e. The
   areas are at +0x54, with a second list at +0x5c that the squad can switch to. */
struct s_scenario_order
{
	byte unknown00[0x20];
	short style_index;
	byte unknown22[0x2];
	union
	{
		dword flags;
		byte low_flags;
	};
	short minimum_alertness;
	byte unknown2a[0x22];
	short script_index;
	short area_squad_index;
	real area_reach;
	s_candidate_range_list areas;
	s_candidate_range_list alternate_areas;
	long switch_count;
	s_order_area_switch *switches;
	long mask_count;
	long *masks;
	long transition_count;
	s_ai_order_transition *transitions;
};
CHECK_SIZE(s_scenario_order, 0x7c);
CHECK_OFFSET(s_scenario_order, style_index, 0x20);
CHECK_OFFSET(s_scenario_order, flags, 0x24);
CHECK_OFFSET(s_scenario_order, low_flags, 0x24);
CHECK_OFFSET(s_scenario_order, minimum_alertness, 0x28);
CHECK_OFFSET(s_scenario_order, script_index, 0x4c);
CHECK_OFFSET(s_scenario_order, area_squad_index, 0x4e);
CHECK_OFFSET(s_scenario_order, areas, 0x54);
CHECK_OFFSET(s_scenario_order, alternate_areas, 0x5c);
CHECK_OFFSET(s_scenario_order, switches, 0x68);
CHECK_OFFSET(s_scenario_order, mask_count, 0x6c);
CHECK_OFFSET(s_scenario_order, masks, 0x70);
CHECK_OFFSET(s_scenario_order, transition_count, 0x74);
CHECK_OFFSET(s_scenario_order, transitions, 0x78);

struct s_candidate_position
{
	s_path_node_position point;
	short area_index;
	byte unknown12[0x2];
	long sector;
	byte unknown18[0x8];
};
CHECK_SIZE(s_candidate_position, 0x20);
CHECK_OFFSET(s_candidate_position, point, 0x0);
CHECK_OFFSET(s_candidate_position, area_index, 0x10);
CHECK_OFFSET(s_candidate_position, sector, 0x14);

struct s_candidate_range
{
	byte unknown00[0x20];
	dword flags;
	s_path_node_position center;
	real radius;
	short first;
	short count;
	dword clusters[19];
};
CHECK_SIZE(s_candidate_range, 0x88);
CHECK_OFFSET(s_candidate_range, flags, 0x20);
CHECK_OFFSET(s_candidate_range, center, 0x24);
CHECK_OFFSET(s_candidate_range, radius, 0x34);
CHECK_OFFSET(s_candidate_range, first, 0x38);
CHECK_OFFSET(s_candidate_range, count, 0x3a);
CHECK_OFFSET(s_candidate_range, clusters, 0x3c);

struct s_candidate_block
{
	byte unknown00[0x24];
	short structure_index;
	byte unknown26[0x2];
	long count;
	s_candidate_position *positions;
	long range_count;
	s_candidate_range *ranges;
};
CHECK_SIZE(s_candidate_block, 0x38);
CHECK_OFFSET(s_candidate_block, structure_index, 0x24);
CHECK_OFFSET(s_candidate_block, count, 0x28);
CHECK_OFFSET(s_candidate_block, positions, 0x2c);
CHECK_OFFSET(s_candidate_block, range_count, 0x30);
CHECK_OFFSET(s_candidate_block, ranges, 0x34);

#endif
