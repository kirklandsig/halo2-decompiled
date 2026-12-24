/* What the behaviors of actors need beside the actor itself (s_actor_view, slot_handler.h): the object of a
   unit or weapon as they read it, and the functions for the actor's weapon, boost and settings. */

#ifndef AI_ACTOR_H
#define AI_ACTOR_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "path_point_positions.h"
#include "slot_handler.h"

struct s_ai_object
{
	long definition_index;
	byte unknown004[0x19 - 0x4];
	byte attack_restrictions;
	byte unknown01a[0x30 - 0x1a];
	point3f position;
	byte unknown03c[0x88 - 0x3c];
	vector3f velocity;
	byte unknown094[0x134 - 0x94];
	dword unit_flags;
	byte unknown138[0x212 - 0x138];
	char current_weapon;
	byte unknown213[0x218 - 0x213];
	long weapons[4];
	byte unknown228[0x23c - 0x228];
	char selected_grenade_type;
	byte unknown23d[0x34c - 0x23d];
	byte airborne_ticks;
	byte unknown34d[0x350 - 0x34d];
};

struct s_ai_object_header
{
	byte unknown00[8];
	s_ai_object *object;
};

inline s_ai_object *ai_object_get(long object_index)
{
	return ((s_ai_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

/* which behavior types are allowed (g_actor_behavior_allowed_types, globals.h), one bit for each type;
   peeking is type 0x2c and ramming type 0x53 */
struct s_slot_type_bits
{
	dword word0;
	dword : 12;
	dword can_peek : 1;
	dword : 19;
	dword : 19;
	dword can_ram : 1;
	dword : 12;
};

#define SLOT_TYPE_BITS ((s_slot_type_bits *)g_actor_behavior_allowed_types)

/* the actor's functions (actor_unit_management.cpp, actor_state_and_controls.cpp, actors.cpp), the
   character's settings (character_tag_accessors.cpp) and the campaign modifiers
   (multiplayer_score_tracking.cpp) */
long actor_find_active_weapon(long actor_index);
bool actor_can_fire(long actor_index);
void actor_set_boost(long actor_index, bool value);
void actor_set_aggressive_pursuit(long actor_index, bool value);
void *actor_get_character_weapon_settings(long actor_index, long key);
void *actor_get_current_weapon_settings(long actor_index);
void *actor_get_current_grenade_settings(long actor_index);
real game_get_campaign_modifier(short row);

#endif