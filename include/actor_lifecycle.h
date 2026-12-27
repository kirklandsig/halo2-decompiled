/* Create actors, update them each tick and remove them on death.
   Actors start at squad placements or take over existing units.
   Nearby actors on the same team form a clump and share sightings.
   Search for nearby actors and handle damage, impulses, weapon trades and attached projectiles.
   A death can leave equipment or spawn another actor. */

#ifndef ACTOR_LIFECYCLE_H
#define ACTOR_LIFECYCLE_H

#include "base_definitions.h"
#include "vector_magnitudes.h"
#include "layout_checks.h"

enum e_actor_radius_filter
{
	_actor_radius_nonhostile = 0,
	_actor_radius_hostile,
	_actor_radius_all
};

struct s_actor_moving;
struct s_actor_point_request;
union point3f;
union vector3f;
struct s_squad_starting_location;

/* Temporary spawns use the layout of s_squad_starting_location with a constructor and 32-bit flags.
   The constructor clears the first byte of the script name and sets unused indices to NONE. */
struct s_actor_spawn_placement
{
	s_actor_spawn_placement();
	volatile long location_name;
	point3f position;
	short binding_index; /* Identifies the object node for this position, or NONE for world coordinates. */
	byte unknown12[2];
	union
	{
		struct
		{
			real yaw;
			real pitch;
		};
		vector2f facing; /* Yaw and pitch in radians. */
	};
	long flags;
	short character_type_index;
	short primary_weapon_index; /* Weapon palette indices of NONE defer to the squad. */
	short secondary_weapon_index;
	byte unknown26[2];
	short vehicle_type_index;
	short vehicle_seat_mode;
	short grenade_type; /* Choices start at one. Zero inherits the squad's choice. The constructor sets NONE. */
	short creature_count;
	long variant;
	long vehicle_variant;
	real movement_distance; /* Positive for an initial move straight ahead, in world units. */
	short placement_index; /* Placed vehicle the actor comes out of, or NONE. */
	short movement_mode; /* Starting movement mode. 1 requests climbing, 2 immediate flight. */
	byte command_script_name[32];
	short command_script_index;
};
CHECK_SIZE(s_actor_spawn_placement, 0x64);
CHECK_OFFSET(s_actor_spawn_placement, yaw, 0x14);
CHECK_OFFSET(s_actor_spawn_placement, creature_count, 0x2e);
CHECK_OFFSET(s_actor_spawn_placement, movement_mode, 0x3e);
CHECK_OFFSET(s_actor_spawn_placement, command_script_name, 0x40);
CHECK_OFFSET(s_actor_spawn_placement, command_script_index, 0x60);

/* Returns the next actor within the radius and records its index and squared distance, or returns NULL
   when there is none left. The search skips clumps (groups of actors) whose centers lie at least
   6 units beyond the radius. */
s_actor_moving *__fastcall actor_find_next_nearby(s_actor_point_request *request);

/* Set up a search for actors within radius world units of point.
   The filter tests each clump's hostility toward team.
   Call actor_find_next_nearby to get each result. */
void __fastcall actor_radius_iterator_initialize(
	s_actor_point_request *request, short team, const point3f *point, short filter, real radius);

/* Record the strength and direction of an impulse above the character's threshold.
   Pass a valid direction pointer. The actor stores a unit vector and uses world forward
   if the supplied direction is shorter than 0.0001. */
void __fastcall actor_record_impulse(long actor_index, const vector3f *direction, real magnitude);

/* Return true if the actor supplies a direction of length at least 0.0001 and write it to direction_out
   as a normalized vector3f. Use the steering direction while moving or the direction to the path
   destination at rest. Return false for a swarm, a stationary actor without a valid path or a
   direction shorter than 0.0001. */
bool __fastcall actor_get_movement_direction(long actor_index, void *direction_out);

/* Copy the actor's combat direction to direction and return true if the copied vector is nonzero.
   If the actor lacks a firing target, is not running combat behavior or does not track its
   current target above the perceived threat level, leave direction unchanged and return false. */
bool __fastcall actor_get_firing_direction(long actor_index, vector3f *direction);

/* Returns the vertical speed for the character's jump height class, in world units per second.
   Class 7 gives 100000 for unlimited height. Class 0 gives zero. */
real __fastcall actor_get_jump_speed(long actor_index);

/* Cache the unit's motion, vehicle role, flight and airborne states, vitality, combat strength
   and directions for facing, aiming and looking. Record whether its body marker is submerged.
   A swarm takes its motion from its creatures. */
void __fastcall actor_refresh_movement_state(long actor_index);

/* Handle damage to the actor, request spoken reactions and check whether to flee from attached projectiles.
   If the attacker's prop exists, update this record of what the AI knows about the attacker.
   Its tracking record counts one fifth of damage from players and all damage from others.
   The direction is a vector address or zero. */
void __stdcall actor_on_damage(
	long actor_index, word damage_type, long attacker_index, real amount, long damage_direction_address);

/* Request a spoken reaction to a weapon trade with a player.
   Compare the combat strengths of the old and new weapons. An empty hand counts as zero. */
void __fastcall actor_on_weapon_trade(long actor_index, long old_weapon, long player_index, long new_weapon);

/* Return the actor index or NONE. With substitute set, the squad may choose a replacement
   character. Discard the new unit or swarm if its controller could not be created. */
long __stdcall actor_create_from_placement(
	long character_index, long squad_index, s_squad_starting_location const *placement, bool substitute);

/* Set vitality and equip the unit. A primary tag other than NONE replaces the inventory.
   Try the secondary in the other hand when allowed. Grenade types here start at zero. */
void __fastcall actor_initialize_unit_loadout(
	long primary_tag, long character_index, long unit_index, long secondary_tag, short grenade_type);

/* Rotates sight checks among active actors, removes pending deletions and runs behaviors. */
void __fastcall actor_update_all();

/* Return the new actor index or NONE. Inherit the dead unit's squad.
   If the new actor has no squad, try to activate it immediately.
   A nonpositive creature_count requests three creatures. */
long __fastcall actor_spawn_on_unit_death(
	point3f const *point, long unit_index, long character_index, short creature_count);

/* Try to add the attached projectile to the actor's known objects if its hazard radius is positive. */
void __stdcall actor_on_projectile_attached(long object_index, long actor_index);

/* Adjusts weapon and grenade drops before unlinking the actor and counts a casualty in its clump. */
void __fastcall actor_remove_and_adjust_drops(long actor_index);

#endif
