// @flags /O2 /Gr
/* NETWORK_SESSION_MEMBERSHIP.CPP: the players, members and reservations of a
   network session */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "globals.h"
#include "network_session_records.h"
#include "bitstream.h"

/* the reservation search (network_session_reservation_find.cpp) */
struct s_reservation;
struct s_reservation_session;
bool network_session_find_reservation(s_reservation_session *session, const void *identity, s_reservation **reservation_out);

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

#define SESSION_STATE_IS_HOSTING(state) ((state) == 5 || (state) == 6 || (state) == 7 || (state) == 8)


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
	 volatile long local_0 = state;
	 return;
	}
	
	{
		s_network_session_reservation *reservation = 0;
		if (session_find_reservation(session, player, &reservation))
			reservation->joined = true;
	}
}

PRIVATE __forceinline bool session_state_is_hosting(long arg_0)
{
	if (arg_0 == 5 || arg_0 == 6 || arg_0 == 7 || arg_0 == 8)
		return true;
	volatile long local_0 = arg_0;
	return false;
}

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

// @retail 0x616b0
void network_session_disconnect(c_network_game_session *session, long reason)
{
	network_session_enter_state_with_data(session, 10, &reason, sizeof(reason));
}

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

// @retail 0x62b40
void network_session_reset_7620(c_network_game_session *session)
{
	session->user_reset_count++;
	memset(session->refused_players, 0, sizeof(session->refused_players));
	session->last_sync_reply_time = NONE;
	session->last_sync_request_time = NONE;
}

/* the first 0x24 bytes of a member record: its machine's address at +0xa */
struct s_session_member_header
{
	byte unknown00[0xa];
	s_session_machine address;
	byte unknown10[0x24 - 0x10];
};

/* the machines a member can reach (0xc0 bytes) */
struct s_session_peer_map
{
	s_session_member_header local_member;
	s_session_member_header host_member;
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

static __forceinline void session_machine_copy_from_member(s_session_machine *arg_0, const s_session_member_header *arg_1)
{
 memcpy(arg_0, &arg_1->address, sizeof(*arg_0));
}

// @retail 0x62b70
long network_session_build_peer_map(c_network_game_session *session, s_session_peer_map *map)
{
	memset(map, 0, sizeof(s_session_peer_map));
	map->local_member = *(s_session_member_header *)session->members[session->member_index].words;
	map->host_member = *(s_session_member_header *)session->members[session->current_member].words;
	map->membership_version = session->membership_version;
	map->host_member_index = session->current_member;
	map->host_bandwidth_estimate = session->members[session->current_member].bandwidth_estimate;
	session_machine_copy_from_member(&map->machines[0], session_get_member_header(session, session->current_member));
	map->machine_count = 1;
	map->reachable_mask = 1;
	map->connected_mask = 1;
	return session->current_member;
}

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

/* a summary of a session's machines and players (unknown layout past +0x308) */
struct s_session_summary
{
	long machine_count;
	s_session_id machine_ids[16];
	XUID machine_users[16];
	long machine_times[16];
	long player_count;
	XUID player_users[16];
	long player_levels[16];
	long player_ratings[16];
	long player_machines[16];

	bool remove_machine(s_session_id *id);
};

// Finds the player with this user id in the summary, or -1.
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

// @retail 0x631f0
long session_summary_get_machine_highest_value(s_session_summary *summary, long machine_index)
{
	long result = NONE;
	for (long i = 0; i < summary->player_count; i++)
	{
		if (summary->player_machines[i] == machine_index && result <= summary->player_levels[i])
			result = summary->player_levels[i];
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

// Finds the machine with this id in the summary, or -1.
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

// @retail 0x63340
bool session_summary_valid(const s_session_summary *summary)
{
	long machine_count = summary->machine_count;
	bool valid = machine_count >= 0 && machine_count <= 16 && summary->player_count >= 0 && summary->player_count <= 16;
	for (long i = 0; i < summary->player_count && valid; i++)
	{
		valid = summary->player_machines[i] >= 0 && summary->player_machines[i] < machine_count &&
			(summary->player_levels[i] == NONE || summary->player_levels[i] >= 0 && summary->player_levels[i] <= 0x7f) &&
			(summary->player_ratings[i] == NONE || summary->player_ratings[i] >= 0 && summary->player_ratings[i] <= 0x3fffffff);
	}
	return valid;
}

// Returns whether the summary already holds any of the given players.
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

// @retail 0x61390
void network_session_enter_state_5(c_network_game_session *session)
{
	long state = session->state;
	if (!SESSION_STATE_IS_HOSTING(state))
	{
		volatile long local_0 = state;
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
			session->value7660 = session->type;
			session->is_awaiting_mode_acks = true;
			session->mode_ack_start_time = network_clock_now();
		}
		session->member_index = session->current_member;
	}
	memset(&session->state_payload, 0, 0x1f8);
	session->state = 5;
}

/* the data of state 9 (0x118 bytes at +0x7420) */
struct s_session_state_9_data
{
	long time;
	long unknown04;
	long selection_time;
	long host_member_index;
	s_session_peer_map map;
	dword host_mask;
	dword local_mask;
	__int64 unknownd8;
	byte unknowne0[0x118 - 0xe0];
};

// @retail 0x616e0
void network_session_enter_state_9(c_network_game_session *session)
{
	s_session_state_9_data data;
	memset(&data, 0, sizeof(data));
	data.time = network_clock_now();
	data.host_member_index = network_session_build_peer_map(session, &data.map);
	data.selection_time = network_clock_now();
	data.host_mask = 1 << session->current_member;
	data.local_mask = 1 << session->member_index;
	network_session_reset_7620(session);
	memset(&session->state_payload, 0, 0x1f8);
	memcpy(&session->state_payload, &data, sizeof(data));
	session->state = 9;
}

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
		long machine = old.player_machines[j];
		if (machine != machine_index)
		{
			long new_machine = machine > machine_index ? machine - 1 : machine;
			player_users[player_count] = old.player_users[j];
			player_levels[player_count] = old.player_levels[j];
			player_ratings[player_count] = old.player_ratings[j];
			player_machines[player_count] = new_machine;
			player_count++;
		}
	}
	return true;
	}
	return false;
}

// @retail 0x63550
bool session_summary_add_machine(s_session_summary *summary, s_session_id *id, const XUID *machine_user, long player_count, XUID *players, const long *values288, const long *values248)
{
    bool local_0 = false;
	if (summary->player_count + player_count > 16 || summary->machine_count >= 16)
		goto local_1;
	if (session_summary_find_machine(summary, id) != NONE || session_summary_has_any_player(summary, players, player_count))
		goto local_1;

	for (long i = 0; i < player_count; i++)
	{
		summary->player_users[summary->player_count] = players[i];
		summary->player_levels[summary->player_count] = values248[i];
		summary->player_ratings[summary->player_count] = values288[i];
		summary->player_machines[summary->player_count] = summary->machine_count;
		summary->player_count++;
	}
	summary->machine_ids[summary->machine_count] = *id;
	summary->machine_users[summary->machine_count] = *machine_user;
	summary->machine_times[summary->machine_count] = network_clock_now();
	summary->machine_count++;
    local_0 = true;
local_1:
    return local_0;
}

static inline bool session_peer_map_is_reachable(s_session_peer_map *map, const s_session_member_header *member)
{
	bool result = false;
	long index = session_peer_map_find_machine(map, member);
	if (index != NONE)
		result = TEST_FIELD_BIT(map->reachable_mask & (1 << index));
	return result;
}

// @retail 0x62c20
bool session_peer_map_update_reachable(s_session_member_header *a, s_session_peer_map *map, s_session_member_header *b)
{
	bool result = false;
	s_session_peer_map * volatile *map_pointer = &map;
	s_session_peer_map *local_map = *map_pointer;
	s_session_member_header *other;
	if (!memcmp(&local_map->host_member, a, sizeof(s_session_member_header)))
		other = b;
	else if (!memcmp(&local_map->host_member, b, sizeof(s_session_member_header)))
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

/* the update that carries the session parameters that changed
   (s_session_parameters is in network_session_records.h) */


static inline void wide_string_copy_bounded(wchar_t *dest, const wchar_t *source, long count)
{
	wcsncpy(dest, source, count - 1);
	dest[count - 1] = 0;
}

// the update is declared last: retail's call sets its register argument before computing the pushes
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
		update->unknown60_changed = true;
		update->map_load_status = parameters->map_load_status;
		update->map_load_percent = parameters->map_load_percent;
	}
	if (!old_parameters || parameters->downstream_bandwidth != old_parameters->downstream_bandwidth || parameters->estimated_bandwidth != old_parameters->estimated_bandwidth || parameters->address_translation_mode != old_parameters->address_translation_mode || memcmp(parameters->member_latency, old_parameters->member_latency, sizeof(parameters->member_latency)))
	{
		update->unknown68_changed = true;
		update->downstream_bandwidth = parameters->downstream_bandwidth;
		update->estimated_bandwidth = parameters->estimated_bandwidth;
		update->address_translation_mode = parameters->address_translation_mode;
		memcpy(update->member_latency, parameters->member_latency, sizeof(update->member_latency));
	}
	if (!old_parameters || memcmp(parameters->hopper_map_status, old_parameters->hopper_map_status, sizeof(parameters->hopper_map_status)))
	{
		update->unknown84_changed = true;
		memcpy(update->hopper_map_status, parameters->hopper_map_status, sizeof(update->hopper_map_status));
	}
	if (!old_parameters || parameters->online_round_status != old_parameters->online_round_status)
	{
		update->unknownc4_changed = true;
		update->online_round_status = parameters->online_round_status;
	}
}

// Writes the summary's machines and players to a bit stream.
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
		stream_write_checked(stream, summary->player_machines[j], 5);
		stream_write_bit(stream, summary->player_levels[j] != NONE);
		if (summary->player_levels[j] != NONE)
			stream_write_checked(stream, summary->player_levels[j], 7);
		stream_write_bit(stream, summary->player_ratings[j] != NONE);
		if (summary->player_ratings[j] != NONE)
			stream_write_checked(stream, summary->player_ratings[j], 30);
	}
}

// Reads a summary's machines and players from a bit stream and returns whether it is valid.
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
		summary->player_machines[j] = bitstream_read_number(stream, 5);
		if (stream_read_bit(stream))
			summary->player_levels[j] = bitstream_read_number(stream, 7);
		else
			summary->player_levels[j] = NONE;
		if (stream_read_bit(stream))
			summary->player_ratings[j] = bitstream_read_number(stream, 30);
		else
			summary->player_ratings[j] = NONE;
	}
	return session_summary_valid(summary) != 0;
}

struct s_surface_description;
s_surface_description *matchmaking_hopper_get(long index);
long matchmaking_hopper_lowest_matched_rating(long count, s_surface_description *p);

#define SUMMARY_MAX(a, b) ((a) > (b) ? (a) : (b))

// @retail 0x63220
long session_summary_get_player_value(s_session_summary *summary, long player_index, long variant_index)
{
	long value = summary->player_levels[player_index];
	long result = value;
	if (value != NONE)
	{
		s_surface_description *variant = matchmaking_hopper_get(variant_index);
		if (variant_index)
		{
			long highest = session_summary_get_machine_highest_value(summary, summary->player_machines[player_index]);
			if (highest != NONE)
				result = SUMMARY_MAX(value, matchmaking_hopper_lowest_matched_rating(highest, variant));
		}
	}
	return result;
}

// Fills in an update with the members and players added, moved, changed or gone since the previous list.
// @retail 0x60400
void __stdcall network_session_build_membership_update(c_network_game_session *session, const byte *current, const byte *previous, byte *update)
{
 memset(update, 0, 0x489c);
 memcpy(update, &session->session_id_low, 8);
 *(long *)(update + 8) = *(const long *)current;
 *(long *)(update + 0xc) = !previous ? NONE : *(const long *)previous;
 long old_to_new[16];
 long new_to_old[16];
 memset(old_to_new, NONE, sizeof(old_to_new));
 memset(new_to_old, NONE, sizeof(new_to_old));
 if (previous)
 {
  for (long i = 0; i < *(const long *)(previous + 8); i++)
   for (long j = 0; j < *(const long *)(current + 8); j++)
    if (!memcmp(previous + 0xc + i * 0x10c, current + 0xc + j * 0x10c, 0x24))
    {
     old_to_new[i] = j;
     new_to_old[j] = i;
    }
  for (long i = 0; i < *(const long *)(previous + 8); i++)
  {
   if (old_to_new[i] == NONE)
   {
    byte *entry = update + 0x14 + (*(short *)(update + 0x10))++ * 0x104;
    *(short *)entry = (short)i;
    *(short *)(entry + 2) = NONE;
    memcpy(entry + 4, previous + 0xc + i * 0x10c, 0x24);
    entry[0x28] = false;
   }
  }
 }
 for (long i = 0; i < *(const long *)(current + 8); i++)
 {
  const byte *member = current + 0xc + i * 0x10c;
  long *local_0 = &new_to_old[i];
  if ((*local_0) == NONE)
  {
   byte *entry = update + 0x14 + (*(short *)(update + 0x10))++ * 0x104;
   *(short *)entry = NONE;
   *(short *)(entry + 2) = (short)i;
   memcpy(entry + 4, member, 0x24);
   entry[0x28] = true;
   entry[0x29] = member[0x24];
   session_parameters_build_update((const s_session_parameters *)(member + 0x28), 0,
    (s_session_parameters_update *)(entry + 0x2c));
  }
  else
  {
   bool changed = false;
   const byte *old_member = previous + 0xc + (*local_0) * 0x10c;
   if (member[0x24] != old_member[0x24] || memcmp(member + 0x28, old_member + 0x28, 0xc8))
    changed = true;
   if (changed || i != (*local_0))
   {
    byte *entry = update + 0x14 + (*(short *)(update + 0x10))++ * 0x104;
    *(short *)entry = (short)(*local_0);
    *(short *)(entry + 2) = (short)i;
    memcpy(entry + 4, member, 0x24);
    if (changed)
    {
     entry[0x28] = true;
     entry[0x29] = member[0x24];
     session_parameters_build_update((const s_session_parameters *)(member + 0x28), (const s_session_parameters *)(old_member + 0x28),
      (s_session_parameters_update *)(entry + 0x2c));
    }
   }
  }
 }
 dword retained = 0;
 if (previous)
 {
  for (long i = 0; i < 16; i++)
  {
   dword bit = 1 << i;
   if (*(const dword *)(previous + 0x10d0) & bit)
   {
    const byte *player = current + 0x10d4 + i * 0x13c;
    const byte *old_player = previous + 0x10d4 + i * 0x13c;
    if ((*(const dword *)(current + 0x10d0) & bit) && !memcmp(player, old_player, 12) &&
     old_to_new[*(const long *)(old_player + 0xc)] != NONE && *(const long *)(player + 0xc) == old_to_new[*(const long *)(old_player + 0xc)] &&
     *(const long *)(player + 0x10) == *(const long *)(old_player + 0x10))
     retained |= bit;
    else if (old_to_new[*(const long *)(old_player + 0xc)] != NONE)
    {
     byte *entry = update + 0x2094 + (*(short *)(update + 0x12))++ * 0x140;
     *(short *)entry = (short)i;
     *(short *)(entry + 2) = 0;
    }
   }
  }
 }
 for (long i = 0; i < 16; i++)
 {
  if (*(const dword *)(current + 0x10d0) & (1 << i))
  {
   const byte *player = current + 0x10d4 + i * 0x13c;
   const byte *old_player = 0;
   if (retained & (1 << i))
    old_player = previous + 0x10d4 + i * 0x13c;
   if (old_player && *(const long *)(player + 0x14) == *(const long *)(old_player + 0x14) &&
    !memcmp(player + 0x18, old_player + 0x18, 0x90) && !memcmp(player + 0xa8, old_player + 0xa8, 0x90) &&
    *(const long *)(player + 0x138) == *(const long *)(old_player + 0x138))
    continue;
   byte *entry = update + 0x2094 + (*(short *)(update + 0x12))++ * 0x140;
   *(short *)entry = (short)i;
   if (!old_player)
   {
    *(short *)(entry + 2) = 1;
    memcpy(entry + 4, player, 12);
    *(short *)(entry + 0x10) = *(const short *)(player + 0xc);
    *(short *)(entry + 0x12) = *(const short *)(player + 0x10);
   }
   else *(short *)(entry + 2) = 2;
   if (*(const long *)(player + 0x14) == NONE)
    entry[0x14] = false;
   else
   {
    entry[0x14] = true;
    memcpy(entry + 0x18, player + 0x14, 4);
    memcpy(entry + 0x1c, player + 0x18, 0x90);
    memcpy(entry + 0xac, player + 0xa8, 0x90);
    memcpy(entry + 0x13c, player + 0x138, 4);
   }
  }
 }
 if (!previous || *(const long *)(current + 4) != *(const long *)(previous + 4))
 {
  update[0x4894] = true;
  memcpy(update + 0x4898, current + 4, 4);
 }
}
