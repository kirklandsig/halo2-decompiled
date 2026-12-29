/* Hold position sends an actor to a firing position and keeps it there. A failed ranged attack can
   request hold position just for the move there.
   Standby lets actors in alert states 0 and 1 patrol, take a squad position, hold position or rest.
   Its never trigger always returns NONE. */

#ifndef ACTOR_BEHAVIOR_HOLD_POSITION_H
#define ACTOR_BEHAVIOR_HOLD_POSITION_H

#include "slot_handler.h"

enum
{
	_hold_position_swarm_mode = 1, /* Swarms skip the position search. */
	_hold_position_default_mode = 3, /* Check whether the squad still offers the post or the actor has strayed. */
	/* A position earns a bonus if all its usage flags are in the mask.
	   Combat supplies the alert mask. Otherwise the actor uses it at k_alert_hazard or above
	   and the quiet mask below that. */
	k_hold_position_alert_flags = 2,
	k_hold_position_quiet_flags = 0xff
};

/* Combat can supply the search settings. Otherwise the actor chooses them when it looks for a post. */
struct s_hold_position_state
{
	union
	{
		bool needs_new_position;
		byte needs_new_position_flag;
	};
	bool has_custom_settings;
	short preferred_position_flags;
	short position_mode;
	bool ends_on_arrival;
	byte unknown07;
	s_reference reference; /* Saved claim to try when the search finds no path, or g_firing_position_none. */
	byte unknown0c[sizeof(s_slot) - sizeof(s_slot_header) - 0xc];
};
CHECK_SIZE(s_hold_position_state, 0x34);

/* When a ranged attack finds no firing position before the first arrival, combat prepares
   this slot to request hold position. */
struct s_hold_position_slot
{
	s_slot_header header;
	s_hold_position_state hold;
};
CHECK_SIZE(s_hold_position_slot, sizeof(s_slot));
CHECK_OFFSET(s_hold_position_slot, hold, 0xc);
CHECK_OFFSET(s_hold_position_slot, hold.preferred_position_flags, 0xe);
CHECK_OFFSET(s_hold_position_slot, hold.ends_on_arrival, 0x12);
CHECK_OFFSET(s_hold_position_slot, hold.reference, 0x14);

extern s_slot_action_handler g_actor_behavior_hold_position;
extern s_slot_trigger_handler g_actor_behavior_never_trigger;
extern s_slot_group_handler g_actor_behavior_standby;

#endif
