/* Creates actors, updates them each tick and removes them on death or cleanup.
   An actor is an AI character. It controls a unit or leads a swarm of creatures. Actors can start at squad or
   temporary placements, or take over existing units. actor_update_all runs the tick.
   Nearby teammates form a clump and share sightings. The radius search visits these groups.
   Actors react to damage, impulses, weapon trades and attached projectiles.
   Removing an actor can leave equipment. A death can also spawn another actor. */

#ifndef ACTOR_LIFECYCLE_H
#define ACTOR_LIFECYCLE_H

#include "base_definitions.h"
#include "vector_magnitudes.h"
#include "layout_checks.h"
#include "hs_scheduler.h"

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

/* A temporary placement, which the game builds while it runs, for example to spawn an actor when a unit dies.
   It uses the layout of s_squad_starting_location with a constructor and 32-bit flags.
   See that record in scenario_squads.h for the flag bits and the seat modes.
   The constructor clears the first byte of the script name and sets unused indices to NONE. */
struct s_actor_spawn_placement
{
	s_actor_spawn_placement();
	volatile long location_name; /* Location name used by scripts. Volatile preserves both constructor stores. */
	point3f position;
	short binding_index; /* Identifies the object node for this position, or NONE for world coordinates. */
	byte position_padding[2];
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
	short grenade_type; /* One-based. Zero inherits from the squad. The default NONE passes -2 to loadout. */
	short creature_count; /* Creature spawn attempts. The death and squad paths have different defaults. */
	long variant;
	long vehicle_variant;
	real movement_distance; /* Positive for an initial move straight ahead, in world units. */
	short placement_index; /* Placed vehicle the actor comes out of, or NONE. */
	short movement_mode; /* Starting movement mode. 1 requests climbing, 2 immediate flight. */
	byte command_script_name[k_hs_name_capacity];
	short command_script_index;
};
CHECK_SIZE(s_actor_spawn_placement, 0x64);
CHECK_OFFSET(s_actor_spawn_placement, yaw, 0x14);
CHECK_OFFSET(s_actor_spawn_placement, creature_count, 0x2e);
CHECK_OFFSET(s_actor_spawn_placement, movement_mode, 0x3e);
CHECK_OFFSET(s_actor_spawn_placement, command_script_name, 0x40);
CHECK_OFFSET(s_actor_spawn_placement, command_script_index, 0x60);

/* Returns the next actor strictly inside the radius and records its index and squared distance.
   At the end it returns NULL without changing either result. The search skips clumps whose
   centers lie at least 6 units beyond the radius.
   s_actor_moving is another layout of the actor record s_actor_view, so a caller can cast the result. */
s_actor_moving *__fastcall actor_find_next_nearby(s_actor_point_request *request);

/* Set up a search within radius world units of point.
   Filter clumps by hostility toward team or use _actor_radius_all.
   Call actor_find_next_nearby for each result. */
void __fastcall actor_radius_iterator_initialize(
	s_actor_point_request *request, short team, const point3f *point, short filter, real radius);

/* Record the strength and direction of an impulse above the character's threshold.
   Pass a valid direction pointer. The actor stores a unit vector and uses world forward
   if the supplied direction is shorter than 0.0001. */
void __fastcall actor_record_impulse(long actor_index, const vector3f *direction, real magnitude);

/* Return true and write a unit vector3f for steering while moving or toward the path destination at rest.
   Pass room for a vector3f. A direction shorter than 0.0001 is written unchanged and returns false.
   A swarm or a stationary actor without a valid path returns false without writing. */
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
   For a swarm, recompute its center and sample the motion of its first creature. */
void __fastcall actor_refresh_movement_state(long actor_index);

/* Records damage and the victim's knowledge of the attacker. The victim tries to obtain its own
   reference to the clump's record of the attacker (a prop). If tracked, player-controlled attackers
   count for one fifth of their damage and others for the full amount.
   Positive damage allows a callout on the first hit or more than a second after the last chance.
   Each chance resets the timer even without a unit to speak. Only damage type 11 checks whether
   to flee from attached projectiles, even at zero damage. The direction is a vector address or zero. */
void __stdcall actor_on_damage(
	long actor_index, word damage_type, long attacker_index, real amount, long damage_direction_address);

/* Requests a spoken reaction to a weapon trade with a player if the actor has a unit.
   Compare weapon strengths. An empty hand counts as zero. */
void __fastcall actor_on_weapon_trade(long actor_index, long old_weapon, long player_index, long new_weapon);

/* Creates an actor and its unit or swarm at the placement. Returns the actor index or NONE.
   With substitute set, the squad may replace the character.
   Discard the new unit or swarm if actor creation fails. */
long __stdcall actor_create_from_placement(
	long character_index, long squad_index, s_squad_starting_location const *placement, bool substitute);

/* Equips the unit and applies the character's vitality limits if either is positive.
   A primary tag other than NONE clears weapons before creation, leaving grenades alone.
   The secondary can enter the regular inventory if the other hand is disallowed or fails,
   regardless of the primary's success. Grenade types start at zero. NONE skips grenades. */
void __fastcall actor_initialize_unit_loadout(
	long primary_tag, long character_index, long unit_index, long secondary_tag, short grenade_type);

/* Updates awake actors for one tick. After rotating permission for sight checks, one pass
   handles pending deletions and samples movement. A second runs behaviors for awake actors
   above inactive activity mode that passed the update check. */
void __fastcall actor_update_all();

/* Spawns an actor on death using point as the origin. Returns the new actor index or NONE.
   The dead unit's current actor supplies the squad if present. A squadless actor gets an
   immediate activation attempt. Swarm creatures launch from offsets around point.
   A nonpositive creature_count gives the swarm three spawn attempts. */
long __fastcall actor_spawn_on_unit_death(
	point3f const *point, long unit_index, long character_index, short creature_count);

/* Try to add the attached projectile to the actor's known objects if its hazard radius is positive. */
void __stdcall actor_on_projectile_attached(long object_index, long actor_index);

/* Removes the actor and frees its record, but keeps its unit or swarm. Before unlinking, it adjusts
   weapon and grenade drops if the actor has a unit and counts a casualty if the actor belongs to a clump.
   A caller that also deletes the unit or swarm must save unit_index and swarm_index before the call. */
void __fastcall actor_remove_and_adjust_drops(long actor_index);

#endif
