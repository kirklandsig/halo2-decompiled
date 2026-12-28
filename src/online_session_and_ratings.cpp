// @flags /O2 /arch:SSE /Gr
/* The host advertises party and match sessions and answers probes, with which other machines measure the connection
   and ask for a description of the session. Online rounds work out how the ratings of players or clans change and
   report the results to the leaderboards. Matchmaking keeps local copies of player settings and of the statistics for
   each hopper, as the code calls a matchmaking playlist.
   Start at c_session_listing::update for the listings, online_round_update for registering and reporting a round,
   online_round_build_statistics for the ratings and matchmaking_statistics_update for the local copies. */

#include "transport_and_bandwidth.h"
#include <stddef.h>
#include <string.h>
#include <time.h>
#include "base_definitions.h"
#include "network_configuration_records.h"
#include "network_session_records.h"
#include "globals.h"
#include "xnet_key_registry.h"
#include <xtl.h>
#include <xonline.h>

#include "session_listings.h"
#include "online_tasks.h"

#include "online_session_and_ratings.h"
#include "online_matchmaking.h"
#include "matchmaking_hopper_list.h"
#include "network_session_host_and_peers.h"
#include "online_session_search.h"
#include "session_channel_observer.h"
#include "session_local_users.h"
#include "session_interface_globals.h"
#include "network_session_codecs.h"
#include "game_results_record_and_updates.h"
#include "game_results_object.h"
#include "player_configuration_checks.h"
#include "recent_players_cache.h"
#include "recent_player_records.h"
#include "player_configuration_cache_written.h"
#include "online_stats_and_rounds.h"
#include "player_slot_state.h"
#include "session_states.h"
#include "matchmaking_hopper.h"
#include "online_round_state.h"
#include "language.h"
#include "bitstream.h"
#include "pending_messages.h"
#include "game_loop.h"
#include "party_and_match_sessions.h"

enum
{
	/* milliseconds */
	k_listing_update_interval = 60000,
	k_listing_deletion_retry_interval = 3000
};

// Sets up a listing record that has nothing listed yet. owner points to the session owner, and key_index is an
// e_session_key_index.
// @retail 0x72db0
void c_session_listing::initialize(long owner, long key_index)
{
	source = (s_session_owner_view *)owner;
	is_active = false;
	create_task_index = NONE;
	update_task_index = NONE;
	delete_task_index = NONE;
	last_create_time = 0;
	last_update_time = 0;
	last_delete_time = 0;
	security_key_index = key_index;
	has_remote_listing = false;
	is_online = false;
	is_initialized = true;
}

// Sets up the party listing as c_session_listing::initialize does.
// @retail 0x73750
void c_party_listing::initialize_party_listing(long owner)
{
	source = (s_session_owner_view *)owner;
	is_active = false;
	create_task_index = NONE;
	last_create_time = 0;
	update_task_index = NONE;
	last_update_time = 0;
	delete_task_index = NONE;
	last_delete_time = 0;
	security_key_index = _session_key_party_listing;
	has_remote_listing = false;
	is_online = false;
	is_initialized = true;
}

// Gets the minimum wait in milliseconds before sending ordinary changes to the party listing.
// The first attempt and changes to the party size mask or either level limit bypass the wait.
// @retail 0x73790
long c_session_listing::get_update_interval()
{
	return k_listing_update_interval;
}

// Returns true when this machine is signed in, the session manager has a session and this machine hosts
// a party whose network type is not offline. The unused copy of the state matches the original's code.
// @retail 0x73820
bool c_session_listing::should_advertise()
{
	bool result = false;

	if (is_online)
	{
		if (source->state != _session_manager_state_none)
		{
			c_network_game_session *party = source->party_session;

			long state = party->state;

			if (SESSION_STATE_IS_HOSTING(state))
			{
				if (party->network_type != _network_session_type_offline)
					result = true;
			}
			else
			{
				volatile long unused_state = state;
			}
		}
	}
	return result;
}

// Gets the properties to list for a party: the free places and a bit for each party size that fits, without a hopper
// or levels.
// A live session has a player limit of its own.
// @retail 0x73860
void c_session_listing::fill_properties(s_session_listing_properties *out)
{
	c_network_game_session *party = source->party_session;

	memset(out, 0, sizeof(s_session_listing_properties));
	out->public_filled_count = out->public_open_count = out->private_filled_count = out->private_open_count = 0;
	out->properties.hopper_index = NONE;
	out->properties.average_level = NONE;
	long open_slots = MAXIMUM_PLAYERS_PER_SESSION;
	if (SESSION_STATE_IS_LIVE(party->state))
		open_slots = party->max_player_count;
	open_slots -= party->player_count;
	out->properties.session_age = 0;
	out->properties.adjusted_minimum_level = NONE;
	out->properties.maximum_level = NONE;
	out->properties.available_slot_count = open_slots;
	out->properties.party_size_mask = (1 << open_slots) - 1;
}

// Gets the bandwidth for probe replies, which differs while a game or match runs.
// @retail 0x738d0
long c_session_listing::get_probe_bandwidth()
{
	long result = g_network_configuration.party_reply_bandwidth;
	long state = source->state;

	if (state == _session_manager_state_in_game || state == _session_manager_state_in_match)
		result = g_network_configuration.gameplay_reply_bandwidth;
	return result;
}

// Gets the minimum wait in milliseconds before sending ordinary changes to the match listing.
// The first attempt and changes to the party size mask or either level limit bypass the wait.
// @retail 0x73350
long c_match_listing::get_update_interval()
{
	return g_network_configuration.match_listing_update_time;
}

// Gets the bandwidth for probe replies of a match session.
// @retail 0x73470
long c_match_listing::get_probe_bandwidth()
{
	return g_network_configuration.match_reply_bandwidth;
}

// Drops the pending update of the listing and unregisters the listing's key.
// @retail 0x72df0
void session_listing_unregister(c_session_listing *listing)
{
	if (listing->is_active)
	{
		if (listing->update_task_index != NONE)
		{
			online_task_close(listing->update_task_index);
			listing->update_task_index = NONE;
		}
		s_xnet_registry_entry *entry = SESSION_KEY_ENTRY(listing->security_key_index);
		if (entry->valid)
		{
			XNetUnregisterKey(&entry->kid);
			entry->valid = false;
		}
		listing->is_active = false;
	}
}

#pragma inline_depth(0)
// Starts listing the session online with its present properties, not more often than allowed. A listing that
// is still known to the service must be removed first.
// @retail 0x72e40
void session_listing_create(c_session_listing *listing)
{
	long last = listing->last_create_time;
	if (!last || (long)(g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount()) - last >=
		g_network_configuration.listing_creation_retry_time)
	{
		if (listing->create_task_index != NONE)
		{
			online_task_close(listing->create_task_index);
			listing->create_task_index = NONE;
		}
		if (listing->update_task_index != NONE)
		{
			online_task_close(listing->update_task_index);
			listing->update_task_index = NONE;
		}
		session_listing_unregister(listing);
		if (!listing->has_remote_listing)
		{
			memset(&listing->info, 0, sizeof(listing->info));
			listing->fill_properties(&listing->info.output);
			listing->create_task_index =
				online_match_session_create(&listing->info);
			if (listing->create_task_index == NONE)
				memset(&listing->info, 0, sizeof(listing->info));
			listing->last_create_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
		}
	}
}
#pragma inline_depth(255)

// Closes the tasks that create and update the listing and marks it uninitialized.
// A removal that is under way is left alone.
// @retail 0x73310
void c_session_listing::close_tasks()
{
	if (create_task_index != NONE)
	{
		online_task_close(create_task_index);
		create_task_index = NONE;
	}
	if (update_task_index != NONE)
	{
		online_task_close(update_task_index);
		update_task_index = NONE;
	}
	is_initialized = false;
}

bool transport_security_register_key(long index, long local, bool host, const XNKID *kid, const XNKEY *key);

/* a session ID as one 64-bit number */
struct s_session_id_bits
{
	unsigned __int64 session_id : 64;
};

// Takes the id and key of the new online listing and registers the key with the transport.
// @retail 0x72f00
void session_listing_finish_create(c_session_listing *listing)
{
	if (listing->create_task_index != NONE && online_match_session_get_info(listing->create_task_index, &listing->info))
	{
		const s_session_id *id = (const s_session_id *)&listing->info.session_id;
		// The test covers all eight bytes of the ID but only the first four bytes of the key.
		if (((const s_session_id_bits *)id)->session_id != 0 && *(long *)&listing->info.key != 0)
		{
			listing->is_active = true;
			listing->has_remote_listing = true;
			if (!transport_security_register_key(listing->security_key_index, 0, false, &listing->info.session_id,
				&listing->info.key))
				listing->is_active = false;
		}
		if (listing->create_task_index != NONE)
		{
			online_task_close(listing->create_task_index);
			listing->create_task_index = NONE;
		}
	}
}

// Gives the session the id of its online listing, or none, when it has changed.
// Leaves the id alone when the session should not advertise.
// @retail 0x737b0
void session_listing_store_id(c_session_listing *listing)
{
	if (listing->should_advertise())
	{
		c_network_game_session *party = listing->source->party_session;
		const s_session_id *previous = NULL;
		if (SESSION_STATE_IS_LIVE(party->state) && party->has_listing_id)
			previous = &party->listing_id;
		const s_session_id *current = NULL;
		if (listing->is_active)
			current = (const s_session_id *)&listing->info.session_id;
		if (current != previous && (!current || !previous || memcmp(current, previous, sizeof(*current)) != 0))
			party->set_listing_id(current);
	}
}

// Gets the points won from or lost to one opponent. A standing is a place in the results, 0 for the first. NONE is
// behind all others, and equal standings give 0. The points depend on the difference in level, and a percentage and
// an adjustment on the player's own level.
// @retail 0x746b0
long matchmaking_rating_change_against(long player_standing, long opponent_standing, long player_level,
	long opponent_level)
{
	long result = 0;
	// The tables of points begin with the greatest negative difference.
	long difference = player_level - opponent_level + k_maximum_matchmaking_level;
	short *points = NULL;
	short *adjustments;
	byte *percentages;
	if (player_standing != NONE && (opponent_standing == NONE || player_standing < opponent_standing))
	{
		points = g_network_configuration.win_points;
		adjustments = g_network_configuration.win_adjustments;
		percentages = g_network_configuration.win_percentages;
	}
	else if (opponent_standing != NONE && (player_standing == NONE || opponent_standing < player_standing))
	{
		points = g_network_configuration.loss_points;
		adjustments = g_network_configuration.loss_adjustments;
		percentages = g_network_configuration.loss_percentages;
	}
	if (points)
		result = points[difference] * percentages[player_level] / 100 + adjustments[player_level];
	return result;
}

// Returns true and writes the hopper's index to index if its identifier matches.
// Returns false and leaves index untouched if no hopper matches.
// @retail 0x75790
bool __stdcall matchmaking_hopper_find_by_identifier(dword identifier, long *index)
{
	bool result = false;
	for (long i = 0; i < k_matchmaking_hopper_count && !result; i++)
	{
		s_matchmaking_hopper *hopper = matchmaking_hopper_at(i);
		if (hopper && hopper->identifier == identifier)
		{
			*index = i;
			result = true;
		}
	}
	return result;
}

// Returns true during matchmaking if this machine is signed in, hosts both the party and the match,
// the party is gathering players and the selected hopper exists and can hold the match's maximum player count.
// @retail 0x73360
bool c_match_listing::should_advertise()
{
	bool result = false;
	if (is_online && source->state == _session_manager_state_matchmaking)
	{
		c_network_game_session *party = source->party_session;
		if (party->is_session_host() && party->session_mode == _network_session_mode_matchmaking_gathering)
		{
			c_network_game_session *match = source->match_session;
			if (match->is_session_host())
			{
				long hopper_index = match->get_hopper_index();
				s_matchmaking_hopper *hopper = matchmaking_hopper_get(hopper_index);
				if (hopper_index != NONE && hopper &&
					network_session_get_maximum_players(match) <= matchmaking_hopper_get_player_capacity(hopper))
					result = true;
			}
		}
	}
	return result;
}

/* Describes a team in the results block that starts at s_game_results::valid.
   Both rating collections put the teams at the same offset. The team calculation uses
   s_match_rating_collection to read just those entries. A signed standing lets the
   comparison recognize NONE. */
struct s_match_rating_entry
{
	bool active;
	signed char standing;                /* The snapshot stores 0xff for NONE, which ranks last. */
	short score;
	short matchmaking_level;             /* or NONE */
	short unknown06;
	long matchmaking_rating;             /* or NONE */
	byte identity[sizeof(XUID)];         /* an Xbox Live ID (XUID), here for a clan */
};

/* The results from s_game_results::valid on, as far as the teams' ratings need them. */
struct s_match_rating_collection
{
	byte results_before_teams[offsetof(s_game_results, teams) - offsetof(s_game_results, valid)];
	s_match_rating_entry teams[MAXIMUM_PLAYERS_PER_SESSION];
};

// Gets the change of a team's rating: the average of the points won from or lost to the other active teams with known
// skill levels. First limits the change to keep the rating in 0 through k_maximum_rating_points, then applies the
// configured minimum and maximum changes.
// @retail 0x74720
long __stdcall matchmaking_rating_team_change(const s_match_rating_collection *collection, long selected)
{
	const s_match_rating_entry *current = &collection->teams[selected];
	long rating;
	long standing;
	long level;
	long count = 0;
	long total = 0;
	level = current->matchmaking_level;
	rating = current->matchmaking_rating;
	standing = current->standing;
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		const s_match_rating_entry *entry = &collection->teams[i];
		if (i != selected)
		{
			long other_level = entry->matchmaking_level;
			if (entry->active && other_level != NONE)
			{
				total += matchmaking_rating_change_against(standing, entry->standing, level, other_level);
				count++;
			}
		}
	}
	if (count > 0)
		total /= count;
	if (total + rating < 0)
		total = -rating;
	if (total + rating > k_maximum_rating_points)
		total = k_maximum_rating_points - rating;
	return total < g_network_configuration.minimum_rating_change ? g_network_configuration.minimum_rating_change :
		(total > g_network_configuration.maximum_rating_change ? g_network_configuration.maximum_rating_change : total);
}

/* a player in the results (s_game_results::players) */
struct s_match_player_rating_entry
{
	bool active;
	byte machine_index;
	byte user_id[8];                     /* The unaligned XUID consists of these eight user ID bytes and the four flag bytes below. */
	byte xuid_flags[4];
	byte unknown0e[2];
	/* The level and the rating belong to the hopper of matchmaking_list_index. adjusted_level counts for the
	   points, and the rating is NONE when it is not known. */
	s_player_properties properties;
	signed char standing;
	byte spare_result_byte;
	short score;
};
CHECK_SIZE(s_match_player_rating_entry, 0xa4);
CHECK_OFFSET(s_match_player_rating_entry, user_id, 0x2);
CHECK_OFFSET(s_match_player_rating_entry, properties, 0x10);
CHECK_OFFSET(s_match_player_rating_entry, standing, 0xa0);

/* The counters of a player in the results (s_game_results_counters), of which three are reported. */
struct s_rating_counters_player
{
	word games_played : 15;
	word : 1;
	byte unknown02[4];
	word games_completed : 15;
	word : 1;
	word games_won : 15;
	word : 1;
	byte unknown0a[k_results_player_stride * sizeof(s_game_results_counter) - 0xa];
};

/* the same for a team */
struct s_rating_counters_team
{
	word games_played : 15;
	word : 1;
	byte unknown02[4];
	word games_completed : 15;
	word : 1;
	word games_won : 15;
	word : 1;
	byte unknown0a[k_results_statistic_count * sizeof(s_game_results_counter) - 0xa];
};

/* Like s_grs_source in packed_game_results.cpp, this starts at s_game_results::valid.
   Ratings read signed standings and only three counters per player or team. */
struct s_match_player_rating_collection
{
	byte valid;
	byte final;
	byte is_incomplete;                  /* the map was left before the game ended */
	byte unknown03;
	long hopper_index;
	byte unknown08[offsetof(s_game_results, team_mode) - offsetof(s_game_results, names)];
	bool team_mode;
	byte unknown12c[offsetof(s_game_results, round_id_low) - offsetof(s_game_results, unknown013c)];
	long round_id_low;                   /* the game ID used to match results */
	long round_id_high;
	byte unknown138[offsetof(s_game_results, players) - offsetof(s_game_results, options)];
	s_match_player_rating_entry players[MAXIMUM_PLAYERS_PER_SESSION];
	s_match_rating_entry teams[MAXIMUM_PLAYERS_PER_SESSION];
	s_rating_counters_player player_counters[MAXIMUM_PLAYERS_PER_SESSION];
	byte player_pair_counters[sizeof(((s_game_results_counters *)0)->pairs)];  /* unused for ratings */
	s_rating_counters_team team_counters[MAXIMUM_PLAYERS_PER_SESSION];
};

CHECK_OFFSET(s_match_player_rating_collection, players,
	offsetof(s_game_results, players) - offsetof(s_game_results, valid));
CHECK_OFFSET(s_match_player_rating_collection, teams, offsetof(s_match_rating_collection, teams));
CHECK_OFFSET(s_match_player_rating_collection, player_counters,
	offsetof(s_game_results, counters.player_counters) - offsetof(s_game_results, valid));
CHECK_OFFSET(s_match_player_rating_collection, team_counters,
	offsetof(s_game_results, counters.team_counters) - offsetof(s_game_results, valid));
CHECK_SIZE(s_match_player_rating_collection, offsetof(s_game_results, samples) - offsetof(s_game_results, valid));

/* Gets the change of a player's rating: the average of the points won from or lost to the active non-guest
   opponents on other teams in the same hopper with known levels. Team games use the teams' standings. The change
   first keeps the rating in 0 through k_maximum_rating_points, then the configured limits apply to the change
   itself. */
// @retail 0x74800
long __stdcall matchmaking_rating_player_change(const s_match_player_rating_collection *collection, long selected)
{
	long hopper_index = collection->hopper_index;
	const s_match_player_rating_entry *current = &collection->players[selected];
	long count = 0;
	long level = current->properties.adjusted_level;
	long team = current->properties.team;
	long rating = current->properties.hopper_rating;
	bool team_mode = collection->team_mode;
	long total = 0;
	long standing;
	if (team_mode)
		standing = collection->teams[team].standing;
	else
		standing = current->standing;
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		const s_match_player_rating_entry *entry = &collection->players[i];
		if (entry->properties.matchmaking_list_index == hopper_index)
		{
			long other_level = entry->properties.adjusted_level;
			if (entry->active && entry->properties.team != NONE && !(entry->xuid_flags[0] & k_user_guest_number_mask) &&
				other_level != NONE)
			{
				long other_team = entry->properties.team;
				long other_standing;
				if (team_mode)
					other_standing = collection->teams[other_team].standing;
				else
					other_standing = entry->standing;
				if (i != selected && other_team != team)
				{
					total += matchmaking_rating_change_against(standing, other_standing, level, other_level);
					count++;
				}
			}
		}
	}
	if (count > 0)
		total /= count;
	if (rating + total < 0)
		total = -rating;
	if (rating + total > k_maximum_rating_points)
		total = k_maximum_rating_points - rating;
	return total < g_network_configuration.minimum_rating_change ? g_network_configuration.minimum_rating_change :
		(total > g_network_configuration.maximum_rating_change ? g_network_configuration.maximum_rating_change : total);
}

// Ends an active round for an e_online_round_end_reason and closes its registration or report task.
// online_round_get_status turns the stored reason into a status.
// @retail 0x73dc0
void online_round_end(long reason)
{
	if (ONLINE_ROUND->state)
	{
		if (ONLINE_ROUND->task != NONE)
		{
			online_task_close(ONLINE_ROUND->task);
			ONLINE_ROUND->task = NONE;
		}
		ONLINE_ROUND->state = _online_round_state_none;
		ONLINE_ROUND->end_reason = reason;
	}
}

// Makes a new round ID of eight random bytes in created_id and returns true. The console makes it itself and asks no
// server, but the game wants one only while this machine is connected. Returns false otherwise, or if the call fails.
// @retail 0x73ae0
bool online_round_create_id(unsigned __int64 *created_id)
{
	bool result = false;
	if (g_online_logon_task_index != NONE)
	{
		switch (online_task_get_logon_status(g_online_logon_task_index))
		{
		case _online_logon_connected:
			if (SUCCEEDED(XOnlineArbitrationCreateRoundID(created_id)))
				result = true;
			break;
		}
	}
	return result;
}

// Gets the e_online_round_status of the online round of a game, whose id is given in two halves.
// @retail 0x73b10
long __stdcall online_round_get_status(long game_round_id_low, long game_round_id_high)
{
	// The original keeps this parameter on the stack; taking its address does that here. Both halves belong to the
	// game ID supplied to online_round_begin.
	const long *game_round_id_low_reference = &game_round_id_low;
	long result = _online_round_status_none;
	if (ONLINE_ROUND->results_round_id.low == *game_round_id_low_reference &&
		ONLINE_ROUND->results_round_id.high == game_round_id_high)
	{
		switch (ONLINE_ROUND->state)
		{
		case _online_round_state_registering:
			result = _online_round_status_registering;
			break;
		case _online_round_state_registered:
			result = _online_round_status_registered;
			break;
		case _online_round_state_reporting:
			result = _online_round_status_reporting;
			break;
		case _online_round_state_none:
			switch (ONLINE_ROUND->end_reason)
			{
			case _online_round_end_reason_reported:
				result = _online_round_status_reported;
				break;
			case _online_round_end_reason_registering_failed:
				result = _online_round_status_registering_failed;
				break;
			case _online_round_end_reason_reporting_failed:
				result = _online_round_status_reporting_failed;
				break;
			case _online_round_end_reason_extending_failed:
				result = _online_round_status_extending_failed;
				break;
			case _online_round_end_reason_replaced:
				result = _online_round_status_replaced;
				break;
			}
			break;
		}
	}
	return result;
}

long online_round_register(bool teams_enabled, XNKID const *session_id, ULONGLONG const *round_key, long seconds);

// Ends any earlier online round and starts registration of a new one for the session.
// round_key is the Xbox Live round ID. game_round_id is the game's own ID.
// Results belong to this round when they carry the same game_round_id.
// An earlier extension task is forgotten without being closed.
// @retail 0x73bc0
void online_round_begin(const s_session_id *session_id, const s_session_id *round_key,
	__int64 game_round_id, bool teams_enabled)
{
	if (ONLINE_ROUND->state)
	{
		if (ONLINE_ROUND->task != NONE)
		{
			online_task_close(ONLINE_ROUND->task);
			ONLINE_ROUND->task = NONE;
		}
		ONLINE_ROUND->state = _online_round_state_none;
		ONLINE_ROUND->end_reason = _online_round_end_reason_replaced;
	}
	long task = online_round_register(teams_enabled, (const XNKID *)session_id,
		(const ULONGLONG *)round_key, g_network_configuration.round_registration_time);
	ONLINE_ROUND->session_id = *session_id;
	memcpy(&ONLINE_ROUND->round_key, round_key, sizeof(ONLINE_ROUND->round_key));
	ONLINE_ROUND->results_round_id = *(const s_session_id *)&game_round_id;
	ONLINE_ROUND->end_reason = _online_round_end_reason_replaced;
	ONLINE_ROUND->extend_time = 0;
	ONLINE_ROUND->extend_task = NONE;
	ONLINE_ROUND->should_end_early = false;
	ONLINE_ROUND->should_skip_statistics = false;
	ONLINE_ROUND->task = task;
	if (task != NONE)
		ONLINE_ROUND->state = _online_round_state_registering;
	else
	{
		ONLINE_ROUND->state = _online_round_state_none;
		ONLINE_ROUND->end_reason = _online_round_end_reason_registering_failed;
	}
}

// Sends the session's properties to its online listing. The first attempt after initialization goes out
// immediately even if the properties are unchanged. Creating a replacement listing keeps the time of the
// last attempt. Changes to the party size mask or either level limit bypass the wait.
// Other changes wait for the update interval. Even a failed start counts as an update.
// @retail 0x73100
void session_listing_update_properties(c_session_listing *listing)
{
	s_session_listing_properties output;
	bool send_immediately = false;
	listing->fill_properties(&output);
	long last = listing->last_update_time;
	if (!last || output.properties.party_size_mask != listing->info.output.properties.party_size_mask ||
		output.properties.adjusted_minimum_level != listing->info.output.properties.adjusted_minimum_level ||
		output.properties.maximum_level != listing->info.output.properties.maximum_level)
		send_immediately = true;
	long now = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	if ((now - last >= listing->get_update_interval() &&
		memcmp(&listing->info.output, &output, sizeof(output)) != 0) || send_immediately)
	{
		listing->info.output = output;
		listing->update_task_index = online_match_session_update(&listing->info);
		listing->last_update_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	}
}

// Removes a listing that is no longer active, and tries again after an interval. The host
// forgets the listing also if the service does not know it any more.
// @retail 0x72f60
void session_listing_update_delete(c_session_listing *listing)
{
	if (listing->delete_task_index != NONE)
	{
		bool clear = false;
		switch (online_task_poll(listing->delete_task_index))
		{
		case _online_task_started:
			break;
		case _online_task_has_first_results:
			break;
		case _online_task_finished:
			online_task_close(listing->delete_task_index);
			listing->delete_task_index = NONE;
			clear = true;
			break;
		case _online_task_failed:
			// An unknown session counts as a successful deletion.
			if (!online_task_continue_failed(listing->delete_task_index))
				clear = true;
			online_task_close(listing->delete_task_index);
			listing->delete_task_index = NONE;
			break;
		case _online_task_not_started:
			online_task_close(listing->delete_task_index);
			listing->delete_task_index = NONE;
			break;
		case _online_task_gone:
			clear = false;
			listing->delete_task_index = NONE;
			break;
		default:
			listing->delete_task_index = NONE;
			break;
		}
		if (clear)
		{
			memset(&listing->info, 0, sizeof(listing->info));
			listing->has_remote_listing = false;
		}
	}
	// Retries need a connection and three seconds between attempts.
	if (!listing->is_active && listing->has_remote_listing && listing->delete_task_index == NONE &&
		listing->is_online && (!listing->last_delete_time ||
			network_clock_elapsed(listing->last_delete_time) >= k_listing_deletion_retry_interval))
	{
		bool unknown_session;
		listing->delete_task_index = online_match_session_delete(&listing->info, &unknown_session);
		if (unknown_session)
		{
			memset(&listing->info, 0, sizeof(listing->info));
			listing->has_remote_listing = false;
		}
		listing->last_delete_time = network_clock_now();
	}
}

/* One value of an e_hopper_statistic. */
struct s_hopper_statistic
{
	bool valid;
	byte unknown01[3];
	long value;
};

enum e_hopper_statistics_state
{
	_hopper_statistics_unused,
	_hopper_statistics_wanted,
	_hopper_statistics_being_read,
	_hopper_statistics_known,
	_hopper_statistics_stale,              /* known, but to be read again */
	_hopper_statistics_being_read_again
};

/* The statistics of one user or team in one hopper. */
struct s_hopper_statistics
{
	long state;                            /* an e_hopper_statistics_state */
	long time;                             /* when they became stale */
	s_hopper_statistic values[k_hopper_statistic_count];
	byte unknown38[0x98 - 0x38];
};

/* Each local user has one entry per hopper. Where a party is a team, the hopper has the team's statistics. */
struct s_user_hopper_statistics
{
	byte unknown00[4];
	XUID owner;
	XUID team;
	s_hopper_statistics hoppers[k_matchmaking_hopper_count];
};

enum
{
	k_maximum_statistics_users = 5,        /* the first four are assigned to local users */
	k_hoppers_read_per_user = 4,           /* at a time */
	k_statistics_read_records = 80,
	k_statistics_read_properties = 480,
	k_statistics_read_names = 32,
	k_statistics_write_records = 32,
	k_statistics_write_properties = 128,
	k_statistics_buffer_size = 2048,

	/* milliseconds */
	k_statistics_read_interval = 2000,
	k_statistics_slow_read_interval = 5 * 60 * 1000,     /* during a game, or after repeated failures */
	k_statistics_write_interval = 5 * 60 * 1000,
	k_statistics_tolerated_read_failures = 3
};

/* What a request for statistics does (read_state, write_state). */
enum e_statistics_request_state
{
	_statistics_request_idle,
	_statistics_request_running
};

/* This block holds cached statistics and the requests that read them and update player settings.
   The last bytes hold s_online_round_state. Both network_create_subsystems and
   network_shut_down_subsystems clear the whole block. */
struct s_hopper_statistics_globals
{
	bool initialized;
	byte unknown01[3];
	s_user_hopper_statistics users[k_maximum_statistics_users];
	long read_failures;
	long read_state;                       /* an e_statistics_request_state */
	long read_time;
	long read_task;
	long read_record_count;
	s_cache_property_record read_records[k_statistics_read_records];
	long read_property_count;
	s_cache_property read_properties[k_statistics_read_properties];
	long unknown55a8;
	byte read_buffers[k_statistics_buffer_size];
	long write_state;                      /* an e_statistics_request_state */
	long write_time;
	long write_task;
	long write_record_count;
	s_cache_property_record write_records[k_statistics_write_records];
	long write_property_count;
	s_cache_property write_properties[k_statistics_write_properties];
	long unknown68c0;
	byte write_buffers[k_statistics_buffer_size];
	byte round_state[sizeof(s_online_round_state)];
};
CHECK_SIZE(s_hopper_statistics_globals, k_matchmaking_statistics_size);
CHECK_OFFSET(s_hopper_statistics_globals, round_state, ONLINE_ROUND_STATE_OFFSET);

s_hopper_statistics_globals g_matchmaking_statistics;

// Returns true and writes the requested statistic if the hopper is valid and its current statistics
// belong to the local user. A statistic marked stale counts as unknown until it has been read again.
// Returns false without changing value otherwise.
// @retail 0x73a10
bool matchmaking_statistics_get_value(long hopper_index, long local_user_index, long statistic, long *value)
{
	bool result = false;
	s_user_hopper_statistics *user_statistics = &g_matchmaking_statistics.users[local_user_index];
	if (matchmaking_hopper_valid(hopper_index))
	{
		s_hopper_statistics *values = &user_statistics->hoppers[hopper_index];
		if (values->state == _hopper_statistics_known)
		{
			XUID xuid;
			if (g_network_session_interface_globals.users[local_user_index].valid)
			{
				xuid = g_network_session_interface_globals.users[local_user_index].xuid;
				if (memcmp(&user_statistics->owner, &xuid, sizeof(xuid)) == 0)
				{
					result = true;
					*value = values->values[statistic].value;
				}
			}
		}
	}
	return result;
}

enum { k_maximum_game_count = 0x7fffffff };

/* the lowest and highest value of each e_hopper_statistic */
const long g_matchmaking_statistic_bounds_table[k_hopper_statistic_count][2] =
{
	{0, k_maximum_rating_points}, {0, k_maximum_matchmaking_level}, {0, k_maximum_matchmaking_level},
	{0, k_maximum_game_count}, {0, k_maximum_game_count}, {0, k_maximum_game_count}
};

// Gets the level for a rating; the previous level is kept until the rating falls half a level below it.
// @retail 0x74970
long matchmaking_rating_get_level(long rating, long previous_level)
{
	long level = 0;
	for (long i = 1; i < k_maximum_matchmaking_level + 1; i++)
	{
		if (rating < g_network_configuration.level_thresholds[i])
		{
			if (level == previous_level - 1 && rating > (g_network_configuration.level_thresholds[level] +
				g_network_configuration.level_thresholds[level + 1]) / 2)
				level = previous_level;
			return level;
		}
		level++;
	}
	return level;
}

// Sets an e_hopper_statistic, held within its limits.
// @retail 0x749b0
void matchmaking_statistics_set_value(long local_user_index, long hopper_index, long statistic, long value)
{
	if (value < g_matchmaking_statistic_bounds_table[statistic][0])
		value = g_matchmaking_statistic_bounds_table[statistic][0];
	else if (value > g_matchmaking_statistic_bounds_table[statistic][1])
		value = g_matchmaking_statistic_bounds_table[statistic][1];
	if (!g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[statistic].valid ||
		value != g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[statistic].value)
	{
		g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[statistic].value = value;
		g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[statistic].valid = true;
	}
}

// Adds an amount to a statistic that is known, held within its limits.
// @retail 0x74a00
void matchmaking_statistics_add_value(long local_user_index, long hopper_index, long statistic, long amount)
{
	if (g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[statistic].valid && amount)
	{
		long value =
			g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[statistic].value + amount;
		if (value < g_matchmaking_statistic_bounds_table[statistic][0])
			value = g_matchmaking_statistic_bounds_table[statistic][0];
		else if (value > g_matchmaking_statistic_bounds_table[statistic][1])
			value = g_matchmaking_statistic_bounds_table[statistic][1];
		g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[statistic].value = value;
	}
}

// Raises a statistic that is known to a value, if that is higher.
// @retail 0x74a60
void matchmaking_statistics_raise_value(long local_user_index, long hopper_index, long statistic, long value)
{
	if (g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[statistic].valid)
	{
		long bounded = g_matchmaking_statistic_bounds_table[statistic][0];
		if (value >= bounded)
		{
			bounded = g_matchmaking_statistic_bounds_table[statistic][1];
			if (value <= bounded)
				bounded = value;
		}
		if (bounded > g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[statistic].value)
			g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[statistic].value = bounded;
	}
}

// Marks the known statistics of a hopper, of one local user or of all (NONE), to be read again after a while.
// @retail 0x739a0
void matchmaking_statistics_mark_stale(long local_user_index, long hopper_index)
{
	for (long i = 0; i < k_maximum_statistics_users; i++)
	{
		if ((local_user_index == NONE || local_user_index == i) &&
			g_matchmaking_statistics.users[i].hoppers[hopper_index].state == _hopper_statistics_known)
		{
			g_matchmaking_statistics.users[i].hoppers[hopper_index].state = _hopper_statistics_stale;
			g_matchmaking_statistics.users[i].hoppers[hopper_index].time =
				g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
		}
	}
}

enum
{
	k_probe_reply_capacity = 0x3fc,

	/* flags of XNetQosListen */
	k_probe_listen_set_data = 0x4,
	k_probe_listen_set_bandwidth = 0x8
};

// Starts or stops answering probes for the listed session. While it answers, the reply data and the bandwidth
// for replies are set again after each interval.
// @retail 0x731d0
void session_listing_update_probe_reply(c_session_listing *listing)
{
	byte data[k_probe_reply_capacity];
	if (listing->listening && !listing->is_active)
	{
		if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
			XNetQosListen(&listing->info.session_id, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE);
		listing->listening = false;
	}
	if (listing->is_active)
	{
		if (!listing->listening)
		{
			listing->listen_time = 0;
			if (g_transport_and_bandwidth_globals.are_qos_attempts_available &&
				XNetQosListen(&listing->info.session_id, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0)
			{
				if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
					XNetQosListen(&listing->info.session_id, NULL, 0, 0,
						XNET_QOS_LISTEN_ENABLE | k_probe_listen_set_data);
				listing->listening = true;
			}
		}
		if (!listing->listening)
			return;
		long last = listing->listen_time;
		if (!last || (long)(g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount()) - last >=
			g_network_configuration.probe_reply_update_time)
		{
			long size = listing->write_probe_reply(sizeof(data), data);
			if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
				XNetQosListen(&listing->info.session_id, size > 0 ? data : NULL, size, 0,
					XNET_QOS_LISTEN_ENABLE | k_probe_listen_set_data);
			long rate = listing->get_probe_bandwidth();
			if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
				XNetQosListen(&listing->info.session_id, NULL, 0, rate,
					XNET_QOS_LISTEN_ENABLE | k_probe_listen_set_bandwidth);
			listing->listen_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
		}
	}
}

enum
{
	k_rating_total_statistic_id = 0xfffe,      /* gets the rating once more, in 64 bits */

	/* the statistics that a player or team has in a report: those of a new entry, the changes of an old one,
	   and its level twice, once to raise the highest level */
	k_new_entry_statistic_count = 7,
	k_changed_statistic_count = 5,
	k_report_statistic_count = k_new_entry_statistic_count + k_changed_statistic_count + 2,

	/* the steps for one player or team on one leaderboard: three conditions and four updates */
	k_report_operation_count = 7,
	k_leaderboards_per_hopper = 3
};

/* What online_round_report sends of a round. The operations refer to the statistics in attributes. The caller
   has room for all operations behind the first. */
struct s_statistics_report
{
	long attribute_count;
	long unused04;
	XONLINE_STAT attributes[MAXIMUM_PLAYERS_PER_SESSION * k_report_statistic_count];
	long operation_count;
	long unused_e0c;
	XONLINE_STAT_PROC operations[1];
};

/* The room that online_round_report_results has for a report. */
#define k_statistics_report_size \
	(offsetof(s_statistics_report, operations) + MAXIMUM_PLAYERS_PER_SESSION * k_leaderboards_per_hopper * \
		k_report_operation_count * sizeof(XONLINE_STAT_PROC))

/* Fills in one statistic of a report, a 32-bit value. */
static inline void report_statistic_set(XONLINE_STAT *stat, word id, long value)
{
	stat->wID = id;
	stat->type = XONLINE_STAT_LONG;
	stat->lValue = value;
}

/* Fills in a condition: whether the leaderboard's entry for this player or clan exists, or how it compares with
   stat. */
static inline void report_condition_set(XONLINE_STAT_PROC *procedure, const XUID *xuid,
	dword leaderboard, byte comparison, const XONLINE_STAT *stat)
{
	procedure->wProcedureID = XONLINE_STAT_PROCID_CONDITIONAL;
	procedure->Conditional.xuid = *xuid;
	procedure->Conditional.dwLeaderBoardID = leaderboard;
	procedure->Conditional.bComparisonType = comparison;
	procedure->Conditional.StatToCompare = *stat;
}

/* Fills in an update of the leaderboard's entry. It takes effect only if the condition with that index holds. */
static inline void report_update_set(XONLINE_STAT_PROC *procedure, word procedure_id, const XUID *xuid,
	dword leaderboard, dword conditional_index, dword stat_count, XONLINE_STAT *stats)
{
	procedure->wProcedureID = procedure_id;
	procedure->Update.dwConditionalIndex = conditional_index;
	procedure->Update.dwLeaderBoardID = leaderboard;
	procedure->Update.xuid = *xuid;
	procedure->Update.dwNumStats = stat_count;
	procedure->Update.pStats = stats;
}

/* The ID that the service has for an e_hopper_statistic. */
#define STATISTIC_ID(statistic) ((statistic) + 1)

// Adds the steps that report one player or team on each of the leaderboards. Without an entry, one is created with
// the change of the rating as the rating, and with first_level as its level and highest level. An existing entry gets
// the level, raises its highest level, and adds the changes. The two levels come from the same rating:
// first_level counts no previous level, while level can keep the previous one after a small loss
// (matchmaking_rating_get_level).
// @retail 0x73e00
void online_statistics_report_add_entry(long first_level, s_statistics_report *report, const XUID *xuid,
	long rating_change,
	long games_played, long games_completed, long games_won, long level, long leaderboard_count,
		const long *leaderboards)
{
	long attribute_count = report->attribute_count;
	long operation_count = report->operation_count;
	XONLINE_STAT *new_entry = &report->attributes[attribute_count];
	new_entry[0].wID = k_rating_total_statistic_id;
	new_entry[0].type = XONLINE_STAT_LONGLONG;
	new_entry[0].llValue = rating_change;
	report_statistic_set(&new_entry[1], STATISTIC_ID(_hopper_statistic_rating), rating_change);
	report_statistic_set(&new_entry[2], STATISTIC_ID(_hopper_statistic_games_played), games_played);
	report_statistic_set(&new_entry[3], STATISTIC_ID(_hopper_statistic_games_completed), games_completed);
	report_statistic_set(&new_entry[4], STATISTIC_ID(_hopper_statistic_games_won), games_won);
	report_statistic_set(&new_entry[5], STATISTIC_ID(_hopper_statistic_level), first_level);
	report_statistic_set(&new_entry[6], STATISTIC_ID(_hopper_statistic_highest_level), first_level);
	attribute_count += k_new_entry_statistic_count;
	XONLINE_STAT *changes = &report->attributes[attribute_count];
	changes[0].wID = k_rating_total_statistic_id;
	changes[0].type = XONLINE_STAT_LONGLONG;
	changes[0].llValue = rating_change;
	report_statistic_set(&changes[1], STATISTIC_ID(_hopper_statistic_rating), rating_change);
	report_statistic_set(&changes[2], STATISTIC_ID(_hopper_statistic_games_played), games_played);
	report_statistic_set(&changes[3], STATISTIC_ID(_hopper_statistic_games_completed), games_completed);
	report_statistic_set(&changes[4], STATISTIC_ID(_hopper_statistic_games_won), games_won);
	attribute_count += k_changed_statistic_count;
	XONLINE_STAT *new_level = &report->attributes[attribute_count];
	report_statistic_set(new_level, STATISTIC_ID(_hopper_statistic_level), level);
	attribute_count++;
	XONLINE_STAT *highest_level = &report->attributes[attribute_count];
	report_statistic_set(highest_level, STATISTIC_ID(_hopper_statistic_highest_level), level);
	attribute_count++;
	for (long i = 0; i < leaderboard_count; i++)
	{
		long leaderboard = leaderboards[i];
		if (leaderboard != NONE)
		{
			// The conditions: there is no entry, there is one, and its highest level is lower. An update names
			// its condition by the condition's index, counted from one.
			XONLINE_STAT_PROC *procedure = &report->operations[operation_count];
			long no_entry_condition = ++operation_count;
			report_condition_set(procedure, xuid, leaderboard, XONLINE_STAT_COMPTYPE_NOT_EXISTS, new_entry);
			procedure = &report->operations[operation_count];
			long entry_condition = ++operation_count;
			report_condition_set(procedure, xuid, leaderboard, XONLINE_STAT_COMPTYPE_EXISTS, new_level);
			procedure = &report->operations[operation_count];
			long lower_highest_level_condition = ++operation_count;
			report_condition_set(procedure, xuid, leaderboard, XONLINE_STAT_COMPTYPE_LESS, highest_level);

			// The updates: a new entry, the level, the highest level and the changes.
			procedure = &report->operations[operation_count++];
			report_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_REPLACE, xuid, leaderboard, no_entry_condition,
				k_new_entry_statistic_count, new_entry);
			procedure = &report->operations[operation_count++];
			report_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_REPLACE, xuid, leaderboard, entry_condition, 1,
				new_level);
			procedure = &report->operations[operation_count++];
			report_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_REPLACE, xuid, leaderboard,
				lower_highest_level_condition, 1, highest_level);
			procedure = &report->operations[operation_count++];
			report_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_INCREMENT, xuid, leaderboard, entry_condition,
				k_changed_statistic_count, changes);
		}
	}
	report->operation_count = operation_count;
	report->attribute_count = attribute_count;
}

// Updates the listing and gives the session the id of it.
// @retail 0x737a0
void c_party_listing::update()
{
	c_session_listing::update();
	session_listing_store_id(this);
}

// Keeps the online listing and probe replies up to date. Creates the listing when the session should
// advertise, follows the running tasks and sends changed properties. Drops the listing when an update
// task fails or the session should stop advertising. A failure to start an update leaves the listing active.
// @retail 0x73040
void c_session_listing::update()
{
	bool connected = false;
	if (g_online_logon_task_index != NONE)
	{
		switch (online_task_get_logon_status(g_online_logon_task_index))
		{
		case _online_logon_connected:
			connected = true;
			break;
		}
	}
	is_online = connected;
	bool should_list = should_advertise();
	if (!is_active && create_task_index == NONE && should_list)
		session_listing_create(this);
	session_listing_finish_create(this);
	if (update_task_index != NONE)
	{
		bool succeeded;
		if (online_task_get_finished(update_task_index, &succeeded))
		{
			if (!succeeded)
				session_listing_unregister(this);
			if (update_task_index != NONE)
			{
				online_task_close(update_task_index);
				update_task_index = NONE;
			}
		}
	}
	session_listing_update_delete(this);
	if (is_active)
	{
		if (!should_list)
			session_listing_unregister(this);
		if (is_active && update_task_index == NONE)
			session_listing_update_properties(this);
	}
	session_listing_update_probe_reply(this);
}

/* The description reads the local ratings through an array of signed longs, even for the two
   unsigned size masks. This preserves the original load type and addressing. */
#define RATINGS_LONG(ratings, field) ((ratings)[offsetof(s_matchmaking_ratings, field) / sizeof(long)])

#pragma inline_depth(0)
// Builds the description of the match session, laid out as s_session_description_payload: version, language,
// id and key, the host's address, the best host candidate's bandwidth, the players and free slots, the hopper and the levels.
// @retail 0x73530
void matchmaking_session_build_description(c_session_listing *listing, s_session_description_payload *description)
{
	c_network_game_session *session = listing->source->match_session;
	long member = session->host_member_index;
	long hopper_index = NONE;
	if (SESSION_STATE_IS_LIVE(session->state))
		hopper_index = session->matchmaking_list_index;
	s_matchmaking_hopper *hopper = matchmaking_hopper_get(hopper_index);
	byte *bytes = (byte *)description;
	memset(bytes, 0, sizeof(s_session_description_payload));
	description->uses_local_transport = 0;
	description->build = k_game_build_number;
	description->compatible_build = k_game_build_number;
	description->version = k_session_description_version;
	description->protocol = k_network_session_protocol;
	s_session_description_payload *output = description;
	// A live session supplies its own language.
	long language = g_game_language;
	if (language == NONE)
	{
		language = language_from_console_setting(XGetLanguage());
		g_game_language = language;
	}
	if (SESSION_STATE_IS_LIVE(session->state))
		language = session->language;
	output->language = language;
	// Joining players need the session key and the host's address. The byte offsets preserve
	// the original null checks on both destinations.
	XNKEY *key = (XNKEY *)(bytes + offsetof(s_session_description_payload, session_key));
	s_session_id *id = (s_session_id *)(bytes + offsetof(s_session_description_payload, session_id));
	// The two halves of the session ID are contiguous. The key is stored as XNKEY bytes.
	if (session->state && session->has_session_key)
	{
		if (id)
			*id = *(s_session_id *)&session->session_id_low;
		if (key)
			*key = *(XNKEY *)session->session_key;
	}
	memcpy(output->host_address, &session->members[member].identity, sizeof(XNADDR));
	output->matchmaking_list_index = hopper_index;
	long started = session->creation_time;
	output->elapsed_time = time(NULL) - started;
	// The roster determines which party sizes can still join.
	long ratings[sizeof(s_matchmaking_ratings) / sizeof(long)];
	if (matchmaking_session_rate_players(session, (s_matchmaking_ratings *)ratings))
	{
		// The live roster starts at the session's membership version.
		network_session_choose_best_host(member, (const s_network_session_membership *)&session->membership_version,
			NULL, &output->host_downstream_bandwidth, &output->host_upstream_bandwidth, NULL);
		output->public_player_count = RATINGS_LONG(ratings, player_count);
		long available = MAXIMUM_PLAYERS_PER_SESSION;
		long minimum = RATINGS_LONG(ratings, minimum);
		if (SESSION_STATE_IS_LIVE(session->state))
			available = session->max_player_count;
		available -= RATINGS_LONG(ratings, player_count);
		output->open_public_slot_count = available;
		output->maximum_level = RATINGS_LONG(ratings, maximum);
		output->minimum_level = minimum;
		output->average_level = RATINGS_LONG(ratings, average);
		output->signed_party_size_mask = RATINGS_LONG(ratings, add_mask);
		output->signed_team_size_mask = RATINGS_LONG(ratings, group_mask);
		// The playlist can raise the advertised minimum level.
		if (minimum != NONE)
			output->adjusted_minimum_level = minimum > matchmaking_hopper_lowest_matched_level(RATINGS_LONG(ratings,
				maximum), hopper) ? minimum :
				matchmaking_hopper_lowest_matched_level(RATINGS_LONG(ratings, maximum), hopper);
		else
			output->adjusted_minimum_level = NONE;
		output->available_slot_count = available;
		// Clan IDs let parties skip matches that already include their clan.
		output->group_count = 0;
		if (hopper->type == _matchmaking_hopper_type_teams_party_of_team)
		{
			long group_count = RATINGS_LONG(ratings, group_count);
			output->group_count = group_count;
			if (group_count > 0)
			{
				// Each row holds one clan ID and its flags in three 32-bit parts.
				// Indexing from the first long of group_identities keeps the original copy loop.
				for (long i = 0; i < group_count; i++)
					((s_message_identity *)output->identities)[i] =
						((const s_message_identity *)&RATINGS_LONG(ratings, group_identities))[i];
			}
		}
	}
}
#pragma inline_depth(255)

// Gets the properties to list for a match session from its description.
// @retail 0x733f0
void c_match_listing::fill_properties(s_session_listing_properties *out)
{
	s_session_description_payload description;
	matchmaking_session_build_description((c_session_listing *)this, &description);
	memset(out, 0, sizeof(*out));
	out->private_open_count = 0;
	out->public_open_count = description.open_public_slot_count;
	out->private_filled_count = description.private_player_count;
	out->public_filled_count = description.public_player_count;
	// Listings and searches use the hopper's slot index. Leaderboards use hopper->identifier.
	out->properties.hopper_index = description.matchmaking_list_index;
	out->properties.party_size_mask = description.signed_party_size_mask;
	out->properties.available_slot_count = description.available_slot_count;
	out->properties.average_level = description.average_level;
	out->properties.maximum_level = description.maximum_level;
	out->properties.adjusted_minimum_level = description.adjusted_minimum_level;
	out->properties.session_age = description.elapsed_time;
}

// Writes the match session's description as the data of a probe reply. Returns its size in bytes, or 0 when
// it does not fit.
// @retail 0x73480
long c_match_listing::write_probe_reply(long buffer_size, void *buffer)
{
	s_session_description_payload description;
	s_bitstream stream;
	stream.data = (byte *)buffer;
	stream.size_in_bytes = buffer_size;
	long result = 0;
	matchmaking_session_build_description((c_session_listing *)this, &description);
	stream.byte_alignment = 1;
	stream.mode = _bitstream_mode_writing;
	memset(buffer, 0, buffer_size);
	stream.bit_position = 0;
	stream.checkpoint_count = 0;
	stream.error = false;
	stream.discarded_bit_count = 0;
	stream.rollback_count = 0;
	matchmaking_session_encode(&stream, &description);
	if (stream.bit_position <= (stream.size_in_bytes << k_bits_per_byte_shift))
		result = (stream.bit_position + (k_stream_bits_per_byte - 1)) / k_stream_bits_per_byte;
	return result;
}

/* The values of an s_rating_summary. */
enum e_rating_summary_value
{
	_rating_summary_host_machine,
	_rating_summary_local_machine,
	_rating_summary_hopper_index,
	_rating_summary_score,
	_rating_summary_standing,
	_rating_summary_rating,
	_rating_summary_rating_change,
	_rating_summary_level,
	_rating_summary_games_played,
	_rating_summary_games_completed,
	_rating_summary_games_won,
	_rating_summary_team,
	_rating_summary_team_score,
	_rating_summary_team_standing,

	k_rating_summary_value_count
};

enum
{
	k_summary_text_length = 64,
	k_leaderboard_group_size = 32               /* the leaderboards of all hoppers of one kind */
};

/* The game fills in this summary for each rated player but never reads it. */
struct s_rating_summary
{
	ULONGLONG round_id;
	long values[k_rating_summary_value_count];
	char identity[k_summary_text_length];
	char name[k_summary_text_length];
};

/* Reads player and result fields by address as the original's code for online_round_build_statistics
   needs them. For example, the short read at RATED_PLAYER_FIELD(player, score) gives player->score.
   The XUID spans the eight bytes of the user ID and the four bytes of flags that follow it. */
#define RATED_PLAYER_FIELD(player, field) \
	((const byte *)(player) + (long)offsetof(s_match_player_rating_entry, field))
#define RATED_PLAYER_USER_FLAGS(player) (*(const dword *)RATED_PLAYER_FIELD(player, xuid_flags))
#define RESULTS_FIELD(results, field) ((byte *)(results) + (long)offsetof(s_match_player_rating_collection, field))

// Calculates the new ratings for a finished round and fills report with the leaderboard updates.
// Clan matches report eligible teams. Other matches report individual players.
// Pass collection at the valid field of the full s_game_results record. The player summary reads
// the machine addresses beyond the end of s_match_player_rating_collection.
// Only player reports update this console's copy of the values immediately. Both paths then mark
// all known entries for this hopper stale. matchmaking_statistics_get_value returns false for them
// until the game reads them again.
// @retail 0x741f0
void __stdcall online_round_build_statistics(s_match_player_rating_collection *collection, s_statistics_report *report)
{
	long rating, change, level, first_level;
	long hopper_index = collection->hopper_index;
	s_matchmaking_hopper *hopper = matchmaking_hopper_get(hopper_index);
	report->attribute_count = 0;
	report->operation_count = 0;
	long leaderboard_ids[k_leaderboards_per_hopper] = { hopper->identifier,
		hopper->identifier + k_leaderboard_group_size,
		hopper->identifier + 2 * k_leaderboard_group_size };
	if (hopper->type != _matchmaking_hopper_type_teams_party_of_team)
	{
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; ++i)
		{
				// Report only active players on a team who have their own online account
				// and a known level and rating in this hopper.
			const s_match_player_rating_entry *player = &collection->players[i];
			if (!player->active || player->properties.team == NONE ||
				(RATED_PLAYER_USER_FLAGS(player) & k_user_guest_number_mask))
				continue;
			long previous_level = player->properties.hopper_level;
			rating = player->properties.hopper_rating;
			if (RATED_PLAYER_USER_FLAGS(player) != k_local_user_signature &&
				player->properties.matchmaking_list_index == hopper_index && previous_level != NONE && rating != NONE)
			{
				change = matchmaking_rating_player_change(collection, i);
				rating += change;
				level = matchmaking_rating_get_level(rating, previous_level);
				first_level = rating >= 0 ? matchmaking_rating_get_level(rating, 0) : 0;
				long games_won = collection->player_counters[i].games_won;
				long games_played = collection->player_counters[i].games_played;
				long games_completed = collection->player_counters[i].games_completed;

				// The copy of the statistics on this machine, if the player is one of its users.
				for (long local_user_index = 0; local_user_index < k_maximum_statistics_users; local_user_index++)
				{
					if (g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].state ==
							_hopper_statistics_known &&
						memcmp(&g_matchmaking_statistics.users[local_user_index].owner,
							RATED_PLAYER_FIELD(player, user_id), sizeof(XUID)) == 0)
					{
						matchmaking_statistics_add_value(local_user_index, hopper_index, _hopper_statistic_rating,
							change);
						matchmaking_statistics_set_value(local_user_index, hopper_index, _hopper_statistic_level,
							level);
						if (games_played)
							matchmaking_statistics_add_value(local_user_index, hopper_index,
								_hopper_statistic_games_played, games_played);
						if (games_completed)
							matchmaking_statistics_add_value(local_user_index, hopper_index,
								_hopper_statistic_games_completed, games_completed);
						if (games_won)
							matchmaking_statistics_add_value(local_user_index, hopper_index,
								_hopper_statistic_games_won, games_won);
						matchmaking_statistics_raise_value(local_user_index, hopper_index,
							_hopper_statistic_highest_level, level);
						matchmaking_statistics_mark_stale(local_user_index, hopper_index);
					}
				}

				// The summary, which nothing reads.
				s_rating_summary summary = { 0 };
				summary.values[_rating_summary_host_machine] = game_results_find_host_machine((byte *)collection);
				summary.values[_rating_summary_local_machine] = game_results_find_machine((s_address_table *)collection,
					g_transport_and_bandwidth_globals.hardware_address);
				summary.values[_rating_summary_hopper_index] = hopper_index;
				summary.round_id = *(const ULONGLONG *)RESULTS_FIELD(collection, round_id_low);
				const XUID *identity = (const XUID *)RATED_PLAYER_FIELD(player, user_id);
				const char *identity_string = player_identity_to_string((const byte *)identity);
				strncpy(summary.identity, identity_string, sizeof(summary.identity));
				summary.identity[sizeof(summary.identity) - 1] = 0;
				// The name in ASCII, the codes up to 127. Any other character becomes a question mark.
				const word *source = (const word *)RATED_PLAYER_FIELD(player, properties.name);
				char *destination = summary.name;
				long remaining = sizeof(summary.name);
				word character;
				do
				{
					character = *source;
					if (remaining == 1)
						*destination = 0;
					else if (character <= 127)
						*destination = (char)character;
					else
						*destination = '?';
					source++;
					destination++;
					remaining--;
				} while (character && remaining > 0);
				summary.values[_rating_summary_score] = *(const short *)RATED_PLAYER_FIELD(player, score);
				summary.values[_rating_summary_standing] = player->standing;
				summary.values[_rating_summary_rating] = rating;
				summary.values[_rating_summary_rating_change] = change;
				summary.values[_rating_summary_level] = level;
				summary.values[_rating_summary_games_played] = games_played;
				summary.values[_rating_summary_games_completed] = games_completed;
				summary.values[_rating_summary_games_won] = games_won;
				summary.values[_rating_summary_team] = player->properties.team;
				summary.values[_rating_summary_team_score] = collection->teams[player->properties.team].score;
				summary.values[_rating_summary_team_standing] = collection->teams[player->properties.team].standing;

				online_statistics_report_add_entry(first_level, report, identity, change, games_played,
					games_completed, games_won, level, k_leaderboards_per_hopper, leaderboard_ids);
			}
		}
	}
	else
	{
		// Report each active team with a clan ID, a known level and a known rating.
		for (long i = 0; ; ++i)
		{
			long count = NONE;
			switch (hopper->type)
			{
			case _matchmaking_hopper_type_players:
				break;
			case _matchmaking_hopper_type_players_alone:
				break;
			case _matchmaking_hopper_type_teams:
				count = hopper->teams.count;
				break;
			case _matchmaking_hopper_type_teams_party_limits:
				count = hopper->teams.count;
				break;
			case _matchmaking_hopper_type_teams_party_of_team:
				count = hopper->teams.count;
				break;
			default:
				__assume(0);
			}
			if (i >= count)
				break;
			if (collection->teams[i].active && memcmp(collection->teams[i].identity, g_network_empty_identifier,
				sizeof(collection->teams[i].identity)) != 0)
			{
				const s_match_rating_entry *team = &collection->teams[i];
				if (team->matchmaking_level != NONE)
				{
					rating = team->matchmaking_rating;
					if (rating != NONE)
					{
						short previous_level = team->matchmaking_level;
						change = matchmaking_rating_team_change((const s_match_rating_collection *)collection, i);
						long new_rating = rating + change;
						level = matchmaking_rating_get_level(new_rating, previous_level);
						first_level = new_rating >= 0 ? matchmaking_rating_get_level(new_rating, 0) : 0;
						const s_rating_counters_team *counters = &collection->team_counters[i];
						online_statistics_report_add_entry(first_level, report, (const XUID *)team->identity,
							change,
							counters->games_played, counters->games_completed, counters->games_won, level,
							k_leaderboards_per_hopper, leaderboard_ids);
					}
				}
			}
		}
	}
	matchmaking_statistics_mark_stale(NONE, hopper_index);
}

long online_stats_read(word count, XONLINE_STAT_SPEC *specs);
bool online_stats_read_result(long task_index, XONLINE_STAT_SPEC *specs, word count, byte *extra_buffer,
	word extra_size);
long online_stats_write(XONLINE_STAT_SPEC const *specs, word count);

/* Gives the time on the network clock in milliseconds. The first of the two declarations decides that the original
   compiler puts this one in line. */
static __forceinline long query_time_now();

static inline long query_time_now()
{
	return g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
}

/* Gives the time on the network clock, as network_clock_now does. The original has it here once more. */
static inline long query_time_get(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

/* Gives the milliseconds since a time on that clock, as network_clock_elapsed does. */
static inline long query_time_since(long time)
{
	return query_time_get() - time;
}

/* Gives the identifier of a hopper, or NONE without one. */
static inline long hopper_get_identifier(const s_matchmaking_hopper *hopper)
{
	long result = NONE;
	if (hopper)
		result = hopper->identifier;
	return result;
}

/* Puts what a failed read asked for back in the queue, both first requests and requests for fresh values. */
static __forceinline void statistics_read_put_back()
{
	for (long local_user_index = 0; local_user_index < k_maximum_statistics_users; local_user_index++)
		for (long hopper_index = 0; hopper_index < k_matchmaking_hopper_count; hopper_index++)
		{
			long *state = &g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].state;
			if (*state == _hopper_statistics_being_read)
				*state = _hopper_statistics_wanted;
			else if (*state == _hopper_statistics_being_read_again)
				*state = _hopper_statistics_stale;
		}
}

// Keeps the statistics of the local users up to date while signed in: reads a few hoppers at a time, along with
// the settings of cached players due for a refresh, and saves the changed settings of the local users.
// @retail 0x74aa0
void matchmaking_statistics_update(void)
{
	long i;
	if (online_logon_connected())
	{
		// Which hoppers each local user needs statistics for. Another user or team starts anew.
		for (long user_index = 0; user_index < MAXIMUM_PLAYERS_PER_MACHINE; user_index++)
		{
			s_user_hopper_statistics *user_statistics = &g_matchmaking_statistics.users[user_index];
			XUID xuid;
			long controller_index;
			s_player_properties properties;
			bool valid = false;
			if (g_network_session_interface_globals.users[user_index].valid)
			{
				xuid = g_network_session_interface_globals.users[user_index].xuid;
				if (network_session_interface_get_user_properties(user_index, &controller_index, (byte *)&properties,
					NULL) &&
					!player_slot_is_guest(controller_index) && !XOnlineIsUserGuest(xuid.dwUserFlags) &&
					xuid.dwUserFlags != k_local_user_signature)
				{
					valid = true;
					bool has_team = memcmp(properties.clan_id, g_network_empty_identifier,
						sizeof(properties.clan_id)) != 0;
					if (memcmp(&user_statistics->owner, &xuid, sizeof(xuid)) != 0 ||
						memcmp(&user_statistics->team, properties.clan_id, sizeof(properties.clan_id)) != 0)
					{
						user_statistics->owner = xuid;
						user_statistics->team = *(const XUID *)properties.clan_id;
						for (i = 0; i < k_matchmaking_hopper_count; i++)
							user_statistics->hoppers[i].state = _hopper_statistics_unused;
					}
					for (dword hopper_index = 0; hopper_index < k_matchmaking_hopper_count; hopper_index++)
					{
						s_matchmaking_hopper *hopper = matchmaking_hopper_at(hopper_index);
						if (hopper)
						{
							if (hopper->type != _matchmaking_hopper_type_teams_party_of_team || has_team)
							{
								if (user_statistics->hoppers[hopper_index].state == _hopper_statistics_unused)
									user_statistics->hoppers[hopper_index].state = _hopper_statistics_wanted;
							}
						}
						else
							user_statistics->hoppers[hopper_index].state = _hopper_statistics_unused;
					}
				}
			}
			if (!valid)
			{
				for (i = 0; i < k_matchmaking_hopper_count; i++)
					user_statistics->hoppers[i].state = _hopper_statistics_unused;
			}
		}
		// Start the next read: a few hoppers for each user, and players whose settings are to be refreshed.
		long interval;
		if (g_current_game && g_current_game->is_running && g_current_game->game_type != _game_loop_state_main_menu)
			interval = k_statistics_slow_read_interval;
		else
			interval = g_matchmaking_statistics.read_failures > k_statistics_tolerated_read_failures ?
				k_statistics_slow_read_interval : k_statistics_read_interval;
		if (g_matchmaking_statistics.read_state == _statistics_request_idle && g_matchmaking_hopper_request.kind &&
			(g_matchmaking_hopper_request.all_flags & _pending_request_has_data_flag) &&
			(!g_matchmaking_statistics.read_time || query_time_since(g_matchmaking_statistics.read_time) > interval))
		{
			long record_count, property_count;
			property_count = record_count = 0;
			long now = query_time_get();
			for (long local_user_index = 0; local_user_index < k_maximum_statistics_users; local_user_index++)
			{
				s_user_hopper_statistics *user_statistics = &g_matchmaking_statistics.users[local_user_index];
				long added = 0;
				for (long hopper_index = 0; hopper_index < k_matchmaking_hopper_count &&
					added < k_hoppers_read_per_user; hopper_index++)
				{
					// Only stale statistics wait for the reread interval.
					bool due = false;
					if (user_statistics->hoppers[hopper_index].state == _hopper_statistics_wanted)
						due = true;
					if (user_statistics->hoppers[hopper_index].state == _hopper_statistics_stale &&
						now - user_statistics->hoppers[hopper_index].time >= g_network_configuration.statistics_reread_time)
						due = true;
					if (due)
					{
						s_matchmaking_hopper *hopper = matchmaking_hopper_at(hopper_index);
						if (hopper)
						{
							// Request each clan and leaderboard pair once per batch. A duplicate stays queued.
							XUID identity;
							bool duplicate = false;
							if (hopper->type == _matchmaking_hopper_type_teams_party_of_team)
							{
								identity = user_statistics->team;
								for (long i = 0; i < record_count; i++)
								{
									const s_cache_property_record *record = &g_matchmaking_statistics.read_records[i];
									if (memcmp(&record->xuid, &identity, sizeof(identity)) == 0 &&
										record->board == hopper_get_identifier(hopper))
									{
										duplicate = true;
										break;
									}
								}
							}
							else
								identity = user_statistics->owner;
							if (!duplicate)
							{
								s_cache_property_record *record = &g_matchmaking_statistics.read_records[record_count];
								record->xuid = identity;
								record->board = hopper_get_identifier(hopper);
								record->properties = &g_matchmaking_statistics.read_properties[property_count];
								record->count = k_hopper_statistic_count;
								record_count++;
								for (long i = 0; i < k_hopper_statistic_count; i++)
								{
									s_cache_property *property =
										&g_matchmaking_statistics.read_properties[property_count];
									property->id = (word)STATISTIC_ID(i);
									property->type = XONLINE_STAT_LONG;
									property_count++;
								}
								added++;
								user_statistics->hoppers[hopper_index].state =
									user_statistics->hoppers[hopper_index].state == _hopper_statistics_wanted ?
										_hopper_statistics_being_read : _hopper_statistics_being_read_again;
							}
						}
					}
				}
			}
			// What room is left takes players whose settings are to be refreshed.
			long record_space = k_statistics_read_records - record_count;
			long property_space = k_statistics_read_properties - property_count;
			if (record_space > 0 && property_space > 0)
			{
				long records_added = 0;
				long properties_added = 0;
				long buffers_added;
				player_configuration_cache_build_read_requests(record_space,
					&g_matchmaking_statistics.read_records[record_count], property_space,
					&g_matchmaking_statistics.read_properties[property_count], k_statistics_read_names,
					g_matchmaking_statistics.read_buffers, &records_added, &properties_added, &buffers_added);
				record_count += records_added;
				property_count += properties_added;
			}
			if (record_count > 0 && property_count > 0)
			{
				long task = online_stats_read((word)record_count,
					(XONLINE_STAT_SPEC *)g_matchmaking_statistics.read_records);
				g_matchmaking_statistics.read_time = query_time_get();
				if (task != NONE)
				{
					g_matchmaking_statistics.read_task = task;
					g_matchmaking_statistics.read_record_count = record_count;
					g_matchmaking_statistics.read_property_count = property_count;
					g_matchmaking_statistics.read_state = _statistics_request_running;
				}
				else
				{
					statistics_read_put_back();
					g_matchmaking_statistics.read_failures++;
				}
			}
		}
		// Take the results of a finished read.
		if (g_matchmaking_statistics.read_state == _statistics_request_running)
		{
			switch (online_task_poll(g_matchmaking_statistics.read_task))
			{
			case _online_task_started:
			case _online_task_has_first_results:
				break;
			case _online_task_finished:
			{
				bool failed = false;
				if (online_stats_read_result(g_matchmaking_statistics.read_task,
					(XONLINE_STAT_SPEC *)g_matchmaking_statistics.read_records,
					(word)g_matchmaking_statistics.read_record_count, g_matchmaking_statistics.read_buffers,
					sizeof(g_matchmaking_statistics.read_buffers)))
				{
					for (long local_user_index = 0; local_user_index < k_maximum_statistics_users; local_user_index++)
					{
						s_user_hopper_statistics *user_statistics = &g_matchmaking_statistics.users[local_user_index];
						for (long hopper_index = 0; hopper_index < k_matchmaking_hopper_count; hopper_index++)
						{
							if (user_statistics->hoppers[hopper_index].state == _hopper_statistics_being_read ||
								user_statistics->hoppers[hopper_index].state == _hopper_statistics_being_read_again)
							{
								s_matchmaking_hopper *hopper = matchmaking_hopper_at(hopper_index);
								if (hopper)
								{
									// Count all six properties, including absent values, which become zero.
									long received = 0;
									for (i = 0; i < g_matchmaking_statistics.read_record_count; i++)
									{
										s_cache_property_record *record = &g_matchmaking_statistics.read_records[i];
										const XUID *identity =
											hopper->type == _matchmaking_hopper_type_teams_party_of_team ?
												&user_statistics->team : &user_statistics->owner;
										if (memcmp(identity, &record->xuid, sizeof(*identity)) == 0 &&
											record->board == hopper_get_identifier(hopper))
										{
											for (dword j = 0; j < record->count; j++)
											{
												s_cache_property *property = &record->properties[j];
												long value = property->type == _cache_property_none ? 0 :
													property->value;
												long index;
												if (matchmaking_hopper_find_by_identifier(record->board, &index))
													matchmaking_statistics_set_value(local_user_index, index,
														property->id - STATISTIC_ID(0), value);
												received++;
											}
										}
									}
									// An incomplete set goes back in the queue.
									if (received == k_hopper_statistic_count)
										user_statistics->hoppers[hopper_index].state = _hopper_statistics_known;
									else
									{
										if (user_statistics->hoppers[hopper_index].state == _hopper_statistics_being_read)
											user_statistics->hoppers[hopper_index].state = _hopper_statistics_wanted;
										else if (user_statistics->hoppers[hopper_index].state ==
											_hopper_statistics_being_read_again)
											user_statistics->hoppers[hopper_index].state = _hopper_statistics_stale;
										failed = true;
									}
								}
								else
									user_statistics->hoppers[hopper_index].state = _hopper_statistics_wanted;
							}
						}
					}
					// The same reply also refreshes cached player settings.
					player_configuration_cache_store_read_results(g_matchmaking_statistics.read_records,
						g_matchmaking_statistics.read_record_count);
				}
				else
				{
					statistics_read_put_back();
					failed = true;
				}
				online_task_close(g_matchmaking_statistics.read_task);
				g_matchmaking_statistics.read_task = NONE;
				g_matchmaking_statistics.read_state = _statistics_request_idle;
				g_matchmaking_statistics.read_time = query_time_get();
				if (failed)
					g_matchmaking_statistics.read_failures++;
				else
					g_matchmaking_statistics.read_failures = 0;
			}
				break;
			default:
				statistics_read_put_back();
				g_matchmaking_statistics.read_state = _statistics_request_idle;
				online_task_close(g_matchmaking_statistics.read_task);
				g_matchmaking_statistics.read_task = NONE;
				g_matchmaking_statistics.read_time = query_time_get();
				g_matchmaking_statistics.read_failures++;
				break;
			}
		}
		// Save the settings that the local users have changed.
		if (g_matchmaking_statistics.write_state == _statistics_request_idle &&
			(!g_matchmaking_statistics.write_time ||
				query_time_since(g_matchmaking_statistics.write_time) > k_statistics_write_interval))
		{
			long record_count = 0;
			long property_count = 0;
			long buffer_count;
			player_configuration_cache_build_write_requests(k_statistics_write_records,
				g_matchmaking_statistics.write_records, k_statistics_write_properties,
				g_matchmaking_statistics.write_properties, g_matchmaking_statistics.write_buffers, &record_count,
				&property_count, &buffer_count);
			if (record_count > 0 && property_count > 0)
			{
				long task = online_stats_write((const XONLINE_STAT_SPEC *)g_matchmaking_statistics.write_records,
					(word)record_count);
				g_matchmaking_statistics.write_time = query_time_get();
				if (task != NONE)
				{
					g_matchmaking_statistics.write_task = task;
					g_matchmaking_statistics.write_record_count = record_count;
					g_matchmaking_statistics.write_property_count = property_count;
					g_matchmaking_statistics.write_state = _statistics_request_running;
				}
			}
		}
		// See whether the settings have been saved.
		if (g_matchmaking_statistics.write_state == _statistics_request_running)
		{
			switch (online_task_poll(g_matchmaking_statistics.write_task))
			{
			case _online_task_started:
			case _online_task_has_first_results:
				break;
			case _online_task_finished:
				if (online_stats_write_succeeded(g_matchmaking_statistics.write_task))
					player_configuration_cache_finish_write(g_matchmaking_statistics.write_records,
						g_matchmaking_statistics.write_record_count);
				online_task_close(g_matchmaking_statistics.write_task);
				g_matchmaking_statistics.write_state = _statistics_request_idle;
				g_matchmaking_statistics.write_task = NONE;
				g_matchmaking_statistics.write_time = query_time_get();
				break;
			default:
				online_task_close(g_matchmaking_statistics.write_task);
				g_matchmaking_statistics.write_state = _statistics_request_idle;
				g_matchmaking_statistics.write_task = NONE;
				g_matchmaking_statistics.write_time = query_time_get();
				break;
			}
		}
	}
	// Without a connection nothing is known, and requests are given up.
	else
	{
		for (long local_user_index = 0; local_user_index < k_maximum_statistics_users; local_user_index++)
			for (i = 0; i < k_matchmaking_hopper_count; i++)
				g_matchmaking_statistics.users[local_user_index].hoppers[i].state = _hopper_statistics_unused;
		if (g_matchmaking_statistics.read_state == _statistics_request_running)
		{
			online_task_close(g_matchmaking_statistics.read_task);
			g_matchmaking_statistics.read_state = _statistics_request_idle;
		}
		if (g_matchmaking_statistics.write_state == _statistics_request_running)
		{
			online_task_close(g_matchmaking_statistics.write_task);
			g_matchmaking_statistics.write_state = _statistics_request_idle;
		}
		g_matchmaking_statistics.read_time = 0;
		g_matchmaking_statistics.write_time = 0;
	}
}

long online_round_report(XNKID const *session_id, ULONGLONG const *round_key,
	long count, XONLINE_STAT_PROC const *procedures, bool is_local_host, bool skip_statistics);

// Starts reporting this machine's results for the online round. The caller must first check that the round
// is registered. Pass the results starting at g_game_results.valid, or NULL to send an empty report.
// The report is also empty if the hopper is unknown, the game's ID differs from results_round_id or this
// machine is absent from the results. Incomplete results can still supply statistics, but this machine
// never reports itself as host for them. Failure to start the report ends the round.
// Skipping statistics still allows local rating changes.
// @retail 0x73ca0
void online_round_report_results(s_match_player_rating_collection *results)
{
	byte storage[k_statistics_report_size];
	bool valid = true;
	bool local_host = false;
	if (results)
	{
		s_matchmaking_hopper *hopper = matchmaking_hopper_get(results->hopper_index);
		if (!hopper || ONLINE_ROUND->results_round_id.low != results->round_id_low ||
			ONLINE_ROUND->results_round_id.high != results->round_id_high)
			valid = false;
		// The original has a loop over the players here that does nothing.
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION && valid; i++)
		{
		}
		if (valid)
		{
			long local = game_results_find_machine((s_address_table *)results,
				g_transport_and_bandwidth_globals.hardware_address);
			if (local == NONE)
				valid = false;
			else if (!results->is_incomplete)
				local_host = local == game_results_find_host_machine((byte *)results);
		}
	}
	else
		valid = false;
	long count = 0;
	const XONLINE_STAT_PROC *procedures = NULL;
	if (valid)
	{
		s_statistics_report *report = (s_statistics_report *)storage;
		online_round_build_statistics(results, report);
		count = report->operation_count;
		procedures = report->operations;
	}
	long task = online_round_report((const XNKID *)&ONLINE_ROUND->session_id,
		(const ULONGLONG *)&ONLINE_ROUND->round_key,
		count, procedures, local_host, ONLINE_ROUND->should_skip_statistics);
	if (task != NONE)
	{
		ONLINE_ROUND->task = task;
		ONLINE_ROUND->state = _online_round_state_reporting;
	}
	else
		online_round_end(_online_round_end_reason_reporting_failed);
}

long online_round_extend(XNKID const *session_id, ULONGLONG const *round_key, word seconds);

/* Follows the online round while signed in: polls the register and report tasks, and extends a registered
   round each time a third of its registration time has passed. A registered round that should end early
   is reported empty. An extension that does not start is tried again on the next update. If the service answers that
   extensions are unavailable, the round stays registered and waits for another third. Any other failure of an extension
   ends the round. */
// @retail 0x755d0
void online_round_update(void)
{
	if (g_online_logon_task_index == NONE)
		return;
	switch (online_task_get_logon_status(g_online_logon_task_index))
	{
	case _online_logon_connected:
	{
		if (ONLINE_ROUND->state == _online_round_state_registered && ONLINE_ROUND->should_end_early)
			online_round_report_results(NULL);

		// Follow the registration or the report.
		if (ONLINE_ROUND->state == _online_round_state_reporting ||
			ONLINE_ROUND->state == _online_round_state_registering)
		{
			long state = ONLINE_ROUND->state;
			long task = ONLINE_ROUND->task;
			long status = online_task_poll(task);
			if (status < 0)
				goto poll_failed;
			if (status > _online_task_has_first_results)
			{
				if (status == _online_task_finished)
				{
					switch (state)
					{
					case _online_round_state_registering:
						ONLINE_ROUND->state = _online_round_state_registered;
						ONLINE_ROUND->extend_time = network_clock_now();
						// Falls through to close the task.
					default:
						online_task_close(ONLINE_ROUND->task);
						ONLINE_ROUND->task = NONE;
						break;
					case _online_round_state_reporting:
						ONLINE_ROUND->state = _online_round_state_none;
						ONLINE_ROUND->end_reason = _online_round_end_reason_reported;
						online_task_close(ONLINE_ROUND->task);
						ONLINE_ROUND->task = NONE;
						break;
					}
				}
				else
				{
				poll_failed:
					online_task_close(task);
					ONLINE_ROUND->task = NONE;
					switch (ONLINE_ROUND->state)
					{
					case _online_round_state_registering:
						online_round_end(_online_round_end_reason_registering_failed);
						break;
					case _online_round_state_reporting:
						online_round_end(_online_round_end_reason_reporting_failed);
						break;
					}
				}
			}
		}

		// Extend the registration, or follow the task that does.
		if (ONLINE_ROUND->state == _online_round_state_registered)
		{
			long task = ONLINE_ROUND->extend_task;
			if (task == NONE)
			{
				// The registration time is in seconds, and the clock counts milliseconds.
				long interval = g_network_configuration.round_registration_time * 1000 / 3;
				long last = ONLINE_ROUND->extend_time;
				if (query_time_now() - last >= interval)
				{
					word seconds = (word)g_network_configuration.round_registration_time;
					long created = online_round_extend((const XNKID *)&ONLINE_ROUND->session_id,
						(const ULONGLONG *)&ONLINE_ROUND->round_key, seconds);
					if (created != NONE)
						ONLINE_ROUND->extend_task = created;
				}
			}
			else
			{
				long status = online_task_poll(task);
				long time;
				if (status < 0)
					goto extension_failed;
				if (status <= _online_task_has_first_results)
					return;
				if (status == _online_task_finished)
					time = network_clock_now();
				else
				{
				extension_failed:
					if (status != _online_task_failed || !online_round_extension_unavailable(task))
						online_round_end(_online_round_end_reason_extending_failed);
					time = query_time_now();
				}
				ONLINE_ROUND->extend_time = time;
				online_task_close(ONLINE_ROUND->extend_task);
				ONLINE_ROUND->extend_task = NONE;
			}
		}
		break;
	}
	}
}
