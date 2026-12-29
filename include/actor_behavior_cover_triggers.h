/* The cover group and the triggers that send an actor into cover. A separate trigger prompts a melee
   attack on a target in range. After losing a target the actor can search its last known area. */

#ifndef ACTOR_BEHAVIOR_COVER_TRIGGERS_H
#define ACTOR_BEHAVIOR_COVER_TRIGGERS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum { k_cover_no_timer = 0x7fff };

/* Character tag thresholds for taking cover. Pressure is the actor's smoothed threat level. */
struct s_character_cover_thresholds
{
	byte unknown00[4];
	/* The actor draws its time in cover between these limits. A negative result means indefinite cover. */
	real minimum_seconds;
	real maximum_seconds;
	real health_limit; /* Both body and shield vitality must be at or below their limits. */
	real shield_limit;
	real cooldown_time; /* Seconds to wait after a successful pressure check or the end of taking cover. */
	real exit_shield_threshold; /* Shield needed to leave when the timer expires. */
	real minimum_pressure;
	real upper_pressure_limit;
	real low_pressure_chance; /* Chance per second at minimum pressure. */
	real high_pressure_chance; /* Chance per second at or above the upper limit. */
	real proximity_distance;
	real minimum_visible_distance; /* A visible target any closer rules out the pressure trigger. */
	real melee_range;
	real unreachable_pressure_limit; /* Minimum pressure for taking cover from an unreachable target. */
	real enemy_strength_advantage; /* A nonpositive value disables the outmatched trigger. */
};

CHECK_SIZE(s_character_cover_thresholds, 0x40);
CHECK_OFFSET(s_character_cover_thresholds, minimum_seconds, 4);
CHECK_OFFSET(s_character_cover_thresholds, maximum_seconds, 8);
CHECK_OFFSET(s_character_cover_thresholds, exit_shield_threshold, 0x18);
CHECK_OFFSET(s_character_cover_thresholds, proximity_distance, 0x2c);
CHECK_OFFSET(s_character_cover_thresholds, enemy_strength_advantage, 0x3c);

struct s_slot_action_handler;
struct s_slot_trigger_handler;
struct s_slot_group_handler;

extern s_slot_action_handler g_actor_behavior_search_area;
extern s_slot_trigger_handler g_actor_behavior_cover_outmatched;
extern s_slot_trigger_handler g_actor_behavior_cover_unreachable;
extern s_slot_trigger_handler g_actor_behavior_cover_melee;
extern s_slot_trigger_handler g_actor_behavior_cover_proximity;
extern s_slot_trigger_handler g_actor_behavior_cover_vehicle;
extern s_slot_trigger_handler g_actor_behavior_cover_pressure;
extern s_slot_trigger_handler g_actor_behavior_cover_passenger;
extern s_slot_trigger_handler g_actor_behavior_cover_rear;
extern s_slot_group_handler g_actor_behavior_cover_group;

/* Returns zero when ready to regroup, otherwise the stored cover or peek ticks, or k_cover_no_timer if
   the group or an initialized timer is missing. The count can go negative. Indefinite cover leaves the
   stored count unchanged but still marks the timer initialized. */
short __fastcall actor_cover_get_remaining_ticks(long actor_index);

/* Returns zero priority for behaviors that need a separate trigger to start. */
short __stdcall actor_behavior_priority_zero(long actor_index);

#endif
