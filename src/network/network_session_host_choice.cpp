// @flags /O2 /arch:SSE /Gr
// The host compares members in pairs to choose a successor during a handoff.
// Start at network_session_member_is_better_host.

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "network_session_records.h"
#include "network_configuration_records.h"
#include <math.h>
#include "network_session_host_choice.h"

// Counts the set bits. Defined in network_session_membership.cpp.
inline long count_bits(dword value);

#define k_required_host_score_lead 0.3f

// Returns true if the first member leads the second by more than k_required_host_score_lead points.
// More upload bandwidth and a shorter trimmed mean round-trip time count in a member's favor.
// member_count selects the bandwidth cap, above which more upload no longer helps either member.
static __forceinline bool session_member_score_order(const s_session_member *first,
	const s_session_member *second, long member_count)
	{
		long first_latency = ((const long *)first->properties.member_latency)[_average_latency];
		long maximum = g_network_configuration.host_bandwidth_caps[member_count];
		long first_value = first->properties.estimated_bandwidth;
		long second_latency = ((const long *)second->properties.member_latency)[_average_latency];
		if (first_value > maximum) first_value = maximum;
		long second_value = second->properties.estimated_bandwidth;
		// From here on maximum holds the second member's capped bandwidth.
		if (second_value <= maximum) maximum = second_value;
		real score = (real)(first_value - maximum) * g_network_configuration.host_bandwidth_weight;
		real delta = (real)(second_latency - first_latency) * g_network_configuration.host_latency_scale;
		if (delta > 0.f)
			score += (real)pow(delta, g_network_configuration.host_latency_exponent);
		else
			score -= (real)pow(-delta, g_network_configuration.host_latency_exponent);
		return score > k_required_host_score_lead;
	}

// Returns true if the first member would make a better host than the second. The member that reaches
// more machines wins, by the bits set in its reachability mask. Ties favor fewer local players.
// The bandwidth and latency score matters only when both counts match.
// member_latency holds bytes, read here as the words that e_member_latency_index names.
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
