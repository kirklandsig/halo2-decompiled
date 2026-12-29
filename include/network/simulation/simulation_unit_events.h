/* The events that network games send about unit actions, vehicles, damage and pickups. Each record below is one
   event as the sender fills it and the receiver decodes it. The pickup event also tells a player that a teleporter
   is blocked.
   The definitions declared at the end tell the simulation how to send and apply the events (event_definitions.h).
   With them stand those of three entities, whose state updates keep in sync: units, multiplayer players and groups
   of breakable surfaces (unit_player_and_surface_entities.h). simulation_unit_events.cpp defines them all. */

#ifndef SIMULATION_UNIT_EVENTS_H
#define SIMULATION_UNIT_EVENTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "object_queries.h"

/* The sender clamps damage to the ranges the event stream can represent. */
#define k_damage_scale_limit 2.0f
#define k_body_damage_limit 9.0f
#define k_shield_damage_limit 3.0f

enum e_unit_pickup_type
{
	_unit_takes_weapon = 0,
	_unit_takes_ammunition,
	_unit_takes_grenade,
	_unit_takes_powerup,
	_unit_meets_blocked_teleporter
};

enum e_damage_section_response_kind
{
	_damage_section_destroy = 0, /* the stage is destroyed */
	_damage_section_delay_effect = 1 /* the warning effect starts that plays during the delay before destruction */
};

/* A grenade release includes the grenade type, position and direction of travel but omits speed. */
struct s_unit_grenade_release_event_data
{
	short type;
	point3f position;
	vector3f direction;
};
CHECK_SIZE(s_unit_grenade_release_event_data, 0x1c);

/* The start of a melee attack or of a grenade throw. Both events use this record.
   For a melee attack, type is 1 for a normal strike or 2 for a lunge.
   For a grenade throw, type selects grenade definition 0 or 1 in the globals tag. */
struct s_unit_action_event_data
{
	short type;
};

/* The host reports that a stage of an object's damage region is destroyed or that its warning effect starts. The names
   of the event and of its kinds call the region a section. */
struct s_damage_section_response_event_data
{
	long region_index; /* damage region of the object, see s_object_region_state in damage.h */
	long stage_index;
	long kind; /* e_damage_section_response_kind */
};
CHECK_SIZE(s_damage_section_response_event_data, 0xc);

/* The host tells the other machines how a damaged object reacts. The attacker is a player slot or NONE.
   The flags are those of the damage report (k_damage_report_body_depleted and the rest in damage_report.h), of which
   only bits 1 through 7 and bit 9 travel with the event. The stream also omits unused_zero. */
struct s_damage_aftermath_event_data
{
	long damage_definition_index;
	// The sender leaves this zero. No damage calculation reads it.
	long unused_zero; /* cleared on receipt */
	short attacker_slot_index;
	union
	{
		bool has_direction;
		byte has_direction_byte;
	};
	byte unknown0b;
	vector3f direction;
	real damage_scale; /* both scales run from 0 to k_damage_scale_limit */
	real player_effect_scale;
	union
	{
		dword flags;
		struct
		{
			dword was_body_depleted : 1; /* not sent */
			dword was_shield_depleted : 1;
			dword is_area_damage : 1;
			dword has_base_damage : 1;
			dword is_nonhostile : 1; /* the unit's team is not hostile to the attacker's team */
			dword suppresses_reactions : 1;
			dword is_instant_kill : 1;
			dword hit_lethal_region : 1;
			dword is_direct_target : 1; /* not sent */
			dword is_outside_blast : 1;
		};
	};
	real shield_damage; /* Fraction of full shields, 0 to k_shield_damage_limit. */
	real body_damage; /* Fraction of full body vitality, 0 to k_body_damage_limit. */
	short reaction_animation_index; /* Hit animation variant. NONE selects variant zero on playback. */
	short hit_node_index; /* NONE for no node */
	union
	{
		long reaction_type; /* _unit_reaction_none to _unit_death_over_threshold in damage_report.h */
		dword reaction_type_bits;
	};
	byte damage_kind_and_modifier; /* packed like kind_and_modifier in s_unit_melee_damage_event_data below */
};
CHECK_SIZE(s_damage_aftermath_event_data, 0x38);
CHECK_OFFSET(s_damage_aftermath_event_data, flags, 0x20);
CHECK_OFFSET(s_damage_aftermath_event_data, damage_kind_and_modifier, 0x34);

/* The host reports an e_unit_pickup_type to the controlling player. Only ammunition carries a count. */
struct s_unit_pickup_event_data
{
	short type;
	byte unknown02[2];
	long item_definition_index; /* NONE for a blocked teleporter */
	union
	{
		byte rounds_bytes[sizeof(short)];
		short rounds;
	};
};
CHECK_SIZE(s_unit_pickup_event_data, 0xc);
CHECK_OFFSET(s_unit_pickup_event_data, type, 0);
CHECK_OFFSET(s_unit_pickup_event_data, item_definition_index, 4);
CHECK_OFFSET(s_unit_pickup_event_data, rounds, 8);

/* A client reports a melee hit to the host. Without a breakable surface all three surface indices
   are NONE. In both surface records below, instance_index selects a placed copy of level geometry
   or is NONE for the structure itself. collision_surface_index identifies the surface in that geometry.
   breakable_index selects its bit in the mask of intact surfaces.
   The damage scale runs from 0 to 1. The low six bits of kind_and_modifier give the damage kind
   (k_damage_reporting_mask in damage.h). The high two bits are clear for an ordinary melee report. In a damage
   report they can mark a hit on a lethal region, a hit from behind or by an attached projectile, or a collision
   if both bits are set. */
struct s_unit_melee_damage_event_data
{
	long damage_definition_index;
	long breakable_index;
	long instance_index;
	long collision_surface_index;
	union
	{
		byte material_index_bytes[sizeof(short)];
		short material_index;
	};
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

/* The host reports damage to a breakable surface. The instance is NONE for a surface of the structure itself. */
struct s_surface_damage_event_data
{
	long instance_index;
	long breakable_index;
	long collision_surface_index;
	union
	{
		byte location_bytes[sizeof(s_location)];
		struct
		{
			long leaf_index;
			long cluster_and_bsp;
		};
	};
	bool no_direction; /* The sender omits zero and straight up. The receiver uses straight up for both. */
	byte unknown15[3];
	vector3f direction;
	vector3f origin; /* Origin of the damage, which can differ from the impact point. */
	long damage_definition_index;
};
CHECK_SIZE(s_surface_damage_event_data, 0x34);
CHECK_OFFSET(s_surface_damage_event_data, instance_index, 0);
CHECK_OFFSET(s_surface_damage_event_data, breakable_index, 4);
CHECK_OFFSET(s_surface_damage_event_data, collision_surface_index, 8);
CHECK_OFFSET(s_surface_damage_event_data, leaf_index, 0xc);
CHECK_OFFSET(s_surface_damage_event_data, cluster_and_bsp, 0x10);
CHECK_OFFSET(s_surface_damage_event_data, no_direction, 0x14);
CHECK_OFFSET(s_surface_damage_event_data, direction, 0x18);
CHECK_OFFSET(s_surface_damage_event_data, origin, 0x24);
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
