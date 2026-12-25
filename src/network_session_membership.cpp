// @flags /O2 /Gr
/* A session gives each machine up to four player slots and reserves places for players still joining.
   The host sends membership changes to peers and publishes a roster summary for matchmaking.
   If the host disappears, the peers compare which machines they can reach to elect a replacement. */

#include "network_membership_update.h"
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "globals.h"
#include "network_session_records.h"
#include "bitstream.h"
#include "network_session_membership.h"
#include "network_session_reservation_find.h"
#include "matchmaking_hopper.h"
#include "matchmaking_hopper_list.h"

struct s_reservation;

static inline long network_clock_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

static inline long network_clock_elapsed(long time)
{
	return network_clock_now() - time;
}

static inline bool session_find_reservation(c_network_game_session *session, const void *identity, s_network_session_reservation **reservation)
{
	return network_session_find_reservation((s_reservation_session *)session, identity, (s_reservation **)reservation);
}

// The unused copies of the state in the hosting checks match the original's code.
#define SESSION_STATE_IS_HOSTING(state) ((state) == 5 || (state) == 6 || (state) == 7 || (state) == 8)

// The caller supplies both the session-wide player index and the slot on the player's machine.
// Only the host marks a matching reservation as filled.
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
	 volatile long unused_state = state;
	 return;
	}
	
	{
		s_network_session_reservation *reservation = 0;
		if (session_find_reservation(session, player, &reservation))
			reservation->joined = true;
	}
}

PRIVATE __forceinline bool session_state_is_hosting(long session_state)
{
	if (session_state == 5 || session_state == 6 || session_state == 7 || session_state == 8)
		return true;
	volatile long unused_state = session_state;
	return false;
}

// An active reservation holds the player's place again after the player leaves.
// @retail 0x60200
void network_session_remove_player(c_network_game_session *session, long player_index)
{
	s_network_session_player *player = &session->players[player_index];

	long state = session->state;
	if (session_state_is_hosting(state))
	{
		s_network_session_reservation *reservation = 0;
		if (session_find_reservation(session, player, &reservation))
			reservation->joined = false;
	}
	session->members[player->member_index].player_indices[player->slot] = NONE;
	session->members[player->member_index].player_count--;
	session->player_mask &= ~(1 << player_index);
	session->player_count--;
}

// A change of host keeps the roster but discards reservations and pending acknowledgements.
// Clearing the saved versions makes the next membership and settings updates complete copies.
// @retail 0x60fa0
void network_session_reset_membership(c_network_game_session *session, bool reset_limits)
{
	memset(&session->baseline_membership_version, 0, 0x2494);
	session->baseline_membership_version = NONE;
	memset(&session->baseline_parameters_version, 0, 0x14b0);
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
		session->max_member_count = 16;
		session->max_player_count = 16;
		session->update_count++;
	}
}

// State 10 keeps the disconnect reason for the session manager. Reason 1 means the member was booted.
// @retail 0x616b0
void network_session_disconnect(c_network_game_session *session, long reason)
{
	network_session_enter_state_with_data(session, 10, &reason, sizeof(reason));
}

// Losing the selected successor cancels the proposal and restarts the search timer.
// @retail 0x61950
void network_session_clear_peer(c_network_game_session *session, long peer_index)
{
	session->host_candidate_mask &= ~(1 << peer_index);
	if (session->selected_host_index == peer_index)
	{
		session->is_handoff_committed = false;
		session->is_handoff_proposed = false;
		session->selected_host_index = NONE;
		session->host_search_time = network_clock_now();
	}
}

// A change of connection clears local player refusals and lets the next clock request go out at once.
// @retail 0x62b40
void network_session_reset_refusals_and_clock(c_network_game_session *session)
{
	session->user_reset_count++;
	memset(session->refused_players, 0, sizeof(session->refused_players));
	session->last_sync_reply_time = NONE;
	session->last_sync_request_time = NONE;
}

/* The machine address starts at offset 0xa in the member's 0x24-byte identity. */
struct s_session_member_header
{
	byte unknown00[0xa];
	s_session_machine address;
	byte unknown10[0x24 - 0x10];
};

/* Each election message carries a 0xc0-byte map. Both masks use indices into the map's machine list.
   The first marks machines the candidate can reach. The second tracks agreement on the candidate. */
struct s_session_peer_map
{
	s_session_member_header previous_host;
	s_session_member_header proposed_host;
	long membership_version;
	long host_member_index;
	long host_bandwidth_estimate;
	long machine_count;
	s_session_machine machines[16];
	dword reachable_mask;
	dword connected_mask;
};

static inline s_session_member_header *session_get_member_header(c_network_game_session *session, long member_index)
{
	return (s_session_member_header *)session->members[member_index].words;
}

static __forceinline void session_machine_copy_from_member(s_session_machine *destination, const s_session_member_header *member)
{
 memcpy(destination, &member->address, sizeof(*destination));
}

// The first proposal names this machine as host and puts it in slot zero of its own map.
// @retail 0x62b70
long network_session_build_peer_map(c_network_game_session *session, s_session_peer_map *map)
{
	memset(map, 0, sizeof(s_session_peer_map));
	map->previous_host = *(s_session_member_header *)session->members[session->host_member_index].words;
	map->proposed_host = *(s_session_member_header *)session->members[session->local_member_index].words;
	map->membership_version = session->membership_version;
	map->host_member_index = session->local_member_index;
	map->host_bandwidth_estimate = session->members[session->local_member_index].bandwidth_estimate;
	session_machine_copy_from_member(&map->machines[0], session_get_member_header(session, session->local_member_index));
	map->machine_count = 1;
	map->reachable_mask = 1;
	map->connected_mask = 1;
	return session->local_member_index;
}

// The timeout is in milliseconds. A reservation with a timeout of NONE never expires.
// @retail 0x62de0
void network_session_expire_reservations(c_network_game_session *session)
{
	s_network_session_reservation *reservations = session->reservations;
	for (s_network_session_reservation *reservation = reservations; reservation < reservations + 16; reservation++)
	{
		if (reservation->active && reservation->timeout != NONE)
		{
			if ((dword)network_clock_elapsed(reservation->time) > (dword)reservation->timeout)
				reservation->active = false;
		}
	}
}

// Joined players already count against the limit, so only unfilled reservations cost extra slots.
// @retail 0x62e30
long network_session_get_open_slot_count(c_network_game_session *session)
{
	long pending = 0;
	s_network_session_reservation *reservations = session->reservations;
	for (s_network_session_reservation *reservation = reservations; reservation < reservations + 16; reservation++)
	{
		if (reservation->active && !reservation->joined)
			pending++;
	}
	return session->max_player_count - session->player_count - pending;
}

__declspec(noinline) long network_session_cancel_reservations(c_network_game_session *session, const s_session_id *id);

// The host cancels all reservations under the same party session ID and returns the number released.
// @retail 0x62fa0
long network_session_cancel_reservations(c_network_game_session *session, const s_session_id *id)
{
	long count = 0;
	s_network_session_reservation *reservations = session->reservations;
	for (s_network_session_reservation *reservation = reservations; reservation < reservations + 16; reservation++)
	{
		if (reservation->active && !memcmp(id, reservation->id, sizeof(s_session_id)))
		{
			reservation->active = false;
			count++;
		}
	}
	return count;
}

// @retail 0x63ba0
long session_peer_map_find_machine(s_session_peer_map *map, const s_session_member_header *member)
{
	long result = NONE;
	s_session_machine address = member->address;
	for (long i = 0; i < map->machine_count; i++)
	{
		if (!memcmp(&address, &map->machines[i], sizeof(s_session_machine)))
			result = i;
	}
	return result;
}

static inline long session_peer_map_add_machine(s_session_peer_map *map, const s_session_member_header *member)
{
	long index = NONE;
	if ((dword)map->machine_count < 16)
	{
		index = map->machine_count++;
		map->machines[index] = member->address;
	}
	return index;
}

// @retail 0x63c00
long session_peer_map_add_reachable(s_session_peer_map *map, const s_session_member_header *member)
{
	long index = session_peer_map_find_machine(map, member);
	if (index == NONE)
		index = session_peer_map_add_machine(map, member);
	if (index != NONE)
		map->reachable_mask |= (dword)1 << index;
	return index;
}

// @retail 0x63c50
long session_peer_map_add_connected(s_session_peer_map *map, const s_session_member_header *member)
{
	long index = session_peer_map_find_machine(map, member);
	if (index == NONE)
		index = session_peer_map_add_machine(map, member);
	if (index != NONE)
		map->connected_mask |= (dword)1 << index;
	return index;
}

// @retail 0x63ca0
inline long count_bits(dword value)
{
	value = ((value >> 1) & 0x55555555) + (value & 0x55555555);
	value = ((value >> 2) & 0x33333333) + (value & 0x33333333);
	value = ((value >> 4) & 0x0f0f0f0f) + (value & 0x0f0f0f0f);
	value = ((value >> 8) & 0x00ff00ff) + (value & 0x00ff00ff);
	return (value >> 16) + (value & 0xffff);
}

/* The 0x308-byte matchmaking summary groups players by machine and records when each machine joined. */
struct s_session_summary
{
	long machine_count;
	s_session_id machine_ids[16];
	XUID machine_users[16];
	long machine_times[16];
	long player_count;
	XUID player_users[16];
	long hopper_levels[16];
	long hopper_ratings[16];
	long machine_indices[16];

	bool remove_machine(s_session_id *id);
};

// The second argument points to a user ID. The result is the player's summary index or NONE.
// @retail 0x63190
long __stdcall session_summary_find_player(void *p, long a)
{
	s_session_summary *summary = (s_session_summary *)p;
	const XUID *user = (const XUID *)a;
	long result = NONE;
	for (long i = 0; i < summary->player_count && result == NONE; i++)
	{
		if (!memcmp(&summary->player_users[i], user, sizeof(XUID)))
			result = i;
	}
	return result;
}

// Matchmaking uses the highest level on this machine to calculate the lowest compatible level.
// @retail 0x631f0
long session_summary_get_machine_highest_value(s_session_summary *summary, long machine_index)
{
	long result = NONE;
	for (long i = 0; i < summary->player_count; i++)
	{
		if (summary->machine_indices[i] == machine_index && result <= summary->hopper_levels[i])
			result = summary->hopper_levels[i];
	}
	return result;
}

// @retail 0x63280
long session_summary_find_machine_user(s_session_summary *summary, const XUID *user)
{
	long result = NONE;
	for (long i = 0; i < summary->machine_count && result == NONE; i++)
	{
		if (!memcmp(&summary->machine_users[i], user, sizeof(XUID)))
			result = i;
	}
	return result;
}

// The second argument points to a session ID. The result is the machine's summary index or NONE.
// @retail 0x632e0
long __stdcall session_summary_find_machine(void *p, void *q)
{
	s_session_summary *summary = (s_session_summary *)p;
	const s_session_id *id = (const s_session_id *)q;
	long result = NONE;
	for (long i = 0; i < summary->machine_count && result == NONE; i++)
	{
		if (!memcmp(&summary->machine_ids[i], id, sizeof(s_session_id)))
			result = i;
	}
	return result;
}

// Each player must belong to a listed machine. Levels fit in 7 bits and ratings in 30 bits.
// Either value can also be NONE, which the encoder represents with a clear presence bit.
// @retail 0x63340
bool session_summary_valid(const s_session_summary *summary)
{
	long machine_count = summary->machine_count;
	bool valid = machine_count >= 0 && machine_count <= 16 && summary->player_count >= 0 && summary->player_count <= 16;
	for (long i = 0; i < summary->player_count && valid; i++)
	{
		valid = summary->machine_indices[i] >= 0 && summary->machine_indices[i] < machine_count &&
			(summary->hopper_levels[i] == NONE || summary->hopper_levels[i] >= 0 && summary->hopper_levels[i] <= 0x7f) &&
			(summary->hopper_ratings[i] == NONE || summary->hopper_ratings[i] >= 0 && summary->hopper_ratings[i] <= 0x3fffffff);
	}
	return valid;
}

// A single player already in the summary rules out adding the whole group.
// @retail 0x63510
bool session_summary_has_any_player(void *p, void *a, long x)
{
	XUID *users = (XUID *)a;
	bool found = false;
	for (long i = 0; i < x && !found; i++)
	{
		if (session_summary_find_player(p, (long)&users[i]) != NONE)
			found = true;
	}
	return found;
}

// @retail 0x601e0
void network_session_remove_player_and_update(c_network_game_session *session, long player_index)
{
	network_session_remove_player(session, player_index);
	session->membership_version++;
	session->membership_change_count++;
}

// State 5 is normal hosting. A peer taking over as host starts with fresh limits
// and waits for every member with a channel to confirm the current mode.
// @retail 0x61390
void network_session_enter_state_5(c_network_game_session *session)
{
	long state = session->state;
	if (!SESSION_STATE_IS_HOSTING(state))
	{
		volatile long unused_state = state;
		bool any = false;
		network_session_reset_membership(session, true);
		for (long i = 0; i < session->member_count; i++)
		{
			bool flag = session->member_states[i].has_channel;
			session->member_states[i].owes_mode_ack = flag;
			if (flag)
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
	memset(&session->state_payload, 0, 0x1f8);
	session->state = 5;
}

/* State 9 uses 0x118 bytes of the shared state block for the host election. */
struct s_session_state_9_data
{
	long time;
	long unknown04;
	long selection_time;
	long selected_host_index;
	s_session_peer_map map;
	dword pending_member_mask;
	dword failed_member_mask;
	__int64 unknownd8;
	byte unknowne0[0x118 - 0xe0];
};

// The election starts with the local proposal. The two masks become the pending and failed
// member sets in network_session_update_election.
// @retail 0x616e0
void network_session_enter_state_9(c_network_game_session *session)
{
	s_session_state_9_data data;
	memset(&data, 0, sizeof(data));
	data.time = network_clock_now();
	data.selected_host_index = network_session_build_peer_map(session, &data.map);
	data.selection_time = network_clock_now();
	data.pending_member_mask = 1 << session->local_member_index;
	data.failed_member_mask = 1 << session->host_member_index;
	network_session_reset_refusals_and_clock(session);
	memset(&session->state_payload, 0, 0x1f8);
	memcpy(&session->state_payload, &data, sizeof(data));
	session->state = 9;
}

// Removing a machine drops all its players and shifts later machine indices down by one.
// The rebuilt summary keeps the remaining machine IDs and times but clears their user IDs.
// @retail 0x633c0
bool s_session_summary::remove_machine(s_session_id *id)
{
	long machine_index = session_summary_find_machine(this, id);
	if (machine_index != NONE)
	{
	s_session_summary old = *this;
	memset(this, 0, sizeof(s_session_summary));
	machine_count = 0;
	for (long i = 0; i < old.machine_count; i++)
	{
		if (i != machine_index)
		{
			machine_ids[machine_count] = old.machine_ids[i];
			machine_times[machine_count] = old.machine_times[i];
			machine_count++;
		}
	}
	player_count = 0;
	for (long j = 0; j < old.player_count; j++)
	{
		long machine = old.machine_indices[j];
		if (machine != machine_index)
		{
			long new_machine = machine > machine_index ? machine - 1 : machine;
			player_users[player_count] = old.player_users[j];
			hopper_levels[player_count] = old.hopper_levels[j];
			hopper_ratings[player_count] = old.hopper_ratings[j];
			machine_indices[player_count] = new_machine;
			player_count++;
		}
	}
	return true;
	}
	return false;
}

// The machine and all its players must fit and be new to the summary.
// The last two arrays supply the players' ratings and levels, in that order.
// @retail 0x63550
bool session_summary_add_machine(s_session_summary *summary, s_session_id *id, const XUID *machine_user, long player_count, XUID *players, const long *values288, const long *values248)
{
    bool added = false;
	if (summary->player_count + player_count > 16 || summary->machine_count >= 16)
		goto done;
	if (session_summary_find_machine(summary, id) != NONE || session_summary_has_any_player(summary, players, player_count))
		goto done;

	for (long i = 0; i < player_count; i++)
	{
		summary->player_users[summary->player_count] = players[i];
		summary->hopper_levels[summary->player_count] = values248[i];
		summary->hopper_ratings[summary->player_count] = values288[i];
		summary->machine_indices[summary->player_count] = summary->machine_count;
		summary->player_count++;
	}
	summary->machine_ids[summary->machine_count] = *id;
	summary->machine_users[summary->machine_count] = *machine_user;
	summary->machine_times[summary->machine_count] = network_clock_now();
	summary->machine_count++;
    added = true;
done:
    return added;
}

static inline bool session_peer_map_is_reachable(s_session_peer_map *map, const s_session_member_header *member)
{
	bool result = false;
	long index = session_peer_map_find_machine(map, member);
	if (index != NONE)
		result = TEST_FIELD_BIT(map->reachable_mask & (1 << index));
	return result;
}

// An exchange between two peers adds evidence of reachability only if one is the proposed host.
// The result is true when the other peer gains a bit in the map.
// @retail 0x62c20
bool session_peer_map_update_reachable(s_session_member_header *a, s_session_peer_map *map, s_session_member_header *b)
{
	bool result = false;
	s_session_peer_map * volatile *map_pointer = &map;
	s_session_peer_map *local_map = *map_pointer;
	s_session_member_header *other;
	if (!memcmp(&local_map->proposed_host, a, sizeof(s_session_member_header)))
		other = b;
	else if (!memcmp(&local_map->proposed_host, b, sizeof(s_session_member_header)))
		other = a;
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

static inline bool session_peer_map_is_connected(s_session_peer_map *map, const s_session_member_header *member)
{
	bool result = false;
	long index = session_peer_map_find_machine(map, member);
	if (index != NONE)
		result = TEST_FIELD_BIT(map->connected_mask & (1 << index));
	return result;
}

// Peers use changes in agreement on the proposed host to restart the election's stability timer.
// Adding a new connection reports success even when the machine list is full and cannot record it.
// @retail 0x62ca0
bool session_peer_map_set_connected(s_session_peer_map *map, const s_session_member_header *member, bool connected)
{
	bool is_connected = session_peer_map_is_connected(map, member);
	long index;
	if (connected)
	{
		if (is_connected)
			return false;
		session_peer_map_add_connected(map, member);
		return true;
	}
	if (is_connected)
	{
		index = session_peer_map_find_machine(map, member);
		if (index != NONE)
			map->connected_mask &= ~(1 << index);
		return true;
	}
	return false;
}

static inline void wide_string_copy_bounded(wchar_t *dest, const wchar_t *source, long count)
{
	wcsncpy(dest, source, count - 1);
	dest[count - 1] = 0;
}

// The caller clears the update first. The host includes every group for a new member
// and only changed groups for an existing one. The argument order matches the original's code.
// @retail 0x602b0
void session_parameters_build_update(const s_session_parameters *parameters, const s_session_parameters *old_parameters, s_session_parameters_update *update)
{
	if (!old_parameters || wcsncmp(parameters->name, old_parameters->name, 16) || wcsncmp(parameters->description, old_parameters->description, 32))
	{
		update->name_changed = true;
		wide_string_copy_bounded(update->name, parameters->name, 16);
		wide_string_copy_bounded(update->description, parameters->description, 32);
	}
	if (!old_parameters || parameters->map_load_status != old_parameters->map_load_status || parameters->map_load_percent != old_parameters->map_load_percent)
	{
		update->map_status_changed = true;
		update->map_load_status = parameters->map_load_status;
		update->map_load_percent = parameters->map_load_percent;
	}
	if (!old_parameters || parameters->downstream_bandwidth != old_parameters->downstream_bandwidth || parameters->estimated_bandwidth != old_parameters->estimated_bandwidth || parameters->address_translation_mode != old_parameters->address_translation_mode || memcmp(parameters->member_latency, old_parameters->member_latency, sizeof(parameters->member_latency)))
	{
		update->network_quality_changed = true;
		update->downstream_bandwidth = parameters->downstream_bandwidth;
		update->estimated_bandwidth = parameters->estimated_bandwidth;
		update->address_translation_mode = parameters->address_translation_mode;
		memcpy(update->member_latency, parameters->member_latency, sizeof(update->member_latency));
	}
	if (!old_parameters || memcmp(parameters->hopper_map_status, old_parameters->hopper_map_status, sizeof(parameters->hopper_map_status)))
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

// The stream gives each machine an optional user ID. Every player has an ID and a machine index.
// @retail 0x63690
void __stdcall session_summary_encode(void *part, s_bitstream *stream)
{
	s_session_summary *summary = (s_session_summary *)part;

	stream_write_checked(stream, summary->machine_count, 5);
	for (long i = 0; i < summary->machine_count; i++)
	{
		bitstream_write_buffer(stream, &summary->machine_ids[i], 64);
		bool has_user = memcmp(&summary->machine_users[i], g_network_empty_identifier, sizeof(XUID)) != 0;
		stream_write_bit(stream, has_user);
		if (has_user)
			bitstream_write_buffer(stream, &summary->machine_users[i], 96);
		bitstream_write_buffer(stream, &summary->machine_times[i], 32);
	}

	stream_write_checked(stream, summary->player_count, 5);
	for (long j = 0; j < summary->player_count; j++)
	{
		bitstream_write_buffer(stream, &summary->player_users[j], 96);
		stream_write_checked(stream, summary->machine_indices[j], 5);
		stream_write_bit(stream, summary->hopper_levels[j] != NONE);
		if (summary->hopper_levels[j] != NONE)
			stream_write_checked(stream, summary->hopper_levels[j], 7);
		stream_write_bit(stream, summary->hopper_ratings[j] != NONE);
		if (summary->hopper_ratings[j] != NONE)
			stream_write_checked(stream, summary->hopper_ratings[j], 30);
	}
}

// A missing machine user ID becomes zero. Missing player levels and ratings become NONE.
// The result reports whether the decoded summary passes the membership and range checks.
// @retail 0x63980
byte session_summary_decode(s_bitstream *stream, void *part)
{
	s_session_summary *summary = (s_session_summary *)part;

	summary->machine_count = bitstream_read_number(stream, 5);
	for (long i = 0; i < summary->machine_count; i++)
	{
		bitstream_read_buffer(stream, &summary->machine_ids[i], 64);
		if (stream_read_bit(stream))
			bitstream_read_buffer(stream, &summary->machine_users[i], 96);
		else
			memset(&summary->machine_users[i], 0, sizeof(XUID));
		bitstream_read_buffer(stream, &summary->machine_times[i], 32);
	}

	summary->player_count = bitstream_read_number(stream, 5);
	for (long j = 0; j < summary->player_count; j++)
	{
		bitstream_read_buffer(stream, &summary->player_users[j], 96);
		summary->machine_indices[j] = bitstream_read_number(stream, 5);
		if (stream_read_bit(stream))
			summary->hopper_levels[j] = bitstream_read_number(stream, 7);
		else
			summary->hopper_levels[j] = NONE;
		if (stream_read_bit(stream))
			summary->hopper_ratings[j] = bitstream_read_number(stream, 30);
		else
			summary->hopper_ratings[j] = NONE;
	}
	return session_summary_valid(summary) != 0;
}

#define SUMMARY_MAX(a, b) ((a) > (b) ? (a) : (b))

// For a nonzero playlist index, a player's level can rise to the lowest level that
// can match the highest level on the same machine. An unknown level stays unknown.
// @retail 0x63220
long session_summary_get_player_value(s_session_summary *summary, long player_index, long variant_index)
{
	long value = summary->hopper_levels[player_index];
	long result = value;
	if (value != NONE)
	{
		s_matchmaking_hopper *variant = matchmaking_hopper_get(variant_index);
		if (variant_index)
		{
			long highest = session_summary_get_machine_highest_value(summary, summary->machine_indices[player_index]);
			if (highest != NONE)
				result = SUMMARY_MAX(value, matchmaking_hopper_lowest_matched_rating(highest, variant));
		}
	}
	return result;
}

// The host matches machines by identity so that moving a member preserves its players.
// With no previous list, the update introduces every member and player and names the leader.
// @retail 0x60400
void __stdcall network_session_build_membership_update(c_network_game_session *session, const byte *current_data, const byte *previous_data, byte *update_data)
{
 const s_membership_update_snapshot *current = (const s_membership_update_snapshot *)current_data;
 const s_membership_update_snapshot *previous = (const s_membership_update_snapshot *)previous_data;
 s_membership_update *update = (s_membership_update *)update_data;
 memset(update, 0, 0x489c);
 memcpy(update, &session->session_id_low, 8);
 update->update_version = current->version;
 update->base_version = !previous ? NONE : previous->version;
 long old_to_new[16];
 long new_to_old[16];
 memset(old_to_new, NONE, sizeof(old_to_new));
 memset(new_to_old, NONE, sizeof(new_to_old));
 if (previous)
 {
  for (long i = 0; i < previous->member_count; i++)
   for (long j = 0; j < current->member_count; j++)
    if (!memcmp(previous_data + 0xc + i * 0x10c, current_data + 0xc + j * 0x10c, 0x24))
    {
     old_to_new[i] = j;
     new_to_old[j] = i;
    }
  for (long i = 0; i < previous->member_count; i++)
  {
   if (old_to_new[i] == NONE)
   {
    s_membership_member_change *entry = &update->member_changes[update->member_change_count++];
    entry->previous_member_index = (short)i;
    entry->new_member_index = NONE;
    memcpy((byte *)entry + 4, previous_data + 0xc + i * 0x10c, 0x24);
    entry->has_property_update_byte = false;
   }
  }
 }
 for (long i = 0; i < current->member_count; i++)
 {
  const byte *member = current_data + 0xc + i * 0x10c;
  long *old_index = &new_to_old[i];
  if ((*old_index) == NONE)
  {
   s_membership_member_change *entry = (s_membership_member_change *)(update_data + 0x14 + (update->member_change_count)++ * 0x104);
   entry->previous_member_index = NONE;
   entry->new_member_index = (short)i;
   memcpy((byte *)entry + 4, member, 0x24);
   entry->has_property_update_byte = true;
   entry->has_valid_properties_byte = member[0x24];
   session_parameters_build_update((const s_session_parameters *)(member + 0x28), 0,
    &entry->properties);
  }
  else
  {
   bool changed = false;
   const byte *old_member = previous_data + 0xc + (*old_index) * 0x10c;
   if (member[0x24] != old_member[0x24] || memcmp(member + 0x28, old_member + 0x28, 0xc8))
    changed = true;
   if (changed || i != (*old_index))
   {
    s_membership_member_change *entry = (s_membership_member_change *)(update_data + 0x14 + (update->member_change_count)++ * 0x104);
    entry->previous_member_index = (short)(*old_index);
    entry->new_member_index = (short)i;
    memcpy((byte *)entry + 4, member, 0x24);
    if (changed)
    {
     entry->has_property_update_byte = true;
     entry->has_valid_properties_byte = member[0x24];
     session_parameters_build_update((const s_session_parameters *)(member + 0x28), (const s_session_parameters *)(old_member + 0x28),
      &entry->properties);
    }
   }
  }
 }
 // Removing a machine also removes its players. Only surviving machines need explicit removals.
 dword retained = 0;
 if (previous)
 {
  for (long i = 0; i < 16; i++)
  {
   dword bit = 1 << i;
   if (previous->player_mask & bit)
   {
    const s_network_session_player *player = (const s_network_session_player *)(current_data + 0x10d4 + i * 0x13c);
    const s_network_session_player *old_player = &previous->players[i];
    if ((current->player_mask & bit) && !memcmp(player, old_player, 12) &&
     old_to_new[old_player->member_index] != NONE && player->member_index == old_to_new[old_player->member_index] &&
     player->slot == old_player->slot)
     retained |= bit;
    else if (old_to_new[old_player->member_index] != NONE)
    {
     s_membership_player_change *entry = &update->player_changes[update->player_change_count++];
     entry->player_index = (short)i;
     entry->kind = 0;
    }
   }
  }
 }
 // Player changes use 0 for removal, 1 for addition and 2 for new properties in the same slot.
 for (long i = 0; i < 16; i++)
 {
  if (current->player_mask & (1 << i))
  {
   const s_network_session_player *player = (const s_network_session_player *)(current_data + 0x10d4 + i * 0x13c);
   const s_network_session_player *old_player = 0;
   if (retained & (1 << i))
    old_player = (const s_network_session_player *)(previous_data + 0x10d4 + i * 0x13c);
   if (old_player && player->controller_index == old_player->controller_index &&
    !memcmp(player->requested_properties, old_player->requested_properties, 0x90) && !memcmp(player->assigned_properties, old_player->assigned_properties, 0x90) &&
    player->voice_flags == old_player->voice_flags)
    continue;
   s_membership_player_change *entry = (s_membership_player_change *)(update_data + 0x2094 + (update->player_change_count)++ * 0x140);
   entry->player_index = (short)i;
   if (!old_player)
   {
    entry->kind = 1;
    memcpy((byte *)entry + 4, player, 12);
    entry->member_index = player->member_index_low;
    entry->local_user_index = player->slot_low;
   }
   else entry->kind = 2;
   if (player->controller_index == NONE)
    entry->has_property_update = false;
   else
   {
    entry->has_property_update = true;
    memcpy(&entry->controller_index, &player->controller_index, 4);
    memcpy(entry->requested_properties, player->requested_properties, 0x90);
    memcpy(entry->assigned_properties, player->assigned_properties, 0x90);
    memcpy(&entry->voice_flags, &player->voice_flags, 4);
   }
  }
 }
 if (!previous || current->leader_index != previous->leader_index)
 {
  update->has_leader_byte = true;
  memcpy(&update->leader_index, &current->leader_index, 4);
 }
}
