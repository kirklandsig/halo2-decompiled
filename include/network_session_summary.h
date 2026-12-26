/* The roster a match host publishes: which machines and players belong to the match, also those that
   have yet to join it. A party publishes one of its own before it looks for a match. */

#ifndef NETWORK_SESSION_SUMMARY_H
#define NETWORK_SESSION_SUMMARY_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_session_records.h"
#include <xtl.h>
#include <xonline.h>

/* c_network_game_session::roster_summary holds one. The arrays are packed, without gaps. */
struct s_session_summary
{
	long machine_count;
	s_session_id machine_ids[16];
	XUID machine_group_ids[16];     /* the clan that all players of the machine share, or zero */
	long machine_times[16];         /* when the host added the machine */
	long player_count;
	XUID player_users[16];
	long hopper_levels[16];
	long hopper_ratings[16];
	long machine_indices[16];

	bool remove_machine(s_session_id *id);
};
CHECK_SIZE(s_session_summary, 0x308);
CHECK_OFFSET(s_session_summary, player_count, 0x184);
CHECK_OFFSET(s_session_summary, hopper_levels, 0x248);
CHECK_OFFSET(s_session_summary, hopper_ratings, 0x288);
CHECK_OFFSET(s_session_summary, machine_indices, 0x2c8);

#endif
