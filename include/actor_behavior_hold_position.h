/* Standby lets an actor patrol, take a squad position or hold its post. A failed ranged attack can send it to
   hold a position until it arrives. */

#ifndef ACTOR_BEHAVIOR_HOLD_POSITION_H
#define ACTOR_BEHAVIOR_HOLD_POSITION_H

#include "slot_handler.h"

enum
{
	_hold_position_swarm_mode = 1,
	_hold_position_default_mode = 3,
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

/* The hold position behavior receives its settings in the slot prepared by combat. */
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
