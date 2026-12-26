// @flags /O2 /arch:SSE /Gr
// The host compares members in pairs to choose a successor during a handoff.

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "network_session_records.h"
#include "network_configuration_records.h"
#include <math.h>
#include "network_session_host_choice.h"

inline long count_bits(dword value);

// player_count here counts machines in the session. It selects the bandwidth cap.
// A bandwidth advantage and a lower mean latency both favor the first member.
// The first member needs a lead of more than 0.3 points.
static __forceinline bool session_member_score_order(const s_session_member *first,
	const s_session_member *second, long player_count)
	{
		long first_latency = ((const long *)first->properties.member_latency)[_average_latency];
		long maximum = g_network_configuration.host_bandwidth_caps[player_count];
		long first_value = first->properties.estimated_bandwidth;
		long second_latency = ((const long *)second->properties.member_latency)[_average_latency];
		if (first_value > maximum) first_value = maximum;
		long second_value = second->properties.estimated_bandwidth;
		if (second_value <= maximum) maximum = second_value;
		real score = (real)(first_value - maximum) * g_network_configuration.host_bandwidth_weight;
		real delta = (real)(second_latency - first_latency) * g_network_configuration.host_latency_scale;
		if (delta > 0.f)
			score += (real)pow(delta, g_network_configuration.host_latency_exponent);
		else
			score -= (real)pow(-delta, g_network_configuration.host_latency_exponent);
		return score > 0.3f;
	}

// The member with more bits set in its reachability mask wins. Ties favor fewer local players.
// The bandwidth and latency score matters only when both counts match.
// @retail 0x619b0
bool network_session_member_is_better_host(
	const s_session_member *members,
	long first_index, long second_index, long member_count)
{
	const s_session_member *first = &members[first_index];
	const s_session_member *second = &members[second_index];
	long first_bits = count_bits(((const dword *)first->properties.member_latency)[_reachable_member_mask]);
	long second_bits = count_bits(((const dword *)second->properties.member_latency)[_reachable_member_mask]);
	long first_players = first->player_count;
	long second_players = second->player_count;
	bool result;
	if (first_bits > second_bits)
		result = true;
	else if (first_bits < second_bits)
		result = false;
	else if (first_players < second_players)
		result = true;
	else if (first_players > second_players)
		result = false;
	else
		result = session_member_score_order(first, second, member_count);
	return result;
}
