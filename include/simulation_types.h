/* Entities and events have separate lists of type numbers. Each number selects a definition
   and the network priorities for sending it. */

#ifndef SIMULATION_TYPES_H
#define SIMULATION_TYPES_H

/* The two tables in simulation_definitions_register assign these indices to the
   definitions of replicated entities and the events sent between machines. */
enum e_simulation_entity_type
{
	_simulation_entity_slayer_globals = 0,
	_simulation_entity_ctf_globals = 1,
	_simulation_entity_oddball_globals = 2,
	_simulation_entity_king_globals = 3,
	_simulation_entity_territories_globals = 4,
	_simulation_entity_juggernaut_globals = 5,
	_simulation_entity_game_engine_player = 6,
	_simulation_entity_statborg = 7,  /* Scores and statistics for players and teams. */
	_simulation_entity_breakable_surface_group = 8,
	_simulation_entity_unit = 9,  /* A biped. */
	_simulation_entity_item = 10,  /* Equipment or garbage. */
	_simulation_entity_generic = 11,  /* A crate or scenery with damage regions or joints. */
	_simulation_entity_vehicle = 12,
	_simulation_entity_projectile = 13,
	_simulation_entity_weapon = 14,
	_simulation_entity_turret = 15,
	_simulation_entity_device = 16,
	number_of_simulation_entity_types
};

enum e_simulation_event
{
	_simulation_event_damage_aftermath,  /* The host reports a hit on a unit or crate and its effects. */
	_simulation_event_section_damage,  /* A damage stage of a model region is destroyed or its delay effect starts. */
	_simulation_event_surface_damage,  /* A breakable surface breaks. */
	_simulation_event_projectile_attached,  /* A projectile sticks to an object or the world. */
	_simulation_event_projectile_effect,  /* The host sends detonation effects. */
	_simulation_event_projectile_impact,  /* A projectile hits the world. */
	_simulation_event_projectile_object_impact,  /* A projectile hits an object. */
	_simulation_event_game_engine,  /* The host sends a game rules event. */
	_simulation_event_vehicle_board,  /* A unit starts boarding from one seat to dislodge the occupant of another. */
	_simulation_event_pickup,  /* The host tells a player about an item pickup or a blocked teleporter exit. */
	_simulation_event_weapon_effect,  /* The Assault bomb detonates or returns. */
	_simulation_event_vehicle_exit,  /* A client requests an exit or the host reports one. */
	_simulation_event_weapon_fire,
	_simulation_event_weapon_reload,
	_simulation_event_grenade_start,
	_simulation_event_melee_start,  /* Starts a strike or lunge. Hit damage travels separately. */
	_simulation_event_weapon_pickup,  /* A client asks to pick up a weapon. */
	_simulation_event_weapon_put_away,  /* A client asks to put away a weapon. */
	_simulation_event_weapon_drop,  /* A client asks to drop a weapon. */
	_simulation_event_vehicle_flip,  /* A client asks to turn a vehicle over. */
	_simulation_event_vehicle_trick,  /* The driver performs a roll or loop. */
	_simulation_event_device_touch,  /* A client asks to use a device. */
	_simulation_event_grenade_release,  /* A client reports the throw origin and direction. */
	_simulation_event_melee_damage,  /* A client reports a melee hit. */
	_simulation_event_vehicle_entry,  /* A client asks to enter a vehicle seat. */
	_simulation_event_player_boot,  /* A player asks the host to remove a betrayer. */
	number_of_simulation_events,
};

#endif
