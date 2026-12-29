/* The scenario places squads at starting locations and gives them orders. Start with
   s_squad_placement_definition for the squad and s_scenario_order for its orders.
   Orders tell actors where to fight and which triggers change their orders or the areas they use.
   s_scenario_firing_zone at the end groups the firing positions and areas of one structure BSP. */

#ifndef SCENARIO_SQUADS_H
#define SCENARIO_SQUADS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "vector_magnitudes.h"
#include "path_point_positions.h"
#include "firing_position_ownership.h"
#include "hs_scheduler.h"
#include "globals.h"

/* One place the squad can spawn. NONE for a character, weapon or vehicle uses the squad's choice.
   A placed vehicle can take over the spawn and release the actor later. The scenario packs these
   on two-byte boundaries. Temporary spawns use s_actor_spawn_placement. */
#pragma pack(push, 2)
struct s_squad_starting_location
{
	long location_name; /* Scripts identify actors and vehicles by this string ID. */
	s_path_node_position position;
	vector2f facing; /* Yaw and pitch in radians. */
	/* Bit 0 starts the actor unalerted, bit 3 gives this location priority and bit 4 hides the unit.
	   For swarms, bit 2 uses the supplied facing and takes precedence over bit 1, which throws the creatures. */
	byte flags;
	byte unknown1d[0x3];
	short character_type_index;
	short primary_weapon_index;
	short secondary_weapon_index;
	byte unknown26[2];
	short vehicle_type_index;
	/* Seat choice, with 6 for the vehicle alone and 7 for the actor alone. unit_seat_filters.h names
	   all the modes, from k_actor_seat (0) to k_spawn_actor_only (7). */
	union
	{
		word vehicle_seat_mode;
		short signed_vehicle_seat_mode; /* Spawn priority unless the preferred location flag gives it 100. */
	};
	short grenade_type; /* One-based choice, zero inherits from the squad. */
	short creature_count; /* Number of creatures to try to spawn. A nonpositive count requests ten. */
	long variant; /* Zero lets the character choose its model variant. */
	long vehicle_variant; /* Zero uses the squad's vehicle variant. */
	real movement_distance; /* Initial move along facing in world units, if positive. */
	short placement_index; /* Scenario vehicle placement, or NONE. */
	short movement_mode; /* 1 requests immediate climbing for a unit with a horizontal facing.
	                        2 requests immediate takeoff for a unit with flight enabled. */
	char command_script_name[k_hs_name_capacity];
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

/* The bit of s_squad_placement_definition::flags that starts the squad's actors inactive */
enum { k_start_inactive_bit = 10 };

/* A squad as the scenario defines it: its starting locations and the defaults for them. A command script
   needs both a nonempty name and a valid script index. A location's own script comes before the squad's. */
struct s_squad_placement_definition
{
	byte unknown00[0x20];
	dword flags; /* Bits 8 and 9 start the squad blind and deaf. Bit 10 starts its actors inactive.
	                Bit 12 spawns the squad at map start. Bit 13 blocks player entry on the selected
	                seat's owner, which can be a child of the vehicle, or on the vehicle if no seat is selected. */
	union
	{
		short team; /* Zero lets the character determine the team. */
		byte team_byte;
	};
	short parent; /* Parent squad group or NONE. */
	byte unknown28[0x4];
	short normal_count; /* Easy and Normal. Heroic averages this with legendary_count. */
	short legendary_count;
	short substitution_mode; /* Chooses the chance that a substitute character spawns. 1 and 2 use the mode one and
	                            mode two chances of the character. 3 disables substitution. 4 forces it if the
	                            mode two chance is positive and requests a roll at zero otherwise.
	                            Other values use the default chance. The campaign modifier can force
	                            substitution in every mode. */
	byte unknown32[0x2];
	short vehicle_type_index;
	short character_type_index;
	short starting_zone; /* Default source of firing positions, or NONE. */
	byte unknown3a[0x2];
	short primary_weapon_index;
	short secondary_weapon_index;
	short grenade_type; /* One-based choice, zero supplies no grenade type. */
	short order_index; /* Initial order or NONE. */
	long vehicle_variant; /* Zero leaves the default model variant in place. */
	long count; /* Number of starting locations. */
	s_squad_starting_location *entries;
	char command_script_name[k_hs_name_capacity];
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

/* A scenario group passes orders to its child groups and squads. */
struct s_squad_tree_group_definition
{
	byte unknown00[0x20];
	short parent; /* Parent squad group or NONE. */
	short order_index; /* Initial order or NONE. */
};
CHECK_SIZE(s_squad_tree_group_definition, 0x24);
CHECK_OFFSET(s_squad_tree_group_definition, parent, 0x20);
CHECK_OFFSET(s_squad_tree_group_definition, order_index, 0x22);

/* An order selects a firing area by zone and area index. The area's type filters searches. */
struct s_order_area_selection
{
	union
	{
		short type; /* 0 default, 1 search area, 2 preferred area. */
		word unsigned_type;
	};
	byte unknown02[0x2];
	short zone_index; /* Zone in the scenario. */
	short entry_index; /* Area in the zone. */
};
CHECK_SIZE(s_order_area_selection, 0x8);
CHECK_OFFSET(s_order_area_selection, type, 0x0);
CHECK_OFFSET(s_order_area_selection, unsigned_type, 0x0);
CHECK_OFFSET(s_order_area_selection, zone_index, 0x4);
CHECK_OFFSET(s_order_area_selection, entry_index, 0x6);

/* The areas an order selects. An order keeps separate lists for its usual and alternate areas. */
struct s_order_area_selection_list
{
	long count;
	s_order_area_selection *entries;
};
CHECK_SIZE(s_order_area_selection_list, 0x8);
CHECK_OFFSET(s_order_area_selection_list, count, 0x0);
CHECK_OFFSET(s_order_area_selection_list, entries, 0x4);

/* One condition of an order or scene. An inverted trigger counts when false. */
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
	union
	{
		short trigger_index; /* NONE never matches an order trigger, even when inverted.
	                        It still counts toward the total when all triggers must match.
	                        Scenes require a valid trigger index. */
		word unsigned_trigger_index;
	};
	short unknown06;
};
CHECK_SIZE(s_ai_order_trigger_reference, 0x8);
CHECK_OFFSET(s_ai_order_trigger_reference, flags, 0x0);
CHECK_OFFSET(s_ai_order_trigger_reference, trigger_index, 0x4);
CHECK_OFFSET(s_ai_order_trigger_reference, unsigned_trigger_index, 0x4);

/* The dialogue of an order transition or an area switch. Zero asks for no squad line. Any other choice plus the base
   gives the event type of the line (vocalization_request). */
enum
{
	k_no_order_dialogue = 0,
	k_order_dialogue_base = 0x6e
};

/* A change to another order, made when its triggers match. The last matching transition in the order
   supplies the new order, delay and dialogue. */
struct s_ai_order_transition
{
	short next_order_index; /* NONE supplies no new order. */
	short combine_mode; /* Zero requires any trigger, other modes require all. */
	real delay_seconds;
	short dialogue; /* Zero requests no squad line. */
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

/* The triggers that move a squad from the usual areas of its order to the alternate ones. The squad tests
   only the first switch of the order. */
struct s_order_area_switch
{
	short combine_mode; /* Zero requires any trigger, other modes require all. */
	short dialogue; /* Zero requests no squad line. */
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

/* Two of the bits in s_scenario_order::flags. */
enum
{
	k_order_target_player_flag = 0x10,
	k_order_use_squad_areas_flag = 0x20
};

/* A scenario order sets the squad's style, alertness and areas. Its flags can protect it from group
   orders (bit 0), keep the squad awake (bit 1), target a player (bit 4), borrow another squad's
   areas (bit 5), turn on the actors' camouflage (bit 6), make them close in on their target (bit 7) or
   make them avoid vehicles (bit 8). A rider with a queued command script gets no exit request from this flag. */
struct s_scenario_order
{
	byte unknown00[0x20];
	short style_index; /* Scenario style or NONE. */
	byte unknown22[0x2];
	union
	{
		dword flags;
		byte low_flags;
	};
	short minimum_alertness; /* One-based alert state, zero leaves it unchanged. */
	byte unknown2a[0x22];
	short script_index; /* Script to run on taking the order, or NONE. */
	short area_squad_index; /* Linked squad or NONE. */
	real area_reach; /* Extra world units beyond an area radius when choosing target areas. */
	s_order_area_selection_list areas;
	s_order_area_selection_list alternate_areas;
	long switch_count;
	s_order_area_switch *switches;
	long path_link_mask_count;
	long *path_link_masks; /* The first mask restricts path links in place of the order style. */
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
CHECK_OFFSET(s_scenario_order, path_link_mask_count, 0x6c);
CHECK_OFFSET(s_scenario_order, path_link_masks, 0x70);
CHECK_OFFSET(s_scenario_order, transition_count, 0x74);
CHECK_OFFSET(s_scenario_order, transitions, 0x78);

/* Ties a firing area to a group of flight points, which flying units use to reach it. */
struct s_area_flight_link
{
	short group_index;
	short point_index;
};
CHECK_SIZE(s_area_flight_link, 4);

/* A firing area groups consecutive firing positions in a zone, the places from which actors fight. A squad
   can wake when a cluster in the area's mask is active. */
struct s_firing_area
{
	byte unknown00[0x20];
	dword flags; /* Bit zero marks a vehicle area, bit one a perch area. */
	s_path_node_position center;
	real radius; /* World units. */
	short first; /* First index in the zone's positions. */
	short count; /* Number of positions. */
	dword clusters[k_game_cluster_mask_words];
	byte unknown7c[4];
	long link_count;
	s_area_flight_link *links; /* Each link contributes its entire group of flight points. */
};
CHECK_SIZE(s_firing_area, 0x88);
CHECK_OFFSET(s_firing_area, flags, 0x20);
CHECK_OFFSET(s_firing_area, center, 0x24);
CHECK_OFFSET(s_firing_area, radius, 0x34);
CHECK_OFFSET(s_firing_area, first, 0x38);
CHECK_OFFSET(s_firing_area, count, 0x3a);
CHECK_OFFSET(s_firing_area, clusters, 0x3c);
CHECK_OFFSET(s_firing_area, link_count, 0x80);
CHECK_OFFSET(s_firing_area, links, 0x84);

/* A scenario zone owns the firing positions and areas for one structure BSP. */
struct s_scenario_firing_zone
{
	byte unknown00[0x24];
	short structure_index;
	byte unknown26[0x2];
	long count; /* Number of positions. */
	s_firing_position_definition_view *positions;
	long area_count;
	s_firing_area *areas;
};
CHECK_SIZE(s_scenario_firing_zone, 0x38);
CHECK_OFFSET(s_scenario_firing_zone, structure_index, 0x24);
CHECK_OFFSET(s_scenario_firing_zone, count, 0x28);
CHECK_OFFSET(s_scenario_firing_zone, positions, 0x2c);
CHECK_OFFSET(s_scenario_firing_zone, area_count, 0x30);
CHECK_OFFSET(s_scenario_firing_zone, areas, 0x34);

#endif
