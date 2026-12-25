/* Network games keep units, players and groups of breakable surfaces in sync through entity updates and
   events for unit actions, vehicles and damage. */

#ifndef SIMULATION_UNIT_EVENTS_H
#define SIMULATION_UNIT_EVENTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum { _unit_pickup_ammunition = 1 };

/* Type 0 is a weapon, 1 ammunition, 2 a grenade, 3 equipment that acts at once and 4 a blocked
   teleporter. Only an ammunition pickup carries the round count. */
struct s_unit_pickup_event_data
{
	short type;
	byte unknown02[2];
	long item_definition_index;
	union { byte extra[2]; short rounds; };
};
CHECK_SIZE(s_unit_pickup_event_data, 0xc);
CHECK_OFFSET(s_unit_pickup_event_data, type, 0);
CHECK_OFFSET(s_unit_pickup_event_data, item_definition_index, 4);
CHECK_OFFSET(s_unit_pickup_event_data, rounds, 8);

/* Without a breakable surface all three surface indices are NONE. The low six bits of the last
   byte give the damage kind and the high two bits give the modifier. */
struct s_unit_melee_damage_event_data
{
	long damage_definition_index;
	long breakable_index;
	long instance_index;
	long collision_surface_index;
	union { byte location[2]; short material_index; };
	byte unknown12[2];
	real scale;
	byte kind_and_modifier;
	byte unknown19[3];
};
CHECK_SIZE(s_unit_melee_damage_event_data, 0x1c);
CHECK_OFFSET(s_unit_melee_damage_event_data, damage_definition_index, 0);
CHECK_OFFSET(s_unit_melee_damage_event_data, breakable_index, 4);
CHECK_OFFSET(s_unit_melee_damage_event_data, instance_index, 8);
CHECK_OFFSET(s_unit_melee_damage_event_data, collision_surface_index, 0xc);
CHECK_OFFSET(s_unit_melee_damage_event_data, material_index, 0x10);
CHECK_OFFSET(s_unit_melee_damage_event_data, scale, 0x14);
CHECK_OFFSET(s_unit_melee_damage_event_data, kind_and_modifier, 0x18);

/* The instance is NONE for a surface of the structure itself. */
struct s_surface_damage_event_data
{
	long instance_index;
	long intact_bit_index;
	long collision_surface_index;
	union
	{
		byte payload[8];
		struct
		{
			long leaf_index;
			long cluster_and_bsp;
		};
	};
	bool no_direction;
	byte unknown15[3];
	vector3f direction;
	vector3f position;
	long damage_definition_index;
};
CHECK_SIZE(s_surface_damage_event_data, 0x34);
CHECK_OFFSET(s_surface_damage_event_data, instance_index, 0);
CHECK_OFFSET(s_surface_damage_event_data, intact_bit_index, 4);
CHECK_OFFSET(s_surface_damage_event_data, collision_surface_index, 8);
CHECK_OFFSET(s_surface_damage_event_data, leaf_index, 0xc);
CHECK_OFFSET(s_surface_damage_event_data, cluster_and_bsp, 0x10);
CHECK_OFFSET(s_surface_damage_event_data, no_direction, 0x14);
CHECK_OFFSET(s_surface_damage_event_data, direction, 0x18);
CHECK_OFFSET(s_surface_damage_event_data, position, 0x24);
CHECK_OFFSET(s_surface_damage_event_data, damage_definition_index, 0x30);

class c_breakable_surface_group_entity_definition;
class c_breakable_surface_damage_event_definition;
class c_damage_section_response_event_definition;
class c_game_engine_player_entity_definition;
class c_vehicle_flip_event_definition;
class c_unit_exit_vehicle_event_definition;
class c_unit_melee_damage_event_definition;
class c_vehicle_trick_event_definition;
class c_damage_aftermath_event_definition;
class c_unit_type;
class c_unit_enter_vehicle_event_definition;
class c_unit_board_vehicle_event_definition;
class c_unit_grenade_initiate_event_definition;
class c_unit_grenade_release_event_definition;
class c_unit_melee_initiate_event_definition;
class c_unit_pickup_event_definition;

extern c_breakable_surface_group_entity_definition g_simulation_entity_breakable_surface_group;
extern c_breakable_surface_damage_event_definition g_simulation_event_breakable_surface_damage;
extern c_damage_section_response_event_definition g_simulation_event_damage_section_response;
extern c_game_engine_player_entity_definition g_simulation_entity_game_engine_player;
extern c_vehicle_flip_event_definition g_simulation_event_vehicle_flip;
extern c_unit_exit_vehicle_event_definition g_simulation_event_unit_exit_vehicle;
extern c_unit_melee_damage_event_definition g_simulation_event_unit_melee_damage;
extern c_vehicle_trick_event_definition g_simulation_event_vehicle_trick;
extern c_damage_aftermath_event_definition g_simulation_event_damage_aftermath;
extern c_unit_type g_simulation_entity_unit;
extern c_unit_enter_vehicle_event_definition g_simulation_event_unit_enter_vehicle;
extern c_unit_board_vehicle_event_definition g_simulation_event_unit_board_vehicle;
extern c_unit_grenade_initiate_event_definition g_simulation_event_unit_grenade_initiate;
extern c_unit_grenade_release_event_definition g_simulation_event_unit_grenade_release;
extern c_unit_melee_initiate_event_definition g_simulation_event_unit_melee_initiate;
extern c_unit_pickup_event_definition g_simulation_event_unit_pickup;

#endif
