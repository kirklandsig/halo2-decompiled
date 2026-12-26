/* The search of the area where a target was lost (behavior 0x26), the cover group (0x2a) with its
   children, and the triggers that send an actor into cover or into a melee attack. */

#ifndef ACTOR_BEHAVIOR_COVER_TRIGGERS_H
#define ACTOR_BEHAVIOR_COVER_TRIGGERS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum { k_cover_no_timer = 0x7fff };

/* The cover settings of the actor's character, as actor_get_character_cover_settings returns them. */
struct s_character_cover_thresholds
{
	byte unknown00[0xc];
	real health_limit;
	real shield_limit;
	real cooldown_time;
	byte unknown18[4];
	real minimum_pressure;
	real upper_pressure_limit;
	real low_pressure_chance;
	real high_pressure_chance;
	real proximity_distance;
	real minimum_visible_distance;
	real melee_range;
	real unreachable_pressure_limit;
	real enemy_strength_advantage;
};

CHECK_OFFSET(s_character_cover_thresholds, proximity_distance, 0x2c);
CHECK_OFFSET(s_character_cover_thresholds, enemy_strength_advantage, 0x3c);

struct s_slot_handler_2;
struct s_slot_handler_0;
struct s_slot_handler_1;

/* Returns the ticks left in cover or in a peek, zero when the cover group is ready to regroup, or 32767
   when no timer runs. */
short __fastcall actor_cover_get_remaining_ticks(long actor_index);

/* Returns zero priority for behaviors that need a separate trigger to start. */
short __stdcall actor_behavior_priority_zero(long actor_index);

extern s_slot_handler_2 g_actor_behavior_search_area;
extern s_slot_handler_0 g_actor_behavior_cover_outmatched;
extern s_slot_handler_0 g_actor_behavior_cover_unreachable;
extern s_slot_handler_0 g_actor_behavior_cover_melee;
extern s_slot_handler_0 g_actor_behavior_cover_proximity;
extern s_slot_handler_0 g_actor_behavior_cover_vehicle;
extern s_slot_handler_0 g_actor_behavior_cover_pressure;
extern s_slot_handler_0 g_actor_behavior_cover_passenger;
extern s_slot_handler_0 g_actor_behavior_cover_rear;
extern s_slot_handler_1 g_actor_behavior_cover_group;

#endif
