/* The life of an actor: its creation from a placement, the strength and weapons of its unit, its update
   every tick and its removal. */

#ifndef ACTOR_LIFECYCLE_H
#define ACTOR_LIFECYCLE_H

#include "base_definitions.h"

struct s_actor_moving;
struct s_actor_point_request;
union point3f;
union vector3f;
struct s_squad_starting_location;

#include "vector_magnitudes.h"
#include "layout_checks.h"

/* Constructed placements use the same offsets as squad starting locations. */
struct s_actor_spawn_placement
{
	s_actor_spawn_placement();
	volatile long location_name;
	point3f position;
	short output_index;
	byte unknown12[2];
	union
	{
		struct { real yaw, pitch; };
		vector2f facing_angles;
	};
	long spawn_flags;
	short character_type_index;
	short main_armament_index;
	short backup_armament_index;
	byte unknown26[2];
	short vehicle_type_index;
	short vehicle_seat_mode;
	short grenade_type;
	short creature_count;
	long unit_variant;
	long vehicle_variant;
	real initial_move_distance;
	short placement_index;
	short initial_action;
	byte command_script_name;
	byte unknown41[0x60 - 0x41];
	short command_script_index;
};
CHECK_SIZE(s_actor_spawn_placement, 0x64);
CHECK_OFFSET(s_actor_spawn_placement, yaw, 0x14);
CHECK_OFFSET(s_actor_spawn_placement, creature_count, 0x2e);

/* Returns the next actor within the radius and records its index and squared distance, or returns NULL
   when there is none left. The search skips clumps at least 6 units beyond the radius. */
s_actor_moving *__fastcall actor_find_next_nearby(s_actor_point_request *request);

/* The search filters clumps by hostility toward the team in mode, as described in s_actor_point_request. */
void __fastcall actor_radius_iterator_initialize(
	s_actor_point_request *request, short mode, const point3f *point, short type, real radius);

void __fastcall actor_record_impulse(long actor_index, const vector3f *direction, real magnitude);

/* Writes a unit vector along the current movement or, for an actor that stands still, toward the
   destination of its path. Returns false for a swarm, without either of the two, or when the vector has
   no length. */
bool __fastcall actor_get_movement_direction(long actor_index, void *unknown);

bool __fastcall actor_get_firing_direction(long actor_index, vector3f *direction);

/* Returns the vertical speed for the jump height class of the character. Class 7 has no limit and gives
   100000, and class 0 gives 0. */
real __fastcall actor_get_jump_speed(long actor_index);

/* Caches the unit's motion, body marker zone test, vehicle role, flight and airborne states, vitality,
   combat strength and directions for facing, aiming and looking. A swarm takes its motion from its
   creatures. */
void __fastcall actor_refresh_movement_state(long actor_index);

/* The actor tracks damage by attacker, counting one fifth of player damage and all other damage. */
void __stdcall actor_on_damage(long actor_index, word type, long object_index, real amount, long direction);

/* Has the actor comment on a weapon trade with a player: line 0xbc when the new weapon has the higher
   value in its definition, 0xbd when the old one has, 0xbe when they are equal. No weapon counts as 0. */
void __fastcall actor_on_weapon_trade(long actor_index, long old_weapon, long player_index, long new_weapon);

/* Returns the actor index for a new unit or swarm, or NONE. */
long __stdcall actor_create_from_placement(
	long character_index, long squad_index, s_squad_starting_location const *placement, bool substitute);

/* Sets vitality and equips the unit. */
void __fastcall actor_initialize_unit_loadout(
	long primary_tag, long character_index, long unit_index, long secondary_tag, short grenade_type);

/* Restarts periodic scheduling and flags up to five active actors at offset 0x48 in rotation. */
void __fastcall actor_update_all();

/* Spawns an actor at the given point in the dead unit's squad and activates it immediately if unsquadded. */
long __fastcall actor_spawn_on_unit_death(
	point3f const *point, long unit_index, long character_index, short creature_count);

/* Adds an attached projectile to the props known to the actor if its configured radius is positive. */
void __stdcall actor_on_projectile_attached(long object_index, long actor_index);

/* Adjusts weapon and grenade drops before unlinking the actor and counts a casualty in its clump. */
void __fastcall actor_remove_and_adjust_drops(long actor_index);

#endif
