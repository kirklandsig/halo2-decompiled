// @flags /O2 /arch:SSE /Gr
/* The host advertises party and match sessions and answers probes from other machines.
   Online rounds report game results to the leaderboards. The game also keeps a local copy of
   each user's ratings, levels and counters for each matchmaking hopper. */

#include "transport_and_player_cache.h"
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

enum
{
	/* milliseconds */
	k_listing_update_interval = 60000,
	k_listing_deletion_retry_interval = 3000
};

// Starts without a listing. owner points to the session owner, and key_index is an e_session_key_index.
// @retail 0x72db0
void c_session_listing::initialize(long owner, long key_index)
{
	source = (s_listing_owner_view *)owner;
	is_active = false;
	create_task_index = NONE;
	update_task_index = NONE;
	delete_task_index = NONE;
	last_create_time = 0;
	properties_sent_ticks = 0;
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
	source = (s_listing_owner_view *)owner;
	is_active = false;
	create_task_index = NONE;
	last_create_time = 0;
	update_task_index = NONE;
	properties_sent_ticks = 0;
	delete_task_index = NONE;
	last_delete_time = 0;
	security_key_index = _session_key_party_listing;
	has_remote_listing = false;
	is_online = false;
	is_initialized = true;
}

// Gets the milliseconds between two updates of the listed properties.
// @retail 0x73790
long c_session_listing::get_update_interval()
{
	return k_listing_update_interval;
}

// The party can be listed when signed in, by the host of a session that is not only for this machine.
// The unused copy of the state matches the original's code.
// @retail 0x73820
bool c_session_listing::should_advertise()
{
	bool result = false;

	if (is_online)
	{
		if (source->mode != _session_manager_state_none)
		{
			s_listing_session_view *game = source->party_session;

			long state = game->state;

			if (SESSION_STATE_IS_HOSTING(state))
			{
				if (game->network_type != _network_session_type_offline)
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

// Advertises free places and a bit for each party size that fits, without a hopper or levels.
// A live session has a player limit of its own.
// @retail 0x73860
void c_session_listing::fill_properties(s_session_listing_properties *out)
{
	s_listing_session_view *game = source->party_session;

	memset(out, 0, sizeof(s_session_listing_properties));
	out->public_filled_count = out->public_open_count = out->private_filled_count = out->private_open_count = 0;
	out->properties.hopper_identifier = NONE;
	out->properties.average_level = NONE;
	long open_slots = MAXIMUM_PLAYERS_PER_SESSION;
	if (SESSION_STATE_IS_LIVE(game->state))
		open_slots = game->max_player_count;
	open_slots -= game->player_count;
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
	long state = source->mode;

	if (state == _session_manager_state_in_game || state == _session_manager_state_in_match)
		result = g_network_configuration.gameplay_reply_bandwidth;
	return result;
}

// Gets the milliseconds between two updates of the listed properties of a match session.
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

// Drops the pending update of the listing and unregisters the key of the listed session.
// @retail 0x72df0
void session_listing_unregister(c_session_listing *helper)
{
	if (helper->is_active)
	{
		if (helper->update_task_index != NONE)
		{
			online_task_close(helper->update_task_index);
			helper->update_task_index = NONE;
		}
		s_xnet_registry_entry *entry = SESSION_KEY_ENTRY(helper->security_key_index);
		if (entry->valid)
		{
			XNetUnregisterKey(&entry->kid);
			entry->valid = false;
		}
		helper->is_active = false;
	}
}

#pragma inline_depth(0)
// Starts listing the session online with its present properties, not more often than allowed. A listing that
// is still known to the service must be removed first.
// @retail 0x72e40
void session_listing_create(c_session_listing *helper)
{
	long last = helper->last_create_time;
	if (!last || (long)(g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount()) - last >= g_network_configuration.listing_creation_retry_time)
	{
		if (helper->create_task_index != NONE)
		{
			online_task_close(helper->create_task_index);
			helper->create_task_index = NONE;
		}
		if (helper->update_task_index != NONE)
		{
			online_task_close(helper->update_task_index);
			helper->update_task_index = NONE;
		}
		session_listing_unregister(helper);
		if (!helper->has_remote_listing)
		{
			memset(&helper->info, 0, sizeof(helper->info));
			helper->fill_properties(&helper->info.output);
			helper->create_task_index = online_match_session_create((const s_online_match_session_info *)&helper->info);
			if (helper->create_task_index == NONE)
				memset(&helper->info, 0, sizeof(helper->info));
			helper->last_create_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
		}
	}
}
#pragma inline_depth(255)

// Closes the tasks that create and update the listing. A removal that is under way is left alone.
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

struct s_session_id_bits
{
	unsigned __int64 session_id : 64;
};

// Takes the id and key of the new online listing and registers the key with the transport.
// @retail 0x72f00
void session_listing_finish_create(c_session_listing *helper)
{
	if (helper->create_task_index != NONE && online_match_session_get_info(helper->create_task_index, &helper->info))
	{
		const s_session_id *id = (const s_session_id *)&helper->info.session_id;
		if (((const s_session_id_bits *)id)->session_id != 0 && *(long *)&helper->info.key != 0)
		{
			helper->is_active = true;
			helper->has_remote_listing = true;
			if (!transport_security_register_key(helper->security_key_index, 0, false, &helper->info.session_id, &helper->info.key))
				helper->is_active = false;
		}
		if (helper->create_task_index != NONE)
		{
			online_task_close(helper->create_task_index);
			helper->create_task_index = NONE;
		}
	}
}

// Gives the session the id of its online listing, or none, when it has changed.
// @retail 0x737b0
void session_listing_store_id(c_session_listing *helper)
{
	if (helper->should_advertise())
	{
		c_network_game_session *game = (c_network_game_session *)helper->source->party_session;
		const s_session_id *previous = NULL;
		if (SESSION_STATE_IS_LIVE(game->state) && game->has_listing_id)
			previous = &game->listing_id;
		const s_session_id *current = NULL;
		if (helper->is_active)
			current = (const s_session_id *)&helper->info.session_id;
		if (current != previous && (!current || !previous || memcmp(current, previous, sizeof(*current)) != 0))
			game->set_listing_id(current);
	}
}

// Gets the points won from or lost to one opponent. first and second are the places of the player and the
// opponent (NONE is behind all others), player_level and opponent_level their levels. Equal places give 0. The points
// depend on the difference in level, and a percentage and an adjustment on the player's own level.
// @retail 0x746b0
long matchmaking_rating_change_against(long first, long second, long player_level, long opponent_level)
{
	long result = 0;
	long difference = player_level - opponent_level + 127;
	short *scale = NULL;
	short *offset;
	byte *weight;
	if (first != NONE && (second == NONE || first < second))
	{
		scale = g_network_configuration.win_points;
		offset = (short *)g_network_configuration.win_adjustments;
		weight = (byte *)g_network_configuration.win_percentages;
	}
	else if (second != NONE && (first == NONE || second < first))
	{
		scale = g_network_configuration.loss_points;
		offset = (short *)g_network_configuration.loss_adjustments;
		weight = (byte *)g_network_configuration.loss_percentages;
	}
	if (scale)
		result = scale[difference] * weight[player_level] / 100 + offset[player_level];
	return result;
}

// Finds the index of the hopper with an identifier; false if there is none.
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

// During matchmaking, the signed-in host can list a match if it also hosts the party, the party is
// gathering players and the match's player limit fits the hopper's capacity.
// @retail 0x73360
bool c_match_listing::should_advertise()
{
	bool result = false;
	if (is_online && source->mode == _session_manager_state_matchmaking)
	{
		c_network_game_session *game = (c_network_game_session *)source->party_session;
		if (game->is_session_host() && game->session_mode == _network_session_mode_matchmaking_gathering)
		{
			c_network_game_session *other = source->match_session;
			if (other->is_session_host())
			{
				long index = other->get_hopper_index();
				s_matchmaking_hopper *hopper = matchmaking_hopper_get(index);
				if (index != NONE && hopper &&
					network_session_get_maximum_players(other) <= matchmaking_hopper_get_player_capacity(hopper))
					result = true;
			}
		}
	}
	return result;
}

/* The results of a game (s_game_results from its field valid on) as the ratings read them: here only the
   teams. */
struct s_match_rating_entry
{
	bool active;
	signed char rank;                    /* the standing in the game. NONE comes after all others. */
	short score;
	short skill;                         /* the matchmaking level, or NONE */
	short unknown06;
	long value;                          /* the matchmaking rating, or NONE */
	byte team_identity[12];
};
struct s_match_rating_collection
{
	byte unknown00[0xdc4];
	s_match_rating_entry entries[MAXIMUM_PLAYERS_PER_SESSION];
};

// Averages the points won or lost against other active teams with known skill levels.
// First limits the change to keep the rating in 0 through k_maximum_rating_points, then applies the configured
// minimum and maximum changes.
// @retail 0x74720
long __stdcall matchmaking_rating_team_change(const s_match_rating_collection *collection, long selected)
{
	const s_match_rating_entry *current = &collection->entries[selected];
	long value;
	long rank;
	long skill;
	long count = 0;
	long total = 0;
	skill = current->skill;
	value = current->value;
	rank = current->rank;
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		const s_match_rating_entry *entry = &collection->entries[i];
		if (i != selected)
		{
			long other_skill = entry->skill;
			if (entry->active && other_skill != NONE)
			{
				total += matchmaking_rating_change_against(rank, entry->rank, skill, other_skill);
				count++;
			}
		}
	}
	if (count > 0)
		total /= count;
	if (total + value < 0)
		total = -value;
	if (total + value > k_maximum_rating_points)
		total = k_maximum_rating_points - value;
	return total < g_network_configuration.minimum_rating_change ? g_network_configuration.minimum_rating_change :
	(total > g_network_configuration.maximum_rating_change ? g_network_configuration.maximum_rating_change : total);
}

struct s_match_player_rating_entry
{
	bool active;
	byte unknown01[9];
	byte flags;
	byte unknown0b[0x8c - 0x0b];
	signed char team;
	byte unknown8d[7];
	long hopper_index;                   /* the one that the level and rating belong to */
	short skill;                         /* the level that counts for the points */
	short previous_level;
	long value;                          /* the rating, or NONE */
	signed char rank;
	byte unknowna1[3];
};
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
	byte unknown0a[0x36a - 0xa];
};
struct s_rating_counters_team
{
	word games_played : 15;
	word : 1;
	byte unknown02[4];
	word games_completed : 15;
	word : 1;
	word games_won : 15;
	word : 1;
	byte unknown0a[0x5a - 0xa];
};
struct s_match_player_rating_collection
{
	byte unknown00[4];
	long hopper_index;
	byte unknown08[0x12b - 8];
	bool team_mode;
	byte unknown12c[0x384 - 0x12c];
	s_match_player_rating_entry players[MAXIMUM_PLAYERS_PER_SESSION];
	s_match_rating_entry teams[MAXIMUM_PLAYERS_PER_SESSION];
	s_rating_counters_player player_counters[MAXIMUM_PLAYERS_PER_SESSION];
	byte unknown45e4[0x49e4 - 0x45e4];
	s_rating_counters_team team_counters[MAXIMUM_PLAYERS_PER_SESSION];
};

/* Averages points against active non-guest opponents on other teams in the same hopper with known
   skill levels. Team games use team ranks. The change first keeps the rating in 0 through k_maximum_rating_points,
   then the configured limits apply to the change itself. */
// @retail 0x74800
long __stdcall matchmaking_rating_player_change(const s_match_player_rating_collection *collection, long selected)
{
	long hopper_index = collection->hopper_index;
	const s_match_player_rating_entry *current = &collection->players[selected];
	long count = 0;
	long skill = current->skill;
	long team = current->team;
	long value = current->value;
	bool team_mode = collection->team_mode;
	long total = 0;
	long rank;
	if (team_mode)
		rank = collection->teams[team].rank;
	else
		rank = current->rank;
	for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
	{
		const s_match_player_rating_entry *entry = &collection->players[i];
		if (entry->hopper_index == hopper_index)
		{
			long other_skill = entry->skill;
			if (entry->active && entry->team != NONE && !(entry->flags & k_user_guest_number_mask) && other_skill != NONE)
			{
				long other_team = entry->team;
				long other_rank;
				if (team_mode)
					other_rank = collection->teams[other_team].rank;
				else
					other_rank = entry->rank;
				if (i != selected && other_team != team)
				{
					total += matchmaking_rating_change_against(rank, other_rank, skill, other_skill);
					count++;
				}
			}
		}
	}
	if (count > 0)
		total /= count;
	if (value + total < 0)
		total = -value;
	if (value + total > k_maximum_rating_points)
		total = k_maximum_rating_points - value;
	return total < g_network_configuration.minimum_rating_change ? g_network_configuration.minimum_rating_change :
	(total > g_network_configuration.maximum_rating_change ? g_network_configuration.maximum_rating_change : total);
}

// Ends an active round and closes its registration or report task. online_round_get_status
// turns the stored reason into a status.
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

// Creates the id of a new online round, if signed in; false if it could not.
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
long __stdcall online_round_get_status(long a, long b)
{
	const long *a_reference = &a;
	long result = _online_round_status_none;
	if (ONLINE_ROUND->results_round_id.low == *a_reference && ONLINE_ROUND->results_round_id.high == b)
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

// Ends any earlier online round and registers a new one for the session. A game's results belong to the round
// when they carry the same game_round_id.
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

// Sends the first update immediately, as well as changes to the party size mask or level bounds.
// Other changes wait for the update interval.
// @retail 0x73100
void session_listing_update_properties(c_session_listing *helper)
{
	s_session_listing_properties output;
	bool changed = false;
	helper->fill_properties(&output);
	long last = helper->properties_sent_ticks;
	if (!last || output.properties.party_size_mask != helper->info.output.properties.party_size_mask ||
		output.properties.adjusted_minimum_level != helper->info.output.properties.adjusted_minimum_level ||
		output.properties.maximum_level != helper->info.output.properties.maximum_level)
		changed = true;
	long now = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	if ((now - last >= helper->get_update_interval() && memcmp(&helper->info.output, &output, sizeof(output)) != 0) || changed)
	{
		helper->info.output = output;
		helper->update_task_index = online_match_session_update((const s_online_match_session_info *)&helper->info);
		helper->properties_sent_ticks = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	}
}

// Removes the listing of a session that is no longer active, and tries again after an interval. The host
// forgets the listing also if the service does not know it any more.
// @retail 0x72f60
void session_listing_update_delete(c_session_listing *helper)
{
	if (helper->delete_task_index != NONE)
	{
		bool clear = false;
		switch (online_task_poll(helper->delete_task_index))
		{
		case _online_task_started:
			break;
		case _online_task_has_first_results:
			break;
		case _online_task_finished:
			online_task_close(helper->delete_task_index);
			helper->delete_task_index = NONE;
			clear = true;
			break;
		case _online_task_failed:
			if (!online_task_continue_failed(helper->delete_task_index))
				clear = true;
			online_task_close(helper->delete_task_index);
			helper->delete_task_index = NONE;
			break;
		case _online_task_not_started:
			online_task_close(helper->delete_task_index);
			helper->delete_task_index = NONE;
			break;
		case _online_task_gone:
			clear = false;
			helper->delete_task_index = NONE;
			break;
		default:
			helper->delete_task_index = NONE;
			break;
		}
		if (clear)
		{
			memset(&helper->info, 0, sizeof(helper->info));
			helper->has_remote_listing = false;
		}
	}
	if (!helper->is_active && helper->has_remote_listing && helper->delete_task_index == NONE && helper->is_online &&
		(!helper->last_delete_time || network_clock_elapsed(helper->last_delete_time) >= k_listing_deletion_retry_interval))
	{
		bool unavailable;
		helper->delete_task_index = online_match_session_delete((const s_search_session *)&helper->info, &unavailable);
		if (unavailable)
		{
			memset(&helper->info, 0, sizeof(helper->info));
			helper->has_remote_listing = false;
		}
		helper->last_delete_time = network_clock_now();
	}
}

struct s_hopper_statistic
{
	bool valid;
	byte unknown01[3];
	long value;
};

/* What the service keeps of a player or team for each hopper. The statistic has the ID that is one higher. */
enum e_matchmaking_statistic
{
	_matchmaking_statistic_rating,
	_matchmaking_statistic_level,
	_matchmaking_statistic_highest_level,
	_matchmaking_statistic_games_played,
	_matchmaking_statistic_games_completed,
	_matchmaking_statistic_games_won,

	k_matchmaking_statistic_count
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

struct s_hopper_statistics
{
	long state;                            /* an e_hopper_statistics_state */
	long time;                             /* when they became stale */
	s_hopper_statistic values[k_matchmaking_statistic_count];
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
	k_maximum_statistics_users = 5,        /* only the first four are used */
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
s_hopper_statistics_globals g_matchmaking_statistics;
// Gets an e_matchmaking_statistic of a local user in a hopper; false unless it is known. A statistic that is
// marked stale counts as unknown until it has been read again.
// @retail 0x73a10
bool matchmaking_statistics_get_value(long hopper_index, long local_user_index, long field, long *value)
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
					*value = values->values[field].value;
				}
			}
		}
	}
	return result;
}

/* the lowest and highest value of each e_matchmaking_statistic */
const long g_matchmaking_statistic_bounds_table[k_matchmaking_statistic_count][2] =
{
	{0, k_maximum_rating_points}, {0, k_maximum_matchmaking_level}, {0, k_maximum_matchmaking_level},
	{0, 0x7fffffff}, {0, 0x7fffffff}, {0, 0x7fffffff}
};

// Gets the level for a rating; the previous level is kept until the rating falls half a level below it.
// @retail 0x74970
long matchmaking_rating_get_level(long value, long previous)
{
	long level = 0;
	for (long i = 1; i < k_maximum_matchmaking_level + 1; i++)
	{
		if (value < g_network_configuration.level_thresholds[i])
		{
			if (level == previous - 1 && value > (g_network_configuration.level_thresholds[level] + g_network_configuration.level_thresholds[level + 1]) / 2)
				level = previous;
			return level;
		}
		level++;
	}
	return level;
}

// Sets an e_matchmaking_statistic, held within its limits.
// @retail 0x749b0
void matchmaking_statistics_set_value(long local_user_index, long hopper_index, long index, long value)
{
	if (value < g_matchmaking_statistic_bounds_table[index][0])
		value = g_matchmaking_statistic_bounds_table[index][0];
	else if (value > g_matchmaking_statistic_bounds_table[index][1])
		value = g_matchmaking_statistic_bounds_table[index][1];
	if (!g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[index].valid || value != g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[index].value)
	{
		g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[index].value = value;
		g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[index].valid = true;
	}
}

// Adds an amount to a statistic that is known, held within its limits.
// @retail 0x74a00
void matchmaking_statistics_add_value(long local_user_index, long hopper_index, long index, long amount)
{
	if (g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[index].valid && amount)
	{
		long value = g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[index].value + amount;
		if (value < g_matchmaking_statistic_bounds_table[index][0])
			value = g_matchmaking_statistic_bounds_table[index][0];
		else if (value > g_matchmaking_statistic_bounds_table[index][1])
			value = g_matchmaking_statistic_bounds_table[index][1];
		g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[index].value = value;
	}
}

// Raises a statistic that is known to a value, if that is higher.
// @retail 0x74a60
void matchmaking_statistics_raise_value(long local_user_index, long hopper_index, long index, long value)
{
	if (g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[index].valid)
	{
		long bounded = g_matchmaking_statistic_bounds_table[index][0];
		if (value >= bounded)
		{
			bounded = g_matchmaking_statistic_bounds_table[index][1];
			if (value <= bounded)
				bounded = value;
		}
		if (bounded > g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[index].value)
			g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].values[index].value = bounded;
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
			g_matchmaking_statistics.users[i].hoppers[hopper_index].time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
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
void session_listing_update_probe_reply(c_session_listing *helper)
{
	byte data[k_probe_reply_capacity];
	if (helper->listening && !helper->is_active)
	{
		if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
			XNetQosListen(&helper->info.session_id, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE);
		helper->listening = false;
	}
	if (helper->is_active)
	{
		if (!helper->listening)
		{
			helper->listen_time = 0;
			if (g_transport_and_bandwidth_globals.are_qos_attempts_available &&
				XNetQosListen(&helper->info.session_id, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0)
			{
				if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
					XNetQosListen(&helper->info.session_id, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE | k_probe_listen_set_data);
				helper->listening = true;
			}
		}
		if (!helper->listening)
			return;
		long last = helper->listen_time;
		if (!last || (long)(g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount()) - last >= g_network_configuration.probe_reply_update_time)
		{
			long size = helper->write_probe_reply(sizeof(data), data);
			if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
				XNetQosListen(&helper->info.session_id, size > 0 ? data : NULL, size, 0,
					XNET_QOS_LISTEN_ENABLE | k_probe_listen_set_data);
			long rate = helper->get_probe_bandwidth();
			if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
				XNetQosListen(&helper->info.session_id, NULL, 0, rate, XNET_QOS_LISTEN_ENABLE | k_probe_listen_set_bandwidth);
			helper->listen_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
		}
	}
}

/* Report operations refer to statistics in attributes. The caller provides room for the full
   operations array at the end of the buffer. */
struct s_query_batch
{
	long attribute_count;
	long unused04;
	XONLINE_STAT attributes[16 * 14];              /* 14 for each player or team */
	long operation_count;
	long unused_e0c;
	XONLINE_STAT_PROC operations[1];
};

/* The room that online_round_report_results has for a batch. */
enum { k_query_batch_size = 0xc090 };

static inline void query_stat_set(XONLINE_STAT *stat, word id, long value)
{
	stat->wID = id;
	stat->type = XONLINE_STAT_LONG;
	stat->lValue = value;
}

static inline void query_conditional_set(XONLINE_STAT_PROC *procedure, const XUID *xuid,
	dword leaderboard, byte comparison, const XONLINE_STAT *stat)
{
	procedure->wProcedureID = XONLINE_STAT_PROCID_CONDITIONAL;
	procedure->Conditional.xuid = *xuid;
	procedure->Conditional.dwLeaderBoardID = leaderboard;
	procedure->Conditional.bComparisonType = comparison;
	procedure->Conditional.StatToCompare = *stat;
}

static inline void query_update_set(XONLINE_STAT_PROC *procedure, word procedure_id, const XUID *xuid,
	dword leaderboard, dword conditional_index, dword stat_count, XONLINE_STAT *stats)
{
	procedure->wProcedureID = procedure_id;
	procedure->Update.dwConditionalIndex = conditional_index;
	procedure->Update.dwLeaderBoardID = leaderboard;
	procedure->Update.xuid = *xuid;
	procedure->Update.dwNumStats = stat_count;
	procedure->Update.pStats = stats;
}

/* The ID that the service has for an e_matchmaking_statistic. */
#define STATISTIC_ID(statistic) ((statistic) + 1)

enum
{
	k_rating_total_statistic_id = 0xfffe,      /* gets the rating once more, in 64 bits */
	k_new_entry_statistic_count = 7,
	k_changed_statistic_count = 5
};

// Adds the steps that report one player or team on each of the leaderboards. Without an entry, one is created
// with the change of the rating as the rating, and with first_level. An existing entry gets the level, raises
// its highest level, and adds the changes.
// @retail 0x73e00
void online_statistics_batch_add_player(long first_level, s_query_batch *batch, const XUID *xuid, long rating_change,
	long games_played, long games_completed, long games_won, long level, long leaderboard_count, const long *leaderboards)
{
	long attribute_count = batch->attribute_count;
	long operation_count = batch->operation_count;
	XONLINE_STAT *new_entry = &batch->attributes[attribute_count];
	new_entry[0].wID = k_rating_total_statistic_id;
	new_entry[0].type = XONLINE_STAT_LONGLONG;
	new_entry[0].llValue = rating_change;
	query_stat_set(&new_entry[1], STATISTIC_ID(_matchmaking_statistic_rating), rating_change);
	query_stat_set(&new_entry[2], STATISTIC_ID(_matchmaking_statistic_games_played), games_played);
	query_stat_set(&new_entry[3], STATISTIC_ID(_matchmaking_statistic_games_completed), games_completed);
	query_stat_set(&new_entry[4], STATISTIC_ID(_matchmaking_statistic_games_won), games_won);
	query_stat_set(&new_entry[5], STATISTIC_ID(_matchmaking_statistic_level), first_level);
	query_stat_set(&new_entry[6], STATISTIC_ID(_matchmaking_statistic_highest_level), first_level);
	attribute_count += k_new_entry_statistic_count;
	XONLINE_STAT *changes = &batch->attributes[attribute_count];
	changes[0].wID = k_rating_total_statistic_id;
	changes[0].type = XONLINE_STAT_LONGLONG;
	changes[0].llValue = rating_change;
	query_stat_set(&changes[1], STATISTIC_ID(_matchmaking_statistic_rating), rating_change);
	query_stat_set(&changes[2], STATISTIC_ID(_matchmaking_statistic_games_played), games_played);
	query_stat_set(&changes[3], STATISTIC_ID(_matchmaking_statistic_games_completed), games_completed);
	query_stat_set(&changes[4], STATISTIC_ID(_matchmaking_statistic_games_won), games_won);
	attribute_count += k_changed_statistic_count;
	XONLINE_STAT *new_level = &batch->attributes[attribute_count];
	query_stat_set(new_level, STATISTIC_ID(_matchmaking_statistic_level), level);
	attribute_count++;
	XONLINE_STAT *highest_level = &batch->attributes[attribute_count];
	query_stat_set(highest_level, STATISTIC_ID(_matchmaking_statistic_highest_level), level);
	attribute_count++;
	for (long i = 0; i < leaderboard_count; i++)
	{
		long leaderboard = leaderboards[i];
		if (leaderboard != NONE)
		{
			// An update names its condition by the condition's index, counted from one.
			XONLINE_STAT_PROC *procedure = &batch->operations[operation_count];
			long no_entry_condition = ++operation_count;
			query_conditional_set(procedure, xuid, leaderboard, XONLINE_STAT_COMPTYPE_NOT_EXISTS, new_entry);
			procedure = &batch->operations[operation_count];
			long entry_condition = ++operation_count;
			query_conditional_set(procedure, xuid, leaderboard, XONLINE_STAT_COMPTYPE_EXISTS, new_level);
			procedure = &batch->operations[operation_count];
			long lower_highest_level_condition = ++operation_count;
			query_conditional_set(procedure, xuid, leaderboard, XONLINE_STAT_COMPTYPE_LESS, highest_level);
			procedure = &batch->operations[operation_count++];
			query_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_REPLACE, xuid, leaderboard, no_entry_condition,
				k_new_entry_statistic_count, new_entry);
			procedure = &batch->operations[operation_count++];
			query_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_REPLACE, xuid, leaderboard, entry_condition, 1, new_level);
			procedure = &batch->operations[operation_count++];
			query_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_REPLACE, xuid, leaderboard,
				lower_highest_level_condition, 1, highest_level);
			procedure = &batch->operations[operation_count++];
			query_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_INCREMENT, xuid, leaderboard, entry_condition,
				k_changed_statistic_count, changes);
		}
	}
	batch->operation_count = operation_count;
	batch->attribute_count = attribute_count;
}

// Updates the listing and gives the session the id of it.
// @retail 0x737a0
void c_party_listing::update()
{
	c_session_listing::update();
	session_listing_store_id(this);
}

// Updates the listing: creates it when the session should be listed, follows the running tasks, sends changed
// properties, and drops it when an update failed or the session should no longer be listed.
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
	bool active = should_advertise();
	if (!is_active && create_task_index == NONE && active)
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
		if (!active)
			session_listing_unregister(this);
		if (is_active && update_task_index == NONE)
			session_listing_update_properties(this);
	}
	session_listing_update_probe_reply(this);
}

#include "language.h"
/* A field of an s_matchmaking_ratings that is kept as an array of longs. */
#define RATINGS_LONG(ratings, field) ((ratings)[offsetof(s_matchmaking_ratings, field) / sizeof(long)])

#pragma inline_depth(0)
// Builds the description of the match session, laid out as s_session_description_payload: version, language,
// id and key, the host's address and bandwidth, the players and free slots, the hopper and the levels.
// @retail 0x73530
void matchmaking_session_build_description(c_session_listing *helper, void *description)
{
	c_network_game_session *session = helper->source->match_session;
	long member = session->host_member_index;
	long hopper_index = NONE;
	if (SESSION_STATE_IS_LIVE(session->state))
		hopper_index = session->matchmaking_list_index;
	s_matchmaking_hopper *hopper = matchmaking_hopper_get(hopper_index);
	byte *bytes = (byte *)description;
	memset(bytes, 0, sizeof(s_session_description_payload));
	*(word *)(bytes + offsetof(s_session_description_payload, uses_local_transport)) = 0;
	*(long *)(bytes + offsetof(s_session_description_payload, build)) = k_game_build_number;
	*(long *)(bytes + offsetof(s_session_description_payload, compatible_build)) = k_game_build_number;
	*(word *)(bytes + offsetof(s_session_description_payload, version)) = k_session_description_version;
	*(long *)(bytes + offsetof(s_session_description_payload, protocol)) = k_network_session_protocol;
	s_session_description_payload *output = (s_session_description_payload *)description;
	long language = g_game_language;
	if (language == NONE)
	{
		language = language_from_console_setting(XGetLanguage());
		g_game_language = language;
	}
	if (SESSION_STATE_IS_LIVE(session->state))
		language = session->language;
	output->language = language;
	XNKEY *key = (XNKEY *)(bytes + offsetof(s_session_description_payload, session_key));
	s_session_id *id = (s_session_id *)(bytes + offsetof(s_session_description_payload, session_id));
	if (session->state && session->has_session_key)
	{
		if (id)
			*id = *(s_session_id *)&session->session_id_low;
		if (key)
			*key = *(XNKEY *)session->session_key;
	}
	memcpy(output->host_address, session->members[member].words, sizeof(XNADDR));
	output->matchmaking_list_index = hopper_index;
	long started = session->creation_time;
	output->elapsed_time = time(NULL) - started;
	long ratings[sizeof(s_matchmaking_ratings) / sizeof(long)];
	if (matchmaking_session_rate_players(session, (s_matchmaking_ratings *)ratings))
	{
		network_session_choose_best_host(member, (const s_member_quality_collection *)&session->membership_version,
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
		if (minimum != NONE)
			output->adjusted_minimum_level = minimum > matchmaking_hopper_lowest_matched_rating(RATINGS_LONG(ratings,
				maximum), hopper) ? minimum :
				matchmaking_hopper_lowest_matched_rating(RATINGS_LONG(ratings, maximum), hopper);
		else
			output->adjusted_minimum_level = NONE;
		output->available_slot_count = available;
		output->group_count = 0;
		if (hopper->type == _matchmaking_hopper_type_teams_party_of_team)
		{
			long group_count = RATINGS_LONG(ratings, group_count);
			output->group_count = group_count;
			if (group_count > 0)
			{
				struct s_group_identity { dword words[3]; };
				for (long i = 0; i < group_count; i++)
					((s_group_identity *)(bytes + offsetof(s_session_description_payload, identities)))[i] =
						((const s_group_identity *)&RATINGS_LONG(ratings, group_identities))[i];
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
	out->properties.hopper_identifier = description.matchmaking_list_index;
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
long c_match_listing::write_probe_reply(long size, void *data)
{
	s_session_description_payload description;
	s_bitstream stream;
	stream.data = (byte *)data;
	stream.size_in_bytes = size;
	long result = 0;
	matchmaking_session_build_description((c_session_listing *)this, &description);
	stream.byte_alignment = 1;
	stream.mode = _bitstream_mode_writing;
	memset(data, 0, size);
	stream.bit_position = 0;
	stream.checkpoint_count = 0;
	stream.error = false;
	stream.discarded_bit_count = 0;
	stream.rollback_count = 0;
	matchmaking_session_encode(&stream, &description);
	if (stream.bit_position <= (stream.size_in_bytes << 3))
		result = (stream.bit_position + 7) / 8;
	return result;
}

/* The values of an s_rating_summary. */
enum e_rating_summary_value
{
	_rating_summary_host_machine,
	_rating_summary_local_machine,
	_rating_summary_hopper_index,
	_rating_summary_score,
	_rating_summary_rank,
	_rating_summary_rating,
	_rating_summary_rating_change,
	_rating_summary_level,
	_rating_summary_games_played,
	_rating_summary_games_completed,
	_rating_summary_games_won,
	_rating_summary_team,
	_rating_summary_team_score,
	_rating_summary_team_rank,

	k_rating_summary_value_count
};

/* The game fills in this summary for each rated player but never reads it. */
struct s_rating_summary
{
	ULONGLONG round_id;
	long values[k_rating_summary_value_count];
	char identity[64];
	char name[64];
};

enum
{
	/* of the results */
	k_results_is_incomplete_offset = 0x2,
	k_results_round_id_offset = 0x130,          /* in two halves */

	/* of an s_match_player_rating_entry */
	k_rated_player_user_id_offset = 0x2,        /* an XUID */
	k_rated_player_name_offset = 0x10,
	k_rated_player_score_offset = 0xa2,

	k_leaderboards_per_hopper = 3,
	k_leaderboard_group_size = 32               /* the leaderboards of all hoppers of one kind */
};

#define RATED_PLAYER_USER_FLAGS(player) \
	(*(const dword *)((const byte *)(player) + (k_rated_player_user_id_offset + (long)offsetof(XUID, dwUserFlags))))

// Reports the teams where a party is a team, and the players elsewhere. A hopper has three leaderboards.
// Updates cached player statistics immediately and marks all known entries for this hopper stale.
// @retail 0x741f0
void __stdcall online_round_build_statistics(s_match_player_rating_collection *collection, s_query_batch *batch)
{
	long value, change, level, first_level;
	long hopper_index = collection->hopper_index;
	s_matchmaking_hopper *hopper = matchmaking_hopper_get(hopper_index);
	batch->attribute_count = 0;
	batch->operation_count = 0;
	long leaderboard_ids[k_leaderboards_per_hopper] = { hopper->identifier, hopper->identifier + k_leaderboard_group_size,
		hopper->identifier + 2 * k_leaderboard_group_size };
	if (hopper->type != _matchmaking_hopper_type_teams_party_of_team)
	{
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; ++i)
		{
			const s_match_player_rating_entry *player = &collection->players[i];
			if (!player->active || player->team == NONE || (RATED_PLAYER_USER_FLAGS(player) & k_user_guest_number_mask))
				continue;
			long skill = player->previous_level;
			value = player->value;
			if (RATED_PLAYER_USER_FLAGS(player) != k_local_user_signature &&
				player->hopper_index == hopper_index && skill != NONE && value != NONE)
			{
				change = matchmaking_rating_player_change(collection, i);
				value += change;
				level = matchmaking_rating_get_level(value, skill);
				first_level = value >= 0 ? matchmaking_rating_get_level(value, 0) : 0;
				long games_won = collection->player_counters[i].games_won;
				long games_played = collection->player_counters[i].games_played;
				long games_completed = collection->player_counters[i].games_completed;
				for (long local_user_index = 0; local_user_index < k_maximum_statistics_users; local_user_index++)
				{
					if (g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].state == _hopper_statistics_known &&
						memcmp((const byte *)&g_matchmaking_statistics.users[local_user_index] + offsetof(s_user_hopper_statistics, owner),
							(const byte *)player + k_rated_player_user_id_offset, sizeof(XUID)) == 0)
					{
						matchmaking_statistics_add_value(local_user_index, hopper_index, _matchmaking_statistic_rating, change);
						matchmaking_statistics_set_value(local_user_index, hopper_index, _matchmaking_statistic_level, level);
						if (games_played)
							matchmaking_statistics_add_value(local_user_index, hopper_index,
								_matchmaking_statistic_games_played, games_played);
						if (games_completed)
							matchmaking_statistics_add_value(local_user_index, hopper_index,
								_matchmaking_statistic_games_completed, games_completed);
						if (games_won)
							matchmaking_statistics_add_value(local_user_index, hopper_index,
								_matchmaking_statistic_games_won, games_won);
						matchmaking_statistics_raise_value(local_user_index, hopper_index,
							_matchmaking_statistic_highest_level, level);
						matchmaking_statistics_mark_stale(local_user_index, hopper_index);
					}
				}
				s_rating_summary summary = { 0 };
				summary.values[_rating_summary_host_machine] = game_results_find_host_machine((byte *)collection);
				summary.values[_rating_summary_local_machine] = game_results_find_machine((s_address_table *)collection, g_transport_and_bandwidth_globals.hardware_address);
				summary.values[_rating_summary_hopper_index] = hopper_index;
				summary.round_id = *(const ULONGLONG *)((byte *)collection + k_results_round_id_offset);
				const XUID *identity = (const XUID *)((const byte *)player + k_rated_player_user_id_offset);
				const char *identity_string = player_identity_to_string((const byte *)identity);
				strncpy(summary.identity, identity_string, sizeof(summary.identity));
				summary.identity[sizeof(summary.identity) - 1] = 0;
				const word *source = (const word *)((const byte *)player + k_rated_player_name_offset);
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
				summary.values[_rating_summary_score] = *(const short *)((const byte *)player + k_rated_player_score_offset);
				summary.values[_rating_summary_rank] = player->rank;
				summary.values[_rating_summary_rating] = value;
				summary.values[_rating_summary_rating_change] = change;
				summary.values[_rating_summary_level] = level;
				summary.values[_rating_summary_games_played] = games_played;
				summary.values[_rating_summary_games_completed] = games_completed;
				summary.values[_rating_summary_games_won] = games_won;
				summary.values[_rating_summary_team] = player->team;
				summary.values[_rating_summary_team_score] = collection->teams[player->team].score;
				summary.values[_rating_summary_team_rank] = collection->teams[player->team].rank;
				online_statistics_batch_add_player(first_level, batch, identity, change, games_played,
					games_completed, games_won, level, k_leaderboards_per_hopper, leaderboard_ids);
			}
		}
	}
	else
	{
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
			if (collection->teams[i].active && memcmp(collection->teams[i].team_identity, g_network_empty_identifier,
				sizeof(collection->teams[i].team_identity)) != 0)
			{
				const s_match_rating_entry *team = &collection->teams[i];
				if (team->skill != NONE)
				{
					value = team->value;
					if (value != NONE)
					{
						short skill = team->skill;
						change = matchmaking_rating_team_change((const s_match_rating_collection *)collection, i);
						long adjusted = value + change;
						level = matchmaking_rating_get_level(adjusted, skill);
						first_level = adjusted >= 0 ? matchmaking_rating_get_level(adjusted, 0) : 0;
						const s_rating_counters_team *stats = &collection->team_counters[i];
						online_statistics_batch_add_player(first_level, batch, (const XUID *)team->team_identity, change,
							stats->games_played, stats->games_completed, stats->games_won, level,
								k_leaderboards_per_hopper, leaderboard_ids);
					}
				}
			}
		}
	}
	matchmaking_statistics_mark_stale(NONE, hopper_index);
}

long online_stats_read(word count, XONLINE_STAT_SPEC *specs);
bool online_stats_read_result(long task_index, XONLINE_STAT_SPEC *specs, word count, byte *extra_buffer, word extra_size);
long online_stats_write(XONLINE_STAT_SPEC const *specs, word count);

/* the properties of a local user, as far as this file reads them */
struct s_user_properties
{
	byte unknown00[0x70];
	XUID team;
	byte unknown7c[0x90 - 0x7c];
};

static __forceinline long query_time_now();

static inline long query_time_now()
{
	return g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
}

/* the same as network_clock_now and network_clock_elapsed. The original has them here once more. */
static inline long query_time_get(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

static inline long query_time_since(long time)
{
	return query_time_get() - time;
}

/* the identifier of a hopper, or NONE without one */
static inline long hopper_get_identifier(const s_matchmaking_hopper *hopper)
{
	long result = NONE;
	if (hopper)
		result = hopper->identifier;
	return result;
}

/* A failed read puts both initial requests and requests for fresh values back in the queue. */
static __forceinline void query_restore_pending()
{
	for (long local_user_index = 0; local_user_index < k_maximum_statistics_users; local_user_index++)
		for (long hopper_index = 0; hopper_index < k_matchmaking_hopper_count; hopper_index++)
		{
		long *state = &g_matchmaking_statistics.users[local_user_index].hoppers[hopper_index].state;
		if (*state == _hopper_statistics_being_read) *state = _hopper_statistics_wanted;
		else if (*state == _hopper_statistics_being_read_again) *state = _hopper_statistics_stale;
		}
}

// Keeps the statistics of the local users up to date while signed in: reads a few hoppers at a time, along with
// the settings of recently met players, and saves the changed settings of the local users.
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
			s_user_properties properties;
			bool valid = false;
			if (g_network_session_interface_globals.users[user_index].valid)
			{
				xuid = g_network_session_interface_globals.users[user_index].xuid;
				if (network_session_interface_get_user_properties(user_index, &controller_index, (byte *)&properties, NULL) &&
					!player_slot_is_guest(controller_index) && !XOnlineIsUserGuest(xuid.dwUserFlags) &&
						xuid.dwUserFlags != k_local_user_signature)
				{
					valid = true;
					bool has_team = memcmp(&properties.team, g_network_empty_identifier, sizeof(properties.team)) != 0;
					if (memcmp(&user_statistics->owner, &xuid, sizeof(xuid)) != 0 ||
						memcmp(&user_statistics->team, &properties.team, sizeof(properties.team)) != 0)
					{
						user_statistics->owner = xuid;
						user_statistics->team = properties.team;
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
		if (g_matchmaking_statistics.read_state == _statistics_request_idle && g_matchmaking_hopper_request.count &&
			(g_matchmaking_hopper_request.flags & _pending_request_has_data_flag) &&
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
							// Users of the same team need its statistics only once.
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
								record->count = k_matchmaking_statistic_count;
								record_count++;
								for (long i = 0; i < k_matchmaking_statistic_count; i++)
								{
									s_cache_property *property = &g_matchmaking_statistics.read_properties[property_count];
									property->id = (word)STATISTIC_ID(i);
									property->type = XONLINE_STAT_LONG;
									property_count++;
								}
								added++;
								user_statistics->hoppers[hopper_index].state = user_statistics->hoppers[hopper_index].state == _hopper_statistics_wanted ?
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
				player_configuration_cache_build_read_requests(record_space, &g_matchmaking_statistics.read_records[record_count], property_space,
					&g_matchmaking_statistics.read_properties[property_count], k_statistics_read_names,
						g_matchmaking_statistics.read_buffers, &records_added, &properties_added, &buffers_added);
				record_count += records_added;
				property_count += properties_added;
			}
			if (record_count > 0 && property_count > 0)
			{
				long task = online_stats_read((word)record_count, (XONLINE_STAT_SPEC *)g_matchmaking_statistics.read_records);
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
					query_restore_pending();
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
									// The state is known only if every statistic of the hopper came back.
									long received = 0;
									for (i = 0; i < g_matchmaking_statistics.read_record_count; i++)
									{
										s_cache_property_record *record = &g_matchmaking_statistics.read_records[i];
										const XUID *identity = hopper->type == _matchmaking_hopper_type_teams_party_of_team ? &user_statistics->team : &user_statistics->owner;
										if (memcmp(identity, &record->xuid, sizeof(*identity)) == 0 &&
											record->board == hopper_get_identifier(hopper))
										{
											for (dword j = 0; j < record->count; j++)
											{
												s_cache_property *property = &record->properties[j];
												long value = property->type == _cache_property_none ? 0 : property->value;
												long index;
												if (matchmaking_hopper_find_by_identifier(record->board, &index))
													matchmaking_statistics_set_value(local_user_index, index,
														property->id - STATISTIC_ID(0), value);
												received++;
											}
										}
									}
									if (received == k_matchmaking_statistic_count)
										user_statistics->hoppers[hopper_index].state = _hopper_statistics_known;
									else
									{
										if (user_statistics->hoppers[hopper_index].state == _hopper_statistics_being_read)
											user_statistics->hoppers[hopper_index].state = _hopper_statistics_wanted;
										else if (user_statistics->hoppers[hopper_index].state == _hopper_statistics_being_read_again)
											user_statistics->hoppers[hopper_index].state = _hopper_statistics_stale;
										failed = true;
									}
								}
								else
									user_statistics->hoppers[hopper_index].state = _hopper_statistics_wanted;
							}
						}
					}
					player_configuration_cache_store_read_results(g_matchmaking_statistics.read_records,
						g_matchmaking_statistics.read_record_count);
				}
				else
				{
					query_restore_pending();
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
				query_restore_pending();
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
			player_configuration_cache_build_write_requests(k_statistics_write_records, g_matchmaking_statistics.write_records,
				k_statistics_write_properties, g_matchmaking_statistics.write_properties, g_matchmaking_statistics.write_buffers,
				&record_count, &property_count, &buffer_count);
			if (record_count > 0 && property_count > 0)
			{
				long task = online_stats_write((const XONLINE_STAT_SPEC *)g_matchmaking_statistics.write_records, (word)record_count);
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
		if (g_matchmaking_statistics.write_state == _statistics_request_running)
		{
			switch (online_task_poll(g_matchmaking_statistics.write_task))
			{
			case _online_task_started:
			case _online_task_has_first_results:
				break;
			case _online_task_finished:
				if (online_stats_write_succeeded(g_matchmaking_statistics.write_task))
					player_configuration_cache_finish_write(g_matchmaking_statistics.write_records, g_matchmaking_statistics.write_record_count);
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

// Sends an empty report if results are missing, the hopper is unknown, the round ID differs or
// this machine is absent from the results. Failure to start the report ends the round.
// @retail 0x73ca0
void online_round_report_results(byte *results)
{
	byte storage[k_query_batch_size];
	bool valid = true;
	bool local_host = false;
	if (results)
	{
		s_matchmaking_hopper *hopper = matchmaking_hopper_get(*(long *)(results + offsetof(s_match_player_rating_collection, hopper_index)));
		if (!hopper || ONLINE_ROUND->results_round_id.low != *(long *)(results + k_results_round_id_offset) ||
			ONLINE_ROUND->results_round_id.high != *(long *)(results + k_results_round_id_offset + 4))
			valid = false;
		// The empty loop matches the original's code.
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION && valid; i++) {}
			if (valid)
		{
			long local = game_results_find_machine((s_address_table *)results,
				g_transport_and_bandwidth_globals.hardware_address);
			if (local == NONE)
				valid = false;
			else if (!results[k_results_is_incomplete_offset])
				local_host = local == game_results_find_host_machine(results);
		}
	}
	else
		valid = false;
	long count = 0;
	const XONLINE_STAT_PROC *procedures = NULL;
	if (valid)
	{
		s_query_batch *batch = (s_query_batch *)storage;
		online_round_build_statistics((s_match_player_rating_collection *)results, batch);
		count = batch->operation_count;
		procedures = (const XONLINE_STAT_PROC *)batch->operations;
	}
	long task = online_round_report((const XNKID *)&ONLINE_ROUND->session_id, (const ULONGLONG *)&ONLINE_ROUND->round_key,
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
   round each time a third of its registration time has passed. A round that should end early is reported
   empty. */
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
		if (ONLINE_ROUND->state == _online_round_state_reporting || ONLINE_ROUND->state == _online_round_state_registering)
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
					default:
						/* Registration falls through to close the task. */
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
		if (ONLINE_ROUND->state == _online_round_state_registered)
		{
			long task = ONLINE_ROUND->extend_task;
			if (task == NONE)
			{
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
					if (status != _online_task_failed || !online_task_service_unavailable(task))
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
