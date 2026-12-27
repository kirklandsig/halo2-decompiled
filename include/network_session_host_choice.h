/* The host compares members in pairs to choose a successor during a handoff. */

#ifndef NETWORK_SESSION_HOST_CHOICE_H
#define NETWORK_SESSION_HOST_CHOICE_H

struct s_session_member;

/* Return true if the first member would make a better host than the second, preferring more reachable
   machines and then fewer local players. A tie in both requires a lead of more than 0.3 in the bandwidth
   and latency score. The member count selects the bandwidth cap. */
bool __fastcall network_session_member_is_better_host(
	const s_session_member *members, long first_index, long second_index, long member_count);

#endif
