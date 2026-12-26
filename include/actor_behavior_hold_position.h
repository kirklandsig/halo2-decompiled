// Combat can supply a firing position request when its own search fails.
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

// Combat writes the request before the behavior starts. The behavior then
// saves the claimed position for reuse when a search finds no path.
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
	s_reference reference;
	byte unknown0c[0x34 - 0xc];
};
CHECK_SIZE(s_hold_position_state, 0x34);

struct s_hold_position_slot
{
	s_slot_header header;
	s_hold_position_state hold;
};
CHECK_SIZE(s_hold_position_slot, 0x40);
CHECK_OFFSET(s_hold_position_slot, hold, 0xc);
CHECK_OFFSET(s_hold_position_slot, hold.preferred_position_flags, 0xe);
CHECK_OFFSET(s_hold_position_slot, hold.ends_on_arrival, 0x12);
CHECK_OFFSET(s_hold_position_slot, hold.reference, 0x14);

extern s_slot_handler_2 g_actor_behavior_hold_position;
extern s_slot_handler_0 g_actor_behavior_never_trigger;
extern s_slot_handler_1 g_actor_behavior_standby;

#endif
