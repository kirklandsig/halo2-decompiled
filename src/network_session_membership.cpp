// @flags /O2 /Gr
/* A session gives each machine up to four player slots and reserves places for players still joining.
   The host sends changes to the live roster to peers. For matchmaking it publishes a separate
   list of parties and their players, including players still joining.
   If the host disappears, the peers compare which machines they can reach to elect a replacement.
   Start at network_session_build_membership_update, at the end. */

#include "network_membership_update.h"
#include "network_session_messages.h"
#include "session_parameters_update.h"
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "globals.h"
#include "network_session_records.h"
#include "network_session_summary.h"
#include "bitstream.h"
#include "network_session_membership.h"
#include "network_session_reservation_find.h"
#include "matchmaking_hopper.h"
#include "matchmaking_hopper_list.h"
#include "port_differences.h"

/* The highest level and rating in the roster summary. A hopper is a matchmaking playlist, and each player has a
   level and a rating in it. The summary uses five bits for both counts and party indices.
   A separate presence bit leaves the full range of each level and rating available. */
enum
{
	k_summary_level_maximum = (1 << k_hopper_level_bits) - 1,
	k_summary_rating_maximum = (1 << k_hopper_rating_bits) - 1
};

// The network clock in milliseconds.
static inline long network_clock_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

// Milliseconds on the network clock since the given time.
static inline long network_clock_elapsed(long time)
{
	return network_clock_now() - time;
}

// Returns true if this online user ID (XUID) has an active reservation.
// The optional output receives the first match. A miss leaves it untouched.
static inline bool session_find_reservation(c_network_game_session *session, const XUID *identity, s_network_session_reservation **reservation)
{
	return network_session_find_reservation(session, identity, reservation);
}

// Adds a player to the session roster and to the player's machine. The caller supplies both the
// session-wide player index and the slot on that machine. Only the host marks a matching reservation as filled.
// The first two fields of s_network_session_player, user_id and user_flags, form the XUID. This file copies
// and compares them together through a cast of the player.
// @retail 0x600f0
void network_session_add_player(c_network_game_session *session, long member_index, const XUID *xuid, long player_index, long slot)
{
	s_network_session_player *player = &session->players[player_index];
	*(XUID *)player = *xuid;
	player->slot = slot;
	player->member_index = member_index;
	player->controller_index = NONE;
	memset(player->requested_properties, 0, sizeof(player->requested_properties));
	memset(player->assigned_properties, 0, sizeof(player->assigned_properties));
	session->members[member_index].player_indices[slot] = player_index;
	session->members[member_index].player_count++;
	session->player_mask |= 1 << player_index;
	session->player_count++;

	long state = session->state;
	if (!SESSION_STATE_IS_HOSTING(state))
	{
		// Never read. The original keeps this copy on its stack wherever a host test fails.
		volatile long unused_state = state;
		return;
	}

	{
		s_network_session_reservation *reservation = 0;
		if (session_find_reservation(session, (const XUID *)player, &reservation))
			reservation->joined = true;
	}
}

// Returns true if the session state makes this machine the host.
PRIVATE __forceinline bool session_state_is_hosting(long session_state)
{
	if (SESSION_STATE_IS_HOSTING(session_state))
		return true;
	// Never read. The original keeps this copy on its stack wherever a host test fails.
	volatile long unused_state = session_state;
	return false;
}

// Frees the player's slot in the session roster and on the machine. On the host, an active reservation
// holds the player's place again.
// @retail 0x60200
void network_session_remove_player(c_network_game_session *session, long player_index)
{
	s_network_session_player *player = &session->players[player_index];

	long state = session->state;
	if (session_state_is_hosting(state))
	{
		s_network_session_reservation *reservation = 0;
		if (session_find_reservation(session, (const XUID *)player, &reservation))
			reservation->joined = false;
	}
	session->members[player->member_index].player_indices[player->slot] = NONE;
	session->members[player->member_index].player_count--;
	session->player_mask &= ~(1 << player_index);
	session->player_count--;
}

// Prepares the session for a new host. The roster stays, but reservations and pending acknowledgements are
// discarded. Clearing the saved versions makes the next membership and settings updates complete copies.
// With reset_limits the machine and player limits return to 16.
// @retail 0x60fa0
void network_session_reset_membership(c_network_game_session *session, bool reset_limits)
{
	memset(&session->baseline_membership_version, 0, sizeof(s_network_session_membership));
	session->baseline_membership_version = NONE;
	memset(&session->baseline_parameters_version, 0, sizeof(s_session_parameters_snapshot));
	session->baseline_parameters_version = NONE;
	memset(session->reservations, 0, sizeof(session->reservations));
	session->is_awaiting_mode_acks = false;
	session->pending_host_index = NONE;
	for (long i = 0; i < session->member_count; i++)
	{
		session->member_states[i].owes_mode_ack = false;
		session->member_states[i].last_membership_version = NONE;
		session->member_states[i].last_parameters_version = NONE;
		session->member_states[i].needs_reestablishment = false;
	}
	if (reset_limits)
	{
		session->max_member_count = MAXIMUM_PLAYERS_PER_SESSION;
		session->max_player_count = MAXIMUM_PLAYERS_PER_SESSION;
		session->update_count++;
	}
}

// Marks the session as disconnected and saves the reason for the session manager.
// @retail 0x616b0
void network_session_disconnect(c_network_game_session *session, long reason)
{
	network_session_enter_state_with_data(session, _network_session_state_disconnected, &reason, sizeof(reason));
}

// Takes a member out of the host's search for a successor. If it was the selected one, this cancels
// the proposal and restarts the search timer.
// @retail 0x61950
void network_session_remove_host_candidate(c_network_game_session *session, long member_index)
{
	session->handoff.candidate_mask &= ~(1 << member_index);
	if (session->handoff.selected_host_index == member_index)
	{
		session->handoff.is_committed = false;
		session->handoff.is_proposed = false;
		session->handoff.selected_host_index = NONE;
		session->handoff.search_start_time = network_clock_now();
	}
}

// Forgets the host's refusals of local players and lets the next clock request go out at once.
// A change of connection to the host calls for both.
// @retail 0x62b40
void network_session_reset_refusals_and_clock(c_network_game_session *session)
{
	session->user_reset_count++;
	memset(session->refused_players, 0, sizeof(session->refused_players));
	session->last_sync_reply_time = NONE;
	session->last_sync_request_time = NONE;
}

// Returns a pointer to the machine identity at the start of the member's record.
static inline s_session_member_identity *session_get_member_header(c_network_game_session *session, long member_index)
{
	return &session->members[member_index].identity;
}

// Copies the six-byte machine address out of a machine's full identity.
static __forceinline void session_machine_copy_from_member(s_machine_address *destination, const s_session_member_identity *member)
{
	memcpy(destination, &member->machine, sizeof(*destination));
}

// Fills the map with this machine's own proposal for an election and returns its session member index.
// The proposal names this machine as host and puts it first in the machine list.
// Two masks mark which machines the proposed host can reach and which support it.
// A machine that withdraws its vote stays in the list.
// @retail 0x62b70
long network_session_build_peer_map(c_network_game_session *session, s_session_peer_map *map)
{
	memset(map, 0, sizeof(s_session_peer_map));
	map->previous_host = session->members[session->host_member_index].identity;
	map->proposed_host = session->members[session->local_member_index].identity;
	map->membership_version = session->membership_version;
	map->host_member_index = session->local_member_index;
	map->host_bandwidth_estimate = session->members[session->local_member_index].properties.estimated_bandwidth;
	session_machine_copy_from_member(&map->machines[0], session_get_member_header(session, session->local_member_index));
	map->machine_count = 1;
	map->reachable_mask = 1;
	map->agreement_mask = 1;
	return session->local_member_index;
}

// Ends each reservation that is older than its timeout in milliseconds. One with a timeout of NONE never expires.
// @retail 0x62de0
void network_session_expire_reservations(c_network_game_session *session)
{
	s_network_session_reservation *reservations = session->reservations;
	for (s_network_session_reservation *reservation = reservations; reservation < reservations + MAXIMUM_PLAYERS_PER_SESSION; reservation++)
	{
		if (reservation->active && reservation->timeout != NONE)
		{
			if ((dword)network_clock_elapsed(reservation->time) > (dword)reservation->timeout)
				reservation->active = false;
		}
	}
}

// Returns the number of places open to players without reservations.
// Joined players already count against the limit, so only unfilled reservations cost extra slots.
// @retail 0x62e30
long network_session_get_open_slot_count(c_network_game_session *session)
{
	long pending = 0;
	s_network_session_reservation *reservations = session->reservations;
	for (s_network_session_reservation *reservation = reservations; reservation < reservations + MAXIMUM_PLAYERS_PER_SESSION; reservation++)
	{
		if (reservation->active && !reservation->joined)
			pending++;
	}
	return session->max_player_count - session->player_count - pending;
}

// Cancels the reservations for a party session ID and returns the number released.
// The noinline declaration matches the original's code.
__declspec(noinline) long network_session_cancel_reservations(c_network_game_session *session, const s_session_id *id);

// Cancels the host's active reservations for this party session ID and returns the number canceled.
// The count includes reservations for players who have already joined.
// @retail 0x62fa0
long network_session_cancel_reservations(c_network_game_session *session, const s_session_id *id)
{
	long count = 0;
	s_network_session_reservation *reservations = session->reservations;
	for (s_network_session_reservation *reservation = reservations; reservation < reservations + MAXIMUM_PLAYERS_PER_SESSION; reservation++)
	{
		if (reservation->active && !memcmp(id, reservation->party_session_id, sizeof(s_session_id)))
		{
			reservation->active = false;
			count++;
		}
	}
	return count;
}

// Returns the last map slot that matches the supplied member's six-byte machine address, or NONE.
// @retail 0x63ba0
long session_peer_map_find_machine(s_session_peer_map *map, const s_session_member_identity *member)
{
	long result = NONE;
	s_machine_address address = member->machine;
	for (long i = 0; i < map->machine_count; i++)
	{
		if (!memcmp(&address, &map->machines[i], sizeof(s_machine_address)))
			result = i;
	}
	return result;
}

// Appends the machine to the map and returns its place, or NONE if the map is full.
static inline long session_peer_map_add_machine(s_session_peer_map *map, const s_session_member_identity *member)
{
	long index = NONE;
	if ((dword)map->machine_count < MAXIMUM_PLAYERS_PER_SESSION)
	{
		index = map->machine_count++;
		map->machines[index] = member->machine;
	}
	return index;
}

// Marks a machine as one that the proposed host can reach and returns its slot in the map.
// Adds the machine if necessary. Returns NONE only if the machine is absent and the map is full.
// @retail 0x63c00
long session_peer_map_add_reachable(s_session_peer_map *map, const s_session_member_identity *member)
{
	long index = session_peer_map_find_machine(map, member);
	if (index == NONE)
		index = session_peer_map_add_machine(map, member);
	if (index != NONE)
		map->reachable_mask |= (dword)1 << index;
	return index;
}

// Marks a machine as one that agrees on the proposed host and returns its slot in the map.
// Adds the machine if necessary. Returns NONE only if the machine is absent and the map is full.
// @retail 0x63c50
long session_peer_map_add_agreement(s_session_peer_map *map, const s_session_member_identity *member)
{
	long index = session_peer_map_find_machine(map, member);
	if (index == NONE)
		index = session_peer_map_add_machine(map, member);
	if (index != NONE)
		map->agreement_mask |= (dword)1 << index;
	return index;
}

// Each mask selects the low half of each group of bits.
enum
{
	k_low_bit_in_pair = 0x55555555,
	k_low_pair_in_nibble = 0x33333333,
	k_low_nibble_in_byte = 0x0f0f0f0f,
	k_low_byte_in_word = 0x00ff00ff,
	k_low_word_in_dword = 0xffff
};

// Counts the set bits. Each line adds neighboring sums, first of single bits, then of 2, 4, 8 and 16 bits.
// @retail 0x63ca0
inline long count_bits(dword value)
{
	value = ((value >> 1) & k_low_bit_in_pair) + (value & k_low_bit_in_pair);
	value = ((value >> 2) & k_low_pair_in_nibble) + (value & k_low_pair_in_nibble);
	value = ((value >> 4) & k_low_nibble_in_byte) + (value & k_low_nibble_in_byte);
	value = ((value >> 8) & k_low_byte_in_word) + (value & k_low_byte_in_word);
	return (value >> 16) + (value & k_low_word_in_dword);
}

// Returns the player's index in the summary, or NONE. user_address is the address of an XUID.
// @retail 0x63190
long __stdcall session_summary_find_player(s_session_summary *summary, long user_address)
{
	const XUID *user = (const XUID *)user_address;
	long result = NONE;
	for (long i = 0; i < summary->player_count && result == NONE; i++)
	{
		if (!memcmp(&summary->player_users[i], user, sizeof(XUID)))
			result = i;
	}
	return result;
}

// Returns the highest known level in the party, or NONE. Matchmaking uses it to find the lowest
// compatible level for the party's other players.
// @retail 0x631f0
long session_summary_get_party_highest_level(s_session_summary *summary, long party_index)
{
	long result = NONE;
	for (long i = 0; i < summary->player_count; i++)
	{
		if (summary->party_indices[i] == party_index && result <= summary->hopper_levels[i])
			result = summary->hopper_levels[i];
	}
	return result;
}

// Returns the index of the first party with this clan ID, or NONE.
// @retail 0x63280
long session_summary_find_party_by_clan(s_session_summary *summary, const XUID *group_id)
{
	long result = NONE;
	for (long i = 0; i < summary->party_count && result == NONE; i++)
	{
		if (!memcmp(&summary->party_clan_ids[i], group_id, sizeof(XUID)))
			result = i;
	}
	return result;
}

// Returns the party's index in the summary, or NONE.
// @retail 0x632e0
long __stdcall session_summary_find_party(s_session_summary *summary, const s_session_id *id)
{
	long result = NONE;
	for (long i = 0; i < summary->party_count && result == NONE; i++)
	{
		if (!memcmp(&summary->party_session_ids[i], id, sizeof(s_session_id)))
			result = i;
	}
	return result;
}

// Returns true if the party and player counts, party indices, levels and ratings are in range.
// Every player must belong to a listed party. A level or rating may be NONE.
// @retail 0x63340
bool session_summary_valid(const s_session_summary *summary)
{
	long party_count = summary->party_count;
	bool valid = party_count >= 0 && party_count <= MAXIMUM_PLAYERS_PER_SESSION &&
		summary->player_count >= 0 && summary->player_count <= MAXIMUM_PLAYERS_PER_SESSION;
	for (long i = 0; i < summary->player_count && valid; i++)
	{
		valid = summary->party_indices[i] >= 0 && summary->party_indices[i] < party_count &&
			(summary->hopper_levels[i] == NONE ||
				summary->hopper_levels[i] >= 0 && summary->hopper_levels[i] <= k_summary_level_maximum) &&
			(summary->hopper_ratings[i] == NONE ||
				summary->hopper_ratings[i] >= 0 && summary->hopper_ratings[i] <= k_summary_rating_maximum);
	}
	return valid;
}

// Returns true if any of these players is already in the summary. One is enough to rule out adding
// the whole group.
// @retail 0x63510
bool session_summary_has_any_player(s_session_summary *summary, const XUID *users, long user_count)
{
	bool found = false;
	for (long i = 0; i < user_count && !found; i++)
	{
		if (session_summary_find_player(summary, (long)&users[i]) != NONE)
			found = true;
	}
	return found;
}

// Removes a player and advances the roster version, so that the peers hear of it.
// @retail 0x601e0
void network_session_remove_player_and_update(c_network_game_session *session, long player_index)
{
	network_session_remove_player(session, player_index);
	session->membership_version++;
	session->membership_change_count++;
}

// Makes this machine the host of the session. A peer entering hosting directly starts with fresh limits
// and waits for every member with a channel to confirm the current mode.
// A host finishing a transition skips both steps here.
// @retail 0x61390
void network_session_enter_state_hosting(c_network_game_session *session)
{
	long state = session->state;
	if (!SESSION_STATE_IS_HOSTING(state))
	{
		volatile long unused_state = state;
		bool any = false;
		network_session_reset_membership(session, true);
		for (long i = 0; i < session->member_count; i++)
		{
			bool has_channel = session->member_states[i].has_channel;
			session->member_states[i].owes_mode_ack = has_channel;
			if (has_channel)
				any = true;
		}
		if (any)
		{
			session->previous_mode = session->session_mode;
			session->is_awaiting_mode_acks = true;
			session->mode_ack_start_time = network_clock_now();
		}
		session->host_member_index = session->local_member_index;
	}
	memset(session->state_data, 0, SESSION_STATE_DATA_SIZE);
	session->state = _network_session_state_hosting;
}

// Starts an election by proposing this machine as host. The pending mask starts with this
// machine alone and also tracks peers with recent valid proposals. The failed mask starts
// with the former host, even if its channel is still open. It also marks peers that drop out.
// Both masks use session member indices. The proposal uses its own machine order for the masks
// that record which machines the proposed host can reach and which agree on the choice.
// @retail 0x616e0
void network_session_enter_state_election(c_network_game_session *session)
{
	s_network_session_election_data data;
	memset(&data, 0, sizeof(data));
	data.start_time = network_clock_now();
	data.selected_host_index = network_session_build_peer_map(session, &data.map);
	data.selection_time = network_clock_now();
	data.pending_member_mask = 1 << session->local_member_index;
	data.failed_member_mask = 1 << session->host_member_index;
	network_session_reset_refusals_and_clock(session);
	memset(session->state_data, 0, SESSION_STATE_DATA_SIZE);
	memcpy(session->state_data, &data, sizeof(data));
	session->state = _network_session_state_election;
}

// Returns true if it finds the party and removes it and all its players from the summary.
// Returns false if the party is absent. Later party indices shift down by one.
// The rebuild preserves the remaining players' IDs, levels and ratings, but clears all clan IDs.
// @retail 0x633c0
bool s_session_summary::remove_party(s_session_id *id)
{
	long party_index = session_summary_find_party(this, id);
	if (party_index != NONE)
	{
		s_session_summary old = *this;
		memset(this, 0, sizeof(s_session_summary));
		party_count = 0;
		for (long i = 0; i < old.party_count; i++)
		{
			if (i != party_index)
			{
				party_session_ids[party_count] = old.party_session_ids[i];
				party_join_times[party_count] = old.party_join_times[i];
				party_count++;
			}
		}
		player_count = 0;
		for (long j = 0; j < old.player_count; j++)
		{
			long party = old.party_indices[j];
			if (party != party_index)
			{
				long new_party = party > party_index ? party - 1 : party;
				player_users[player_count] = old.player_users[j];
				hopper_levels[player_count] = old.hopper_levels[j];
				hopper_ratings[player_count] = old.hopper_ratings[j];
				party_indices[player_count] = new_party;
				player_count++;
			}
		}
		return true;
	}
	return false;
}

// Adds a party and its players to the summary and returns true. If they do not all fit or any is
// already listed, returns false and leaves the summary alone.
// @retail 0x63550
bool session_summary_add_party(s_session_summary *summary, s_session_id *id, const XUID *group_id, long player_count, XUID *players,
	const long *hopper_ratings, const long *hopper_levels)
{
	bool added = false;
	if (summary->player_count + player_count > MAXIMUM_PLAYERS_PER_SESSION || summary->party_count >= MAXIMUM_PLAYERS_PER_SESSION)
		goto done;
	if (session_summary_find_party(summary, id) != NONE || session_summary_has_any_player(summary, players, player_count))
		goto done;

	for (long i = 0; i < player_count; i++)
	{
		summary->player_users[summary->player_count] = players[i];
		summary->hopper_levels[summary->player_count] = hopper_levels[i];
		summary->hopper_ratings[summary->player_count] = hopper_ratings[i];
		summary->party_indices[summary->player_count] = summary->party_count;
		summary->player_count++;
	}
	summary->party_session_ids[summary->party_count] = *id;
	summary->party_clan_ids[summary->party_count] = *group_id;
	summary->party_join_times[summary->party_count] = network_clock_now();
	summary->party_count++;
	added = true;
done:
	return added;
}

// Returns true if the map says that the proposed host can reach the supplied member.
static inline bool session_peer_map_is_reachable(s_session_peer_map *map, const s_session_member_identity *member)
{
	bool result = false;
	long index = session_peer_map_find_machine(map, member);
	if (index != NONE)
		result = TEST_FIELD_BIT(map->reachable_mask & (1 << index));
	return result;
}

// Returns true if the exchange adds a machine to the set the proposed host can reach.
// The exchange shows that the two machines can reach each other. It changes the map only
// if one of them is the proposed host.
// @retail 0x62c20
bool session_peer_map_update_reachable(s_session_member_identity *first, s_session_peer_map *map, s_session_member_identity *second)
{
	bool result = false;
	// The original reads the parameter back from its stack once and keeps the copy.
	s_session_peer_map * volatile *map_pointer = &map;
	s_session_peer_map *local_map = *map_pointer;
	s_session_member_identity *other;
	if (!memcmp(&local_map->proposed_host, first, sizeof(s_session_member_identity)))
		other = second;
	else if (!memcmp(&local_map->proposed_host, second, sizeof(s_session_member_identity)))
		other = first;
	else
		goto done;

	if (!other)
		goto done;
	if (session_peer_map_is_reachable(local_map, other))
		goto done;
	if (session_peer_map_add_reachable(local_map, other) == NONE)
		goto done;
	result = true;
done:
	return result;
}

// Returns true if the map says that the supplied member agrees on the proposed host.
static inline bool session_peer_map_agrees(s_session_peer_map *map, const s_session_member_identity *member)
{
	bool result = false;
	long index = session_peer_map_find_machine(map, member);
	if (index != NONE)
		result = TEST_FIELD_BIT(map->agreement_mask & (1 << index));
	return result;
}

// Records whether a peer agrees on the proposed host and returns true when its vote changes.
// After a peer drops out, the remaining machines must agree on a host for a time before it takes over.
// A changed vote restarts that wait.
// A new vote in favor counts as a change even when the machine list is full and cannot record it.
// @retail 0x62ca0
bool session_peer_map_set_agreement(s_session_peer_map *map, const s_session_member_identity *member, bool agrees)
{
	bool already_agrees = session_peer_map_agrees(map, member);
	long index;
	if (agrees)
	{
		if (already_agrees)
			return false;
		session_peer_map_add_agreement(map, member);
		return true;
	}
	if (already_agrees)
	{
		index = session_peer_map_find_machine(map, member);
		if (index != NONE)
			map->agreement_mask &= ~(1 << index);
		return true;
	}
	return false;
}

// Copies at most count - 1 wide characters and always ends the copy with a zero.
// The caller supplies room for count wide characters, including the zero.
static inline void wide_string_copy_bounded(wchar_t *dest, const wchar_t *source, long count)
{
	wcsncpy(dest, source, count - 1);
	dest[count - 1] = 0;
}

// Builds the member's property update for the host's roster message. The caller clears the update
// first. A new member needs every group of properties, an existing member only the changed groups.
// @retail 0x602b0
void session_parameters_build_update(const s_session_parameters *parameters, const s_session_parameters *old_parameters,
	s_session_parameters_update *update)
{
	if (!old_parameters || wcsncmp(parameters->name, old_parameters->name, NUMBEROF(parameters->name)) ||
		wcsncmp(parameters->description, old_parameters->description, NUMBEROF(parameters->description)))
	{
		update->name_changed = true;
		wide_string_copy_bounded(update->name, parameters->name, NUMBEROF(update->name));
		wide_string_copy_bounded(update->description, parameters->description, NUMBEROF(update->description));
	}
	if (!old_parameters || parameters->map_load_status != old_parameters->map_load_status ||
		parameters->map_load_percent != old_parameters->map_load_percent)
	{
		update->map_status_changed = true;
		update->map_load_status = parameters->map_load_status;
		update->map_load_percent = parameters->map_load_percent;
	}
	if (!old_parameters || parameters->downstream_bandwidth != old_parameters->downstream_bandwidth ||
		parameters->estimated_bandwidth != old_parameters->estimated_bandwidth ||
		parameters->address_translation_mode != old_parameters->address_translation_mode ||
		memcmp(parameters->member_latency, old_parameters->member_latency, sizeof(parameters->member_latency)))
	{
		update->network_quality_changed = true;
		update->downstream_bandwidth = parameters->downstream_bandwidth;
		update->estimated_bandwidth = parameters->estimated_bandwidth;
		update->address_translation_mode = parameters->address_translation_mode;
		memcpy(update->member_latency, parameters->member_latency, sizeof(update->member_latency));
	}
	if (!old_parameters ||
		memcmp(parameters->hopper_map_status, old_parameters->hopper_map_status, sizeof(parameters->hopper_map_status)))
	{
		update->hopper_map_status_changed = true;
		memcpy(update->hopper_map_status, parameters->hopper_map_status, sizeof(update->hopper_map_status));
	}
	if (!old_parameters || parameters->online_round_status != old_parameters->online_round_status)
	{
		update->online_round_status_changed = true;
		update->online_round_status = parameters->online_round_status;
	}
}

// Writes the matchmaking summary to the stream, parties first and then their players.
// A party's clan ID is optional. A level or rating of NONE takes one clear bit.
// @retail 0x63690
void __stdcall session_summary_encode(s_session_summary *summary, s_bitstream *stream)
{
	stream_write_checked(stream, summary->party_count, k_session_count_bits);
	for (long i = 0; i < summary->party_count; i++)
	{
		bitstream_write_buffer(stream, &summary->party_session_ids[i], sizeof(s_session_id) * k_stream_bits_per_byte);
		bool has_group = memcmp(&summary->party_clan_ids[i], g_network_empty_identifier, sizeof(XUID)) != 0;
		stream_write_bit(stream, has_group);
		if (has_group)
			bitstream_write_buffer(stream, &summary->party_clan_ids[i], sizeof(XUID) * k_stream_bits_per_byte);
		bitstream_write_buffer(stream, &summary->party_join_times[i], sizeof(long) * k_stream_bits_per_byte);
	}

	stream_write_checked(stream, summary->player_count, k_session_count_bits);
	for (long j = 0; j < summary->player_count; j++)
	{
		bitstream_write_buffer(stream, &summary->player_users[j], sizeof(XUID) * k_stream_bits_per_byte);
		stream_write_checked(stream, summary->party_indices[j], k_session_count_bits);
		stream_write_bit(stream, summary->hopper_levels[j] != NONE);
		if (summary->hopper_levels[j] != NONE)
			stream_write_checked(stream, summary->hopper_levels[j], k_hopper_level_bits);
		stream_write_bit(stream, summary->hopper_ratings[j] != NONE);
		if (summary->hopper_ratings[j] != NONE)
			stream_write_checked(stream, summary->hopper_ratings[j], k_hopper_rating_bits);
	}
}

// Reads the matchmaking summary and returns true if its counts, party indices, levels and ratings are valid.
// A missing clan ID becomes zero. Missing player levels and ratings become NONE.
// @retail 0x63980
byte session_summary_decode(s_bitstream *stream, s_session_summary *summary)
{
	summary->party_count = bitstream_read_number(stream, k_session_count_bits);
	// Either count can say 31, and session_summary_valid looks at them only after the lists are filled.
	PORT_RETURN_IF(summary->party_count > NUMBEROF(summary->party_session_ids), false);
	for (long i = 0; i < summary->party_count; i++)
	{
		bitstream_read_buffer(stream, &summary->party_session_ids[i], sizeof(s_session_id) * k_stream_bits_per_byte);
		if (stream_read_bit(stream))
			bitstream_read_buffer(stream, &summary->party_clan_ids[i], sizeof(XUID) * k_stream_bits_per_byte);
		else
			memset(&summary->party_clan_ids[i], 0, sizeof(XUID));
		bitstream_read_buffer(stream, &summary->party_join_times[i], sizeof(long) * k_stream_bits_per_byte);
	}

	summary->player_count = bitstream_read_number(stream, k_session_count_bits);
	PORT_RETURN_IF(summary->player_count > NUMBEROF(summary->player_users), false);
	for (long j = 0; j < summary->player_count; j++)
	{
		bitstream_read_buffer(stream, &summary->player_users[j], sizeof(XUID) * k_stream_bits_per_byte);
		summary->party_indices[j] = bitstream_read_number(stream, k_session_count_bits);
		if (stream_read_bit(stream))
			summary->hopper_levels[j] = bitstream_read_number(stream, k_hopper_level_bits);
		else
			summary->hopper_levels[j] = NONE;
		if (stream_read_bit(stream))
			summary->hopper_ratings[j] = bitstream_read_number(stream, k_hopper_rating_bits);
		else
			summary->hopper_ratings[j] = NONE;
	}
	return session_summary_valid(summary) != 0;
}

#define SUMMARY_MAX(a, b) ((a) > (b) ? (a) : (b))

// Returns the level at which the player is matched, or NONE if the level is unknown. Except in playlist zero,
// it is at least the lowest level that can match the highest level in the player's party.
// @retail 0x63220
long session_summary_get_adjusted_level(s_session_summary *summary, long player_index, long hopper_index)
{
	long value = summary->hopper_levels[player_index];
	long result = value;
	if (value != NONE)
	{
		s_matchmaking_hopper *hopper = matchmaking_hopper_get(hopper_index);
		if (hopper_index)
		{
			long highest = session_summary_get_party_highest_level(summary, summary->party_indices[player_index]);
			if (highest != NONE)
				result = SUMMARY_MAX(value, matchmaking_hopper_lowest_matched_level(highest, hopper));
		}
	}
	return result;
}

/* These macros find a member or player in a roster (s_network_session_membership) and a change in the
   outgoing update (s_membership_update). All of them arrive as byte buffers. To match the original's code, both
   the macros and the identity copies use byte offsets. The macros count from the start of the buffer.
   The copies count from entry to entry->machine_identity or entry->user_identity. */
#define MEMBERSHIP_MEMBER(block, index) \
	((block) + offsetof(s_network_session_membership, members) + (index) * (long)sizeof(s_session_member))
#define MEMBERSHIP_PLAYER(block, index) ((const s_network_session_player *)((block) + \
	offsetof(s_network_session_membership, players) + (index) * (long)sizeof(s_network_session_player)))
#define UPDATE_MEMBER_CHANGE(update, index) ((s_membership_member_change *)((update) + \
	offsetof(s_membership_update, member_changes) + (index) * (long)sizeof(s_membership_member_change)))
#define UPDATE_PLAYER_CHANGE(update, index) ((s_membership_player_change *)((update) + \
	offsetof(s_membership_update, player_changes) + (index) * (long)sizeof(s_membership_player_change)))
#define MEMBER_HAS_PROPERTIES(member) ((member)[offsetof(s_session_member, properties_valid)])
#define MEMBER_PROPERTIES(member) ((const s_session_parameters *)((member) + offsetof(s_session_member, properties)))

// Builds the host's message about the roster: the changes that lead from the previous roster to the current one.
// Machines are matched by identity, so that moving a member preserves its players.
// With no previous roster, the update introduces every member and player and names the leader.
// @retail 0x60400
void __stdcall network_session_build_membership_update(c_network_game_session *session, const byte *current_data,
	const byte *previous_data, byte *update_data)
{
	const s_network_session_membership *current = (const s_network_session_membership *)current_data;
	const s_network_session_membership *previous = (const s_network_session_membership *)previous_data;
	s_membership_update *update = (s_membership_update *)update_data;
	memset(update, 0, sizeof(*update));
	memcpy(&update->header, &session->session_id_low, sizeof(update->header));
	update->update_version = current->version;
	update->base_version = !previous ? NONE : previous->version;
	long old_to_new[MAXIMUM_PLAYERS_PER_SESSION];
	long new_to_old[MAXIMUM_PLAYERS_PER_SESSION];
	memset(old_to_new, NONE, sizeof(old_to_new));
	memset(new_to_old, NONE, sizeof(new_to_old));
	if (previous)
	{
		// Find the members of the old list in the new one.
		for (long i = 0; i < previous->member_count; i++)
			for (long j = 0; j < current->member_count; j++)
				if (!memcmp(MEMBERSHIP_MEMBER(previous_data, i), MEMBERSHIP_MEMBER(current_data, j), sizeof(s_session_member_identity)))
				{
					old_to_new[i] = j;
					new_to_old[j] = i;
				}
		// Name the ones that are gone.
		for (long i = 0; i < previous->member_count; i++)
		{
			if (old_to_new[i] == NONE)
			{
				s_membership_member_change *entry = &update->member_changes[update->member_change_count++];
				entry->previous_member_index = (short)i;
				entry->new_member_index = NONE;
				memcpy((byte *)entry + offsetof(s_membership_member_change, machine_identity),
					MEMBERSHIP_MEMBER(previous_data, i), sizeof(entry->machine_identity));
				entry->has_property_update_byte = false;
			}
		}
	}
	// Describe the new members, and those whose properties or index changed.
	for (long i = 0; i < current->member_count; i++)
	{
		const byte *member = MEMBERSHIP_MEMBER(current_data, i);
		long *old_index = &new_to_old[i];
		if ((*old_index) == NONE)
		{
			s_membership_member_change *entry = UPDATE_MEMBER_CHANGE(update_data, (update->member_change_count)++);
			entry->previous_member_index = NONE;
			entry->new_member_index = (short)i;
			memcpy((byte *)entry + offsetof(s_membership_member_change, machine_identity), member, sizeof(entry->machine_identity));
			entry->has_property_update_byte = true;
			entry->has_valid_properties_byte = MEMBER_HAS_PROPERTIES(member);
			session_parameters_build_update(MEMBER_PROPERTIES(member), NULL, &entry->properties);
		}
		else
		{
			bool changed = false;
			const byte *old_member = MEMBERSHIP_MEMBER(previous_data, *old_index);
			if (MEMBER_HAS_PROPERTIES(member) != MEMBER_HAS_PROPERTIES(old_member) ||
				memcmp(MEMBER_PROPERTIES(member), MEMBER_PROPERTIES(old_member), sizeof(s_session_parameters)))
				changed = true;
			if (changed || i != (*old_index))
			{
				s_membership_member_change *entry = UPDATE_MEMBER_CHANGE(update_data, (update->member_change_count)++);
				entry->previous_member_index = (short)(*old_index);
				entry->new_member_index = (short)i;
				memcpy((byte *)entry + offsetof(s_membership_member_change, machine_identity), member, sizeof(entry->machine_identity));
				if (changed)
				{
					entry->has_property_update_byte = true;
					entry->has_valid_properties_byte = MEMBER_HAS_PROPERTIES(member);
					session_parameters_build_update(MEMBER_PROPERTIES(member), MEMBER_PROPERTIES(old_member), &entry->properties);
				}
			}
		}
	}

	// A player keeps its entry only if the user ID and flags, session index, machine and local slot all agree.
	// Moving the machine to another membership index is harmless. Removing it drops all its players.
	dword retained = 0;
	if (previous)
	{
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			dword bit = 1 << i;
			if (previous->player_mask & bit)
			{
				const s_network_session_player *player = MEMBERSHIP_PLAYER(current_data, i);
				const s_network_session_player *old_player = &previous->players[i];
				if ((current->player_mask & bit) && !memcmp(player, old_player, sizeof(XUID)) &&
					old_to_new[old_player->member_index] != NONE && player->member_index == old_to_new[old_player->member_index] &&
					player->slot == old_player->slot)
					retained |= bit;
				else if (old_to_new[old_player->member_index] != NONE)
				{
					s_membership_player_change *entry = &update->player_changes[update->player_change_count++];
					entry->player_index = (short)i;
					entry->kind = _membership_player_change_remove;
				}
			}
		}
	}
	// Describe the new players, and those of the same slot whose properties changed.
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		if (current->player_mask & (1 << i))
		{
			const s_network_session_player *player = MEMBERSHIP_PLAYER(current_data, i);
			const s_network_session_player *old_player = 0;
			if (retained & (1 << i))
				old_player = MEMBERSHIP_PLAYER(previous_data, i);
			if (old_player && player->controller_index == old_player->controller_index &&
				!memcmp(player->requested_properties, old_player->requested_properties, sizeof(player->requested_properties)) &&
				!memcmp(player->assigned_properties, old_player->assigned_properties, sizeof(player->assigned_properties)) &&
				player->voice_flags == old_player->voice_flags)
				continue;
			s_membership_player_change *entry = UPDATE_PLAYER_CHANGE(update_data, (update->player_change_count)++);
			entry->player_index = (short)i;
			if (!old_player)
			{
				entry->kind = _membership_player_change_add;
				memcpy((byte *)entry + offsetof(s_membership_player_change, user_identity), player, sizeof(entry->user_identity));
				entry->member_index = player->member_index_low;
				entry->local_user_index = player->slot_low;
			}
			else
				entry->kind = _membership_player_change_update;
			if (player->controller_index == NONE)
				entry->has_property_update = false;
			else
			{
				entry->has_property_update = true;
				memcpy(&entry->controller_index, &player->controller_index, sizeof(entry->controller_index));
				memcpy(entry->requested_properties, player->requested_properties, sizeof(entry->requested_properties));
				memcpy(entry->assigned_properties, player->assigned_properties, sizeof(entry->assigned_properties));
				memcpy(&entry->voice_flags, &player->voice_flags, sizeof(entry->voice_flags));
			}
		}
	}
	if (!previous || current->leader_index != previous->leader_index)
	{
		update->has_leader_byte = true;
		memcpy(&update->leader_index, &current->leader_index, sizeof(update->leader_index));
	}
}
