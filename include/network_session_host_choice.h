/* The host compares members in pairs to choose a successor during a handoff. */

#ifndef NETWORK_SESSION_HOST_CHOICE_H
#define NETWORK_SESSION_HOST_CHOICE_H

struct s_session_member;

/* The member with more bits set in its reachability mask wins. Ties favor fewer local players. The
   bandwidth and latency score matters only when both counts match. */
bool __fastcall network_session_member_is_better_host(
	const s_session_member *members, long first_index, long second_index, long player_count);

#endif
