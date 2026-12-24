// @flags /O2 /arch:SSE /Gr
/* The online listing of a session (created, kept up to date, answered for when others probe it, and removed),
   the ratings and levels of matchmaking with the statistics they are stored in, and the online rounds to
   which a finished game reports its results. */

#include "transport_and_player_cache.h"
#include <string.h>
#include "base_definitions.h"
#include "network_configuration_records.h"
#include "network_session_records.h"
#include "globals.h"
#include <xtl.h>
#include <xonline.h>

#include "session_searches.h"
#include "online_tasks.h"

/* In the listing classes, ba tells that the listing is made and its key registered, and lc is the task that
   creates it. */

// Starts without a listing; a is the owner of the sessions, b the place of the listing's key in the key
// registry.
// @retail 0x72db0
void c_helper_a::v0(long a, long b)
{
	source = (s_helper_source *)a;
	ba = 0;
	lc = NONE;
	update_task_index = NONE;
	delete_task_index = NONE;
	last_create_time = 0;
	properties_sent_ticks = 0;
	last_delete_time = 0;
	security_key_index = b;
	has_remote_listing = 0;
	is_online = 0;
	is_initialized = 1;
}

// The same start as c_helper_a::v0, with place 3 of the key registry.
// @retail 0x73750
void c_helper_update::v8(long a)
{
	source = (s_helper_source *)a;
	ba = 0;
	lc = NONE;
	last_create_time = 0;
	update_task_index = NONE;
	properties_sent_ticks = 0;
	delete_task_index = NONE;
	last_delete_time = 0;
	security_key_index = 3;
	has_remote_listing = 0;
	is_online = 0;
	is_initialized = 1;
}

// Gets the milliseconds between two updates of the listed properties.
// @retail 0x73790
long c_helper_a::v4()
{
	return 60000;
}

// Tells whether the session should be listed now: signed in, and this machine hosts a session of a network
// type other than 0. The unused copy of the mode is written this way to match the original's code.
// @retail 0x73820
bool c_helper_a::v7()
{
	bool result = false;

	if (is_online)
	{
		if (source->type != 0)
		{
			s_helper_game *game = source->game;

			long mode = game->mode;

			if (mode == 5 || mode == 6 || mode == 7 || mode == 8)
			{
				if (game->network_type != 0)
					result = true;
			}
			else
			{
				volatile long unused_mode = mode;
			}
		}
	}
	return result;
}

// Gets the properties to list: only the free places (of 16 without a live session) and a bit for each party
// size that still fits. No hopper and no levels.
// @retail 0x73860
void c_helper_a::v3(s_helper_output *out)
{
	s_helper_game *game = source->game;

	memset(out, 0, sizeof(s_helper_output));
	out->public_filled_count = out->public_open_count = out->private_filled_count = out->lc = 0;
	out->playlist_slot = NONE;
	out->average_level = NONE;
	long bits = 16;
	if (game->mode > 2 && game->mode <= 8)
		bits = game->max_player_count;
	bits -= game->player_count;
	out->session_age = 0;
	out->adjusted_minimum_level = NONE;
	out->maximum_level = NONE;
	out->available_slot_count = bits;
	out->party_size_mask = (1 << bits) - 1;
}

// Gets the bandwidth for probe replies, which differs while the owner is in state 3 or 8.
// @retail 0x738d0
long c_helper_a::v6()
{
	long result = g_network_configuration.party_reply_bandwidth;
	long type = source->type;

	if (type == 3 || type == 8)
		result = g_network_configuration.gameplay_reply_bandwidth;
	return result;
}

// Gets the milliseconds between two updates of the listed properties of a match session.
// @retail 0x73350
long c_helper_b::v4()
{
	return g_network_configuration.match_listing_update_time;
}

// Gets the bandwidth for probe replies of a match session.
// @retail 0x73470
long c_helper_b::v6()
{
	return g_network_configuration.match_reply_bandwidth;
}

void online_task_close(long task_index);

struct s_xnet_registry_entry
{
	bool valid;
	byte unknown1[7];
	XNKID kid;
	XNKEY key;
};

// Drops the pending update of the listing and unregisters the key of the listed session.
// @retail 0x72df0
void session_listing_unregister(c_helper_a *helper)
{
	if (helper->ba)
	{
		if (helper->update_task_index != NONE)
		{
			online_task_close(helper->update_task_index);
			helper->update_task_index = NONE;
		}
		s_xnet_registry_entry *entry = &(*(s_xnet_registry_entry (*)[8])g_transport_and_bandwidth_globals.key_registry)[helper->security_key_index];
		if (entry->valid)
		{
			XNetUnregisterKey(&entry->kid);
			entry->valid = false;
		}
		helper->ba = false;
	}
}

struct s_online_match_session;
long online_match_session_create(const s_online_match_session *session);

#pragma inline_depth(0)
// Starts listing the session online with its present properties, not more often than allowed. A listing that
// is still known to the service must be removed first.
// @retail 0x72e40
void session_listing_create(c_helper_a *helper)
{
	long last = helper->last_create_time;
	if (!last || (long)(g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount()) - last >= g_network_configuration.listing_creation_retry_time)
	{
		if (helper->lc != NONE)
		{
			online_task_close(helper->lc);
			helper->lc = NONE;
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
			helper->v3(&helper->info.output);
			helper->lc = online_match_session_create((const s_online_match_session *)&helper->info);
			if (helper->lc == NONE) memset(&helper->info, 0, sizeof(helper->info));
			helper->last_create_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
		}
	}
}
#pragma inline_depth(255)

// Closes the tasks that create and update the listing. A removal that is under way is left alone.
// @retail 0x73310
void c_helper_a::v1()
{
	if (lc != NONE)
	{
		online_task_close(lc);
		lc = NONE;
	}
	if (update_task_index != NONE)
	{
		online_task_close(update_task_index);
		update_task_index = NONE;
	}
	is_initialized = false;
}

bool online_match_session_get_info(long task_index, s_online_match_session_info *info);
bool transport_security_register_key(long index, long local, bool host, const XNKID *kid, const XNKEY *key);

struct s_session_id_bits
{
	unsigned __int64 session_id : 64;
};

// Takes the id and key of the new online listing and registers the key with the transport.
// @retail 0x72f00
void session_listing_finish_create(c_helper_a *helper)
{
	if (helper->lc != NONE && online_match_session_get_info(helper->lc, &helper->info))
	{
		const s_long_pair *id = (const s_long_pair *)&helper->info.session_id;
		if (((const s_session_id_bits *)id)->session_id != 0 && *(long *)&helper->info.key != 0)
		{
			helper->ba = true;
			helper->has_remote_listing = true;
			if (!transport_security_register_key(helper->security_key_index, 0, false, &helper->info.session_id, &helper->info.key))
				helper->ba = false;
		}
		if (helper->lc != NONE)
		{
			online_task_close(helper->lc);
			helper->lc = NONE;
		}
	}
}

// Gives the session the id of its online listing, or none, when it has changed.
// @retail 0x737b0
void session_listing_store_id(c_helper_a *helper)
{
	if (helper->v7())
	{
		c_network_game_session *game = (c_network_game_session *)helper->source->game;
		const s_long_pair *previous = NULL;
		if (game->state > 2 && game->state <= 8 && game->has_listing_id)
			previous = &game->listing_id;
		const s_long_pair *current = NULL;
		if (helper->ba)
			current = (const s_long_pair *)&helper->info.session_id;
		if (current != previous && (!current || !previous || memcmp(current, previous, sizeof(*current)) != 0))
			game->set_data_4999(current);
	}
}

// Gets the points won from or lost to one opponent. first and second are the places of the player and the
// opponent (NONE is behind all others), current and previous their levels. Equal places give 0. The points
// depend on the difference in level, and a percentage and an adjustment on the player's own level.
// @retail 0x746b0
long matchmaking_rating_change_against(long first, long second, long current, long previous)
{
	long result = 0;
	long difference = current - previous + 127;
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
		result = scale[difference] * weight[current] / 100 + offset[current];
	return result;
}

#include "matchmaking_hopper.h"

// Finds the index of the hopper with an identifier; false if there is none.
// @retail 0x75790
bool __stdcall matchmaking_hopper_find_by_identifier(dword identifier, long *index)
{
	bool result = false;
	for (long i = 0; i < 16 && !result; i++)
	{
		s_surface_description *variant = matchmaking_hopper_at(i);
		if (variant && variant->identifier == identifier)
		{
			*index = i;
			result = true;
		}
	}
	return result;
}

struct s_surface_description;
s_surface_description *matchmaking_hopper_get(long index);
long matchmaking_hopper_get_player_capacity(s_surface_description *variant);
long network_session_get_maximum_players(c_network_game_session *session);

// Tells whether the match session should be listed: signed in, this machine hosts both sessions, the first is
// gathering players (type 11), and the match session is no bigger than its hopper allows.
// @retail 0x73360
bool c_helper_b::v7()
{
	bool result = false;
	if (is_online && source->type == 6)
	{
		c_network_game_session *game = (c_network_game_session *)source->game;
		if (game->is_session_host() && game->type == 11)
		{
			c_network_game_session *other = source->other_game;
			if (other->is_session_host())
			{
				long index = other->get_value_49c8();
				s_surface_description *variant = matchmaking_hopper_get(index);
				if (index != NONE && variant && network_session_get_maximum_players(other) <= matchmaking_hopper_get_player_capacity(variant))
					result = true;
			}
		}
	}
	return result;
}

struct s_match_rating_entry
{
	bool active;
	signed char rank;
	short score;
	short skill;
	short unknown06;
	long value;
	byte team_identity[12];
};
struct s_match_rating_collection
{
	byte unknown00[0xdc4];
	s_match_rating_entry entries[16];
};

// Averages the points a team wins from or loses to each other active team. The result keeps the team's
// rating between 0 and 0x3fffffff and is held within the configured bounds.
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
	for (long i = 0; i < 16; i++)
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
	if (total + value > 0x3fffffff)
		total = 0x3fffffff - value;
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
	long key;
	short skill;
	short previous_level;
	long value;
	signed char rank;
	byte unknowna1[3];
};
/* the counters of a player or a team that are reported with a rating: three counts of fifteen bits */
struct s_rating_counters_player
{
	word first : 15;
	word : 1;
	byte unknown02[4];
	word second : 15;
	word : 1;
	word third : 15;
	word : 1;
	byte unknown0a[0x36a - 0xa];
};
struct s_rating_counters_team
{
	word first : 15;
	word : 1;
	byte unknown02[4];
	word second : 15;
	word : 1;
	word third : 15;
	word : 1;
	byte unknown0a[0x5a - 0xa];
};
struct s_match_player_rating_collection
{
	byte unknown00[4];
	long key;
	byte unknown08[0x12b - 8];
	bool team_mode;
	byte unknown12c[0x384 - 0x12c];
	s_match_player_rating_entry players[16];
	s_match_rating_entry teams[16];
	s_rating_counters_player player_counters[16];
	byte unknown45e4[0x49e4 - 0x45e4];
	s_rating_counters_team team_counters[16];
};

/* the rating change of a player: the average of the points against each opponent of another team in the same
   hopper. Guests are left out. The result keeps the rating between 0 and 0x3fffffff and is held within the
   configured bounds. In a team game the places are those of the teams. */
// @retail 0x74800
long __stdcall matchmaking_rating_player_change(const s_match_player_rating_collection *collection, long selected)
{
	long key = collection->key;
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
	for (long i = 0; i < 16; i++)
	{
		const s_match_player_rating_entry *entry = &collection->players[i];
		if (entry->key == key)
		{
			long other_skill = entry->skill;
			if (entry->active && entry->team != NONE && !(entry->flags & 3) && other_skill != NONE)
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
	if (value + total > 0x3fffffff)
		total = 0x3fffffff - value;
	return total < g_network_configuration.minimum_rating_change ? g_network_configuration.minimum_rating_change :
		(total > g_network_configuration.maximum_rating_change ? g_network_configuration.maximum_rating_change : total);
}

#include "online_round_state.h"

// Ends the current online round and drops its pending task. The value is the reason that
// online_round_get_status reports later (see s_online_round_state::end_reason).
// @retail 0x73dc0
void online_round_end(long value)
{
	if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state)
	{
		if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task != NONE)
		{
			online_task_close(((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task);
			((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task = NONE;
		}
		((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state = 0;
		((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->end_reason = value;
	}
}

extern long g_online_logon_task_index;
long online_task_get_logon_status(long task_index);

// Creates the id of a new online round, if signed in; false if it could not.
// @retail 0x73ae0
bool online_round_create_id(unsigned __int64 *created_id)
{
	bool result = false;
	if (g_online_logon_task_index != NONE)
	{
		switch (online_task_get_logon_status(g_online_logon_task_index))
		{
		case 1:
			if (SUCCEEDED(XOnlineArbitrationCreateRoundID(created_id)))
				result = true;
			break;
		}
	}
	return result;
}

// Gets the status of the online round of a game, whose id is given in two halves: 0 the round is of another
// game, 1 registering, 2 registered, 3 reporting, 4 reported, 5 registering failed, 6 reporting failed,
// 7 extending failed, 8 replaced by another round.
// @retail 0x73b10
long __stdcall online_round_get_status(long a, long b)
{
	const long *a_reference = &a;
	long result = 0;
	if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->results_round_id.a == *a_reference && ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->results_round_id.b == b)
	{
		switch (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state)
		{
		case 1: result = 1; break;
		case 2: result = 2; break;
		case 3: result = 3; break;
		case 0:
			switch (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->end_reason)
			{
			case 0: result = 4; break;
			case 1: result = 5; break;
			case 2: result = 6; break;
			case 3: result = 7; break;
			case 4: result = 8; break;
			}
			break;
		}
	}
	return result;
}

long online_round_register(bool free_for_all, XNKID const *session_id, ULONGLONG const *round_key, long seconds);

// Ends any earlier online round and registers a new one for the session. A game's results belong to the round
// when they carry the same game_round_id.
// @retail 0x73bc0
void online_round_begin(const s_session_id *session_id, const s_session_id *round_key,
	__int64 game_round_id, bool free_for_all)
{
	if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state)
	{
		if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task != NONE)
		{
			online_task_close(((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task);
			((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task = NONE;
		}
		((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state = 0;
		((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->end_reason = 4;
	}
	long task = online_round_register(free_for_all, (const XNKID *)session_id,
		(const ULONGLONG *)round_key, g_network_configuration.round_registration_time);
	((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->session_id = *session_id;
	memcpy(&((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->round_key, round_key, sizeof(((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->round_key));
	((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->results_round_id = *(const s_session_id *)&game_round_id;
	((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->end_reason = 4;
	((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->extend_time = 0;
	((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->extend_task = NONE;
	((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->should_end_early = false;
	((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->should_skip_statistics = false;
	((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task = task;
	if (task != NONE)
		((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state = 1;
	else
	{
		((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state = 0;
		((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->end_reason = 1;
	}
}

struct s_online_match_session;
long online_match_session_update(const s_online_match_session *session);

// Sends the session's properties to its online listing: at once when the party sizes or the level range
// changed, and any other change only after the interval.
// @retail 0x73100
void session_listing_update_properties(c_helper_a *helper)
{
	s_helper_output output;
	bool changed = false;
	helper->v3(&output);
	long last = helper->properties_sent_ticks;
	if (!last || output.party_size_mask != helper->info.output.party_size_mask || output.adjusted_minimum_level != helper->info.output.adjusted_minimum_level || output.maximum_level != helper->info.output.maximum_level)
		changed = true;
	long now = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	if ((now - last >= helper->v4() && memcmp(&helper->info.output, &output, sizeof(output)) != 0) || changed)
	{
		helper->info.output = output;
		helper->update_task_index = online_match_session_update((const s_online_match_session *)&helper->info);
		helper->properties_sent_ticks = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	}
}

long online_task_poll(long task_index);
bool online_task_continue_failed(long task_index);
struct s_search_session;
long online_match_session_delete(const s_search_session *session, bool *unavailable);
long network_clock_now(void);
long network_clock_elapsed(long time);

// Follows the removal of an online listing, and starts removing one that is no longer in use, at most once in
// three seconds. The listing is forgotten once it is gone or the service no longer knows it.
// @retail 0x72f60
void session_listing_update_delete(c_helper_a *helper)
{
	if (helper->delete_task_index != NONE)
	{
		bool clear = false;
		switch (online_task_poll(helper->delete_task_index))
		{
		case 0:
			break;
		case 1:
			break;
		case 2:
			online_task_close(helper->delete_task_index);
			helper->delete_task_index = NONE;
			clear = true;
			break;
		case 3:
			if (!online_task_continue_failed(helper->delete_task_index))
				clear = true;
			online_task_close(helper->delete_task_index);
			helper->delete_task_index = NONE;
			break;
		case 4:
			online_task_close(helper->delete_task_index);
			helper->delete_task_index = NONE;
			break;
		case 5:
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
	if (!helper->ba && helper->has_remote_listing && helper->delete_task_index == NONE && helper->is_online &&
		(!helper->last_delete_time || network_clock_elapsed(helper->last_delete_time) >= 3000))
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

struct s_search_value
{
	bool valid;
	byte unknown01[3];
	long value;
};

struct s_search_player_values
{
	/* 0 unused, 1 to be read, 2 being read, 3 known, 4 known but to be read again, 5 being read again */
	long state;
	long time;
	s_search_value values[6];
	byte unknown38[0x98 - 0x38];
};

/* the statistics of one local user: one entry for each hopper, of the user or, in a hopper of teams, of the
   user's team */
struct s_search_value_group
{
	byte unknown00[4];
	XUID owner;
	XUID team;
	s_search_player_values players[16];
};

struct s_cache_property
{
	word id;
	word unknown02;
	long type;
	long value;
	long unknown0c;
};
struct s_cache_property_record
{
	XUID identity;
	long type;
	dword count;
	s_cache_property *properties;
};

/* the statistics of the local users in each hopper, with the online requests that read them and write changed
   player settings. network_create_subsystems and network_shut_down_subsystems clear all of it. The last 0x34
   bytes are g_matchmaking_statistics. */
struct s_search_value_globals
{
	bool initialized;
	byte unknown01[3];
	s_search_value_group groups[5];
	long read_failures;
	long read_state;
	long read_time;
	long read_task;
	long read_record_count;
	s_cache_property_record read_records[80];
	long read_property_count;
	s_cache_property read_properties[480];
	long unknown55a8;
	byte read_buffers[2048];
	long write_state;
	long write_time;
	long write_task;
	long write_record_count;
	s_cache_property_record write_records[32];
	long write_property_count;
	s_cache_property write_properties[128];
	long unknown68c0;
	byte write_buffers[2048];
	byte unknown70c4[0x70f8 - 0x70c4];
};
s_search_value_globals g_matchmaking_statistics;
#pragma pack(push, 1)
struct s_session_interface_user
{
	bool valid;
	XUID xuid;
	byte unknown0d[3];
	long unknown10;
	byte properties[0x90];
	long unknowna4;
	long unknowna8[3];
	long unknownb4[3];
	long unknownc0[3];
	byte unknowncc[4];
};
#pragma pack(pop)

struct s_session_interface_globals
{
	bool initialized;
	byte unknown01;
	wchar_t machine_name[16];
	wchar_t session_name[32];
	bool unknown62;
	byte unknown63;
	union
	{
		byte unknown64[32];
		struct
		{
			byte unknown64_00[0x14];
			long unknown78;
		};
	};
	long unknown84;
	long unknown88;
	long unknown8c;
	long unknown90;
	long unknown94;
	long unknown98;
	s_session_interface_user users[4];
	long update3dc[3];
	long unknown3e8[3];
	long value3f4[3];
	byte data400[3][0x130];
	byte unknown790[0x7d4 - 0x790];
	void *session_manager;
};

extern s_session_interface_globals g_network_session_interface_globals;

// Gets a statistic of a local user in a hopper; false until it has been read for that user. player is the
// index of the hopper and group_index that of the local user.
// @retail 0x73a10
bool matchmaking_statistics_get_value(long player, long group_index, long field, long *value)
{
	bool result = false;
	s_search_value_group *group = &g_matchmaking_statistics.groups[group_index];
	if (matchmaking_hopper_valid(player))
	{
		s_search_player_values *values = &group->players[player];
		if (values->state == 3)
		{
			XUID xuid;
			if (g_network_session_interface_globals.users[group_index].valid)
			{
				xuid = g_network_session_interface_globals.users[group_index].xuid;
				if (memcmp(&group->owner, &xuid, sizeof(xuid)) == 0)
				{
					result = true;
					*value = values->values[field].value;
				}
			}
		}
	}
	return result;
}

/* the lowest and highest value of each statistic: the rating, the level, the highest level reached, and three
   counters */
const long g_matchmaking_statistic_bounds_table[6][2] =
{
	{0, 0x3fffffff}, {0, 127}, {0, 127},
	{0, 0x7fffffff}, {0, 0x7fffffff}, {0, 0x7fffffff}
};

// Gets the level for a rating; the previous level is kept until the rating falls half a level below it.
// @retail 0x74970
long matchmaking_rating_get_level(long value, long previous)
{
	long level = 0;
	for (long i = 1; i < 128; i++)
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

// Stores a statistic, held within its limits. In this function and the next ones, group is the local user,
// player the hopper and index the statistic.
// @retail 0x749b0
void matchmaking_statistics_set_value(long group, long player, long index, long value)
{
	if (value < g_matchmaking_statistic_bounds_table[index][0])
		value = g_matchmaking_statistic_bounds_table[index][0];
	else if (value > g_matchmaking_statistic_bounds_table[index][1])
		value = g_matchmaking_statistic_bounds_table[index][1];
	if (!g_matchmaking_statistics.groups[group].players[player].values[index].valid || value != g_matchmaking_statistics.groups[group].players[player].values[index].value)
	{
		g_matchmaking_statistics.groups[group].players[player].values[index].value = value;
		g_matchmaking_statistics.groups[group].players[player].values[index].valid = true;
	}
}

// Adds an amount to a statistic that is known, held within its limits.
// @retail 0x74a00
void matchmaking_statistics_add_value(long group, long player, long index, long amount)
{
	if (g_matchmaking_statistics.groups[group].players[player].values[index].valid && amount)
	{
		long value = g_matchmaking_statistics.groups[group].players[player].values[index].value + amount;
		if (value < g_matchmaking_statistic_bounds_table[index][0])
			value = g_matchmaking_statistic_bounds_table[index][0];
		else if (value > g_matchmaking_statistic_bounds_table[index][1])
			value = g_matchmaking_statistic_bounds_table[index][1];
		g_matchmaking_statistics.groups[group].players[player].values[index].value = value;
	}
}

// Raises a statistic that is known to a value, if that is higher.
// @retail 0x74a60
void matchmaking_statistics_raise_value(long group, long player, long index, long value)
{
	if (g_matchmaking_statistics.groups[group].players[player].values[index].valid)
	{
		long bounded = g_matchmaking_statistic_bounds_table[index][0];
		if (value >= bounded)
		{
			bounded = g_matchmaking_statistic_bounds_table[index][1];
			if (value <= bounded)
				bounded = value;
		}
		if (bounded > g_matchmaking_statistics.groups[group].players[player].values[index].value)
			g_matchmaking_statistics.groups[group].players[player].values[index].value = bounded;
	}
}

// Marks the known statistics of a hopper, of one local user or of all (NONE), to be read again after a while.
// @retail 0x739a0
void matchmaking_statistics_mark_stale(long group, long player)
{
	for (long i = 0; i < 5; i++)
	{
		if ((group == NONE || group == i) && g_matchmaking_statistics.groups[i].players[player].state == 3)
		{
			g_matchmaking_statistics.groups[i].players[player].state = 4;
			g_matchmaking_statistics.groups[i].players[player].time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
		}
	}
}

// Starts or stops answering probes for the listed session. While it answers, the reply data and the bandwidth
// for replies are set again after each interval.
// @retail 0x731d0
void session_listing_update_probe_reply(c_helper_a *helper)
{
	byte data[0x3fc];
	if (helper->listening && !helper->ba)
	{
		if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
			XNetQosListen(&helper->info.session_id, NULL, 0, 0, 16);
		helper->listening = false;
	}
	if (helper->ba)
	{
		if (!helper->listening)
		{
			helper->listen_time = 0;
			if (g_transport_and_bandwidth_globals.are_qos_attempts_available && XNetQosListen(&helper->info.session_id, NULL, 0, 0, 1) == 0)
			{
				if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
					XNetQosListen(&helper->info.session_id, NULL, 0, 0, 5);
				helper->listening = true;
			}
		}
		if (!helper->listening)
			return;
		long last = helper->listen_time;
		if (!last || (long)(g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount()) - last >= g_network_configuration.probe_reply_update_time)
		{
			long size = helper->v5(sizeof(data), data);
			if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
				XNetQosListen(&helper->info.session_id, size > 0 ? data : NULL, size, 0, 5);
			long rate = helper->v6();
			if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
				XNetQosListen(&helper->info.session_id, NULL, 0, rate, 9);
			helper->listen_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
		}
	}
}

bool online_task_get_finished(long task_index, bool *succeeded);

/* the attributes and the steps of a statistics report; the steps point into the attributes, and there are as
   many of them as fit behind the head */
struct s_query_batch
{
	long attribute_count;
	long unused04;
	XONLINE_STAT attributes[224];
	long operation_count;
	long unused_e0c;
	XONLINE_STAT_PROC operations[1];
};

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

// Adds the steps that report one player or team on each of the leaderboards. Without an entry, one is created
// with the values. An existing entry gets the level, raises its highest level, and adds the changes. value1
// is the rating change, value4 to value6 the counters, lower the level of a new entry, upper the new level.
// @retail 0x73e00
void online_statistics_batch_add_player(long lower, s_query_batch *batch, const XUID *xuid, long value1,
	long value4, long value5, long value6, long upper, long count, const long *leaderboards)
{
	long attribute_count = batch->attribute_count;
	long operation_count = batch->operation_count;
	XONLINE_STAT *first = &batch->attributes[attribute_count];
	first[0].wID = 0xfffe;
	first[0].type = XONLINE_STAT_LONGLONG;
	first[0].llValue = value1;
	query_stat_set(&first[1], 1, value1);
	query_stat_set(&first[2], 4, value4);
	query_stat_set(&first[3], 5, value5);
	query_stat_set(&first[4], 6, value6);
	query_stat_set(&first[5], 2, lower);
	query_stat_set(&first[6], 3, lower);
	attribute_count += 7;
	XONLINE_STAT *second = &batch->attributes[attribute_count];
	second[0].wID = 0xfffe;
	second[0].type = XONLINE_STAT_LONGLONG;
	second[0].llValue = value1;
	query_stat_set(&second[1], 1, value1);
	query_stat_set(&second[2], 4, value4);
	query_stat_set(&second[3], 5, value5);
	query_stat_set(&second[4], 6, value6);
	attribute_count += 5;
	XONLINE_STAT *upper_first = &batch->attributes[attribute_count];
	query_stat_set(upper_first, 2, upper);
	attribute_count++;
	XONLINE_STAT *upper_second = &batch->attributes[attribute_count];
	query_stat_set(upper_second, 3, upper);
	attribute_count++;
	for (long i = 0; i < count; i++)
	{
		long leaderboard = leaderboards[i];
		if (leaderboard != NONE)
		{
			// An update names its condition by the condition's index, counted from one.
			XONLINE_STAT_PROC *procedure = &batch->operations[operation_count];
			long first_reference = ++operation_count;
			query_conditional_set(procedure, xuid, leaderboard, XONLINE_STAT_COMPTYPE_NOT_EXISTS, first);
			procedure = &batch->operations[operation_count];
			long second_reference = ++operation_count;
			query_conditional_set(procedure, xuid, leaderboard, XONLINE_STAT_COMPTYPE_EXISTS, upper_first);
			procedure = &batch->operations[operation_count];
			long third_reference = ++operation_count;
			query_conditional_set(procedure, xuid, leaderboard, XONLINE_STAT_COMPTYPE_LESS, upper_second);
			procedure = &batch->operations[operation_count++];
			query_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_REPLACE, xuid, leaderboard, first_reference, 7, first);
			procedure = &batch->operations[operation_count++];
			query_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_REPLACE, xuid, leaderboard, second_reference, 1, upper_first);
			procedure = &batch->operations[operation_count++];
			query_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_REPLACE, xuid, leaderboard, third_reference, 1, upper_second);
			procedure = &batch->operations[operation_count++];
			query_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_INCREMENT, xuid, leaderboard, second_reference, 5, second);
		}
	}
	batch->operation_count = operation_count;
	batch->attribute_count = attribute_count;
}

// Updates the listing and gives the session the id of it.
// @retail 0x737a0
void c_helper_update::v2()
{
	c_helper_a::v2();
	session_listing_store_id(this);
}

// Updates the listing: creates it when the session should be listed, follows the running tasks, sends changed
// properties, and drops it when an update failed or the session should no longer be listed.
// @retail 0x73040
void c_helper_a::v2()
{
	bool connected = false;
	if (g_online_logon_task_index != NONE)
	{
		switch (online_task_get_logon_status(g_online_logon_task_index))
		{
		case 1: connected = true; break;
		}
	}
	is_online = connected;
	bool active = v7();
	if (!ba && lc == NONE && active)
		session_listing_create(this);
	session_listing_finish_create(this);
	if (update_task_index != NONE)
	{
		bool succeeded;
		if (online_task_get_finished(update_task_index, &succeeded))
		{
			if (!succeeded) session_listing_unregister(this);
			if (update_task_index != NONE)
			{
				online_task_close(update_task_index);
				update_task_index = NONE;
			}
		}
	}
	session_listing_update_delete(this);
	if (ba)
	{
		if (!active) session_listing_unregister(this);
		if (ba && update_task_index == NONE) session_listing_update_properties(this);
	}
	session_listing_update_probe_reply(this);
}

#include "language.h"
#include <time.h>
struct s_matchmaking_ratings;
struct s_member_quality_collection;
bool matchmaking_session_rate_players(c_network_game_session *session, s_matchmaking_ratings *ratings);
void network_session_choose_best_host(long current, const s_member_quality_collection *collection,
	long *selected, long *first, long *second, long *level);
long matchmaking_hopper_lowest_matched_rating(long count, s_surface_description *variant);

#pragma inline_depth(0)
// Builds the description of the match session, laid out as s_session_description_payload: version, language,
// id and key, the host's address and bandwidth, the players and free slots, the hopper and the levels.
// 0x2651 is the build number.
// @retail 0x73530
void matchmaking_session_build_description(c_helper_a *helper, void *description)
{
	c_network_game_session *session = helper->source->other_game;
	long member = *(long *)((byte *)session + 0x40);
	long variant_index = NONE;
	if (session->state > 2 && session->state <= 8)
		variant_index = *(long *)((byte *)session + 0x49c8);
	s_surface_description *variant = matchmaking_hopper_get(variant_index);
	byte *output = (byte *)description;
	memset(output, 0, 0x14c);
	*(word *)(output + 2) = 0;
	*(long *)(output + 8) = 0x2651;
	*(long *)(output + 0xc) = 0x2651;
	*(word *)output = 2;
	*(long *)(output + 4) = 4;
	long language = g_game_language;
	if (language == NONE)
	{
		language = language_from_console_setting(XGetLanguage());
		g_game_language = language;
	}
	if (session->state > 2 && session->state <= 8)
		language = *(long *)((byte *)session + 0x4988);
	*(long *)(output + 0x10) = language;
	XNKEY *key = (XNKEY *)(output + 0x1c);
	s_session_id *id = (s_session_id *)(output + 0x14);
	if (session->state && session->has_session_key)
	{
		if (id) *id = *(s_session_id *)((byte *)session + 0x1c);
		if (key) *key = *(XNKEY *)((byte *)session + 0x25);
	}
	memcpy(output + 0x2c, (byte *)session + 0x58 + member * 0x10c, sizeof(XNADDR));
	*(long *)(output + 0x70) = variant_index;
	long started = session->creation_time;
	*(long *)(output + 0x74) = time(NULL) - started;
	long ratings[0x364 / 4];
	if (matchmaking_session_rate_players(session, (s_matchmaking_ratings *)ratings))
	{
		network_session_choose_best_host(member, (const s_member_quality_collection *)&session->membership_version,
			NULL, (long *)(output + 0x50), (long *)(output + 0x54), NULL);
		*(long *)(output + 0x58) = ratings[3];
		long available = 16;
		long minimum = ratings[2];
		if (session->state > 2 && session->state <= 8)
			available = *(long *)((byte *)session + 0x4994);
		available -= ratings[3];
		*(long *)(output + 0x60) = available;
		*(long *)(output + 0x7c) = ratings[1];
		*(long *)(output + 0x80) = minimum;
		*(long *)(output + 0x78) = ratings[0];
		*(long *)(output + 0x68) = ratings[0x35c / 4];
		*(long *)(output + 0x6c) = ratings[0x360 / 4];
		if (minimum != NONE)
			*(long *)(output + 0x84) = minimum > matchmaking_hopper_lowest_matched_rating(ratings[1], variant) ? minimum : matchmaking_hopper_lowest_matched_rating(ratings[1], variant);
		else
			*(long *)(output + 0x84) = NONE;
		*(long *)(output + 0x64) = available;
		*(long *)(output + 0x88) = 0;
		if (*(long *)variant == 5)
		{
			long group_count = ratings[0x1d4 / 4];
			*(long *)(output + 0x88) = group_count;
			if (group_count > 0)
			{
				struct s_group_identity { dword words[3]; };
				for (long i = 0; i < group_count; i++)
					((s_group_identity *)(output + 0x8c))[i] =
						((const s_group_identity *)&ratings[0x298 / 4])[i];
			}
		}
	}
}
#pragma inline_depth(255)

#include "bitstream.h"
struct s_session_description_payload;
void matchmaking_session_encode(s_bitstream *stream, const s_session_description_payload *message);

// Gets the properties to list for a match session from its description.
// @retail 0x733f0
void c_helper_b::v3(s_helper_output *out)
{
	long description[0x14c / 4];
	matchmaking_session_build_description((c_helper_a *)this, description);
	memset(out, 0, sizeof(*out));
	out->lc = 0;
	out->public_open_count = description[0x60 / 4];
	out->private_filled_count = description[0x5c / 4];
	out->public_filled_count = description[0x58 / 4];
	out->playlist_slot = description[0x70 / 4];
	out->party_size_mask = description[0x68 / 4];
	out->available_slot_count = description[0x64 / 4];
	out->average_level = description[0x78 / 4];
	out->maximum_level = description[0x7c / 4];
	out->adjusted_minimum_level = description[0x84 / 4];
	out->session_age = description[0x74 / 4];
}

// Writes the match session's description as the data of a probe reply. Returns its size in bytes, or 0 when
// it does not fit.
// @retail 0x73480
long c_helper_b::v5(long size, void *data)
{
	long description[0x14c / 4];
	s_bitstream stream;
	stream.data = (byte *)data;
	stream.size_in_bytes = size;
	long result = 0;
	matchmaking_session_build_description((c_helper_a *)this, description);
	stream.byte_alignment = 1;
	stream.mode = 1;
	memset(data, 0, size);
	stream.bit_position = 0;
	stream.checkpoint_count = 0;
	stream.error = false;
	stream.discarded_bit_count = 0;
	stream.rollback_count = 0;
	matchmaking_session_encode(&stream, (const s_session_description_payload *)description);
	if (stream.bit_position <= (stream.size_in_bytes << 3))
		result = (stream.bit_position + 7) / 8;
	return result;
}

struct s_address_table;
long game_results_find_machine(s_address_table *table, byte const *address);
long game_results_find_host_machine(byte *results);
char *__stdcall player_identity_to_string(byte const *address);

/* a summary of a player's reported rating; it is filled in but nothing reads it */
struct s_rating_summary
{
    ULONGLONG session;
    long values[14];
    char identity[64];
    char name[64];
};

// Rates each player of a finished game, or each team in a hopper of type 5, and builds the batch of
// statistics to report. In the other hoppers the known statistics of local users are changed at once. All
// statistics of the hopper are then marked to be read again. Each hopper has three leaderboards: its
// identifier, and that plus 32 and plus 64.
// @retail 0x741f0
void __stdcall online_round_build_statistics(s_match_player_rating_collection *collection, s_query_batch *batch)
{
    long value, change, level, lower;
    long key = collection->key;
    s_surface_description *variant = matchmaking_hopper_get(key);
    batch->attribute_count = 0;
    batch->operation_count = 0;
    long players[3] = { variant->identifier, variant->identifier + 32, variant->identifier + 64 };
    if (variant->type != 5)
    {
        for (long i = 0; i < 16; ++i)
        {
            const s_match_player_rating_entry *player = &collection->players[i];
            if (!player->active || player->team == NONE || (*(const dword *)((const byte *)player + 0xa) & 3)) continue;
            long skill = player->previous_level;
            value = player->value;
            if (*(const dword *)((const byte *)player + 0xa) != 0xbad00000 &&
                player->key == key && skill != NONE && value != NONE)
            {
                change = matchmaking_rating_player_change(collection, i);
                value += change;
                level = matchmaking_rating_get_level(value, skill);
                lower = value >= 0 ? matchmaking_rating_get_level(value, 0) : 0;
                long third = collection->player_counters[i].third;
                long first = collection->player_counters[i].first;
                long second = collection->player_counters[i].second;
                for (long group = 0; group < 5; group++)
                {
                    if (g_matchmaking_statistics.groups[group].players[key].state == 3 &&
                        memcmp((const byte *)&g_matchmaking_statistics.groups[group] + 4, (const byte *)player + 2, 12) == 0)
                    {
                        matchmaking_statistics_add_value(group, key, 0, change);
                        matchmaking_statistics_set_value(group, key, 1, level);
                        if (first) matchmaking_statistics_add_value(group, key, 3, first);
                        if (second) matchmaking_statistics_add_value(group, key, 4, second);
                        if (third) matchmaking_statistics_add_value(group, key, 5, third);
                        matchmaking_statistics_raise_value(group, key, 2, level);
                        matchmaking_statistics_mark_stale(group, key);
                    }
                }
                s_rating_summary summary = { 0 };
                summary.values[0] = game_results_find_host_machine((byte *)collection);
                summary.values[1] = game_results_find_machine((s_address_table *)collection, g_transport_and_bandwidth_globals.hardware_address);
                summary.values[2] = key;
                summary.session = *(const ULONGLONG *)((byte *)collection + 0x130);
                const XUID *identity = (const XUID *)((const byte *)player + 2);
                const char *identity_string = player_identity_to_string((const byte *)identity);
                strncpy(summary.identity, identity_string, 64);
                summary.identity[63] = 0;
                const word *source = (const word *)((const byte *)player + 0x10);
                char *destination = summary.name;
                long remaining = 64;
                word character;
                do
                {
                    character = *source;
                    if (remaining == 1) *destination = 0;
                    else if (character <= 127) *destination = (char)character;
                    else *destination = '?';
                    source++;
                    destination++;
                    remaining--;
                } while (character && remaining > 0);
                summary.values[3] = *(const short *)((const byte *)player + 0xa2);
                summary.values[4] = player->rank;
                summary.values[5] = value;
                summary.values[6] = change;
                summary.values[7] = level;
                summary.values[8] = first;
                summary.values[9] = second;
                summary.values[10] = third;
                summary.values[11] = player->team;
                summary.values[12] = collection->teams[player->team].score;
                summary.values[13] = collection->teams[player->team].rank;
                online_statistics_batch_add_player(lower, batch, identity, change, first, second, third, level, 3, players);
            }
        }
    }
    else
    {
        for (long i = 0; ; ++i)
        {
            long count = NONE;
            switch (variant->type)
            {
            case 1: break;
            case 2: break;
            case 3: count = variant->teams.count; break;
            case 4: count = variant->teams.count; break;
            case 5: count = variant->teams.count; break;
            default: __assume(0);
            }
            if (i >= count)
                break;
            if (collection->teams[i].active && memcmp(collection->teams[i].team_identity, g_network_empty_identifier, 12) != 0)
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
                        lower = adjusted >= 0 ? matchmaking_rating_get_level(adjusted, 0) : 0;
                        const s_rating_counters_team *stats = &collection->team_counters[i];
                        online_statistics_batch_add_player(lower, batch, (const XUID *)team->team_identity, change,
                            stats->first, stats->second, stats->third, level, 3, players);
                    }
                }
            }
        }
    }
    matchmaking_statistics_mark_stale(NONE, key);
}

void player_configuration_cache_build_read_requests(long record_capacity, s_cache_property_record *records,
    long property_capacity, s_cache_property *properties, long buffer_capacity,
    byte *buffers, long *record_count, long *property_count, long *buffer_count);
void player_configuration_cache_build_write_requests(long record_capacity, s_cache_property_record *records,
    long property_capacity, s_cache_property *properties, byte *buffers,
    long *record_count, long *property_count, long *buffer_count);
void player_configuration_cache_store_read_results(s_cache_property_record *records, long count);
void player_configuration_cache_finish_write(s_cache_property_record *records, long count);
long online_stats_read(word count, XONLINE_STAT_SPEC *specs);
bool online_stats_read_result(long task_index, XONLINE_STAT_SPEC *specs, word count, byte *extra_buffer, word extra_size);
long online_stats_write(XONLINE_STAT_SPEC const *specs, word count);
bool online_stats_write_succeeded(long task_index);
long online_task_poll(long task_index);

bool network_session_interface_get_user_properties(long index, long *unknown10, byte *properties, long *unknowna4);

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

/* the same as network_clock_now and network_clock_elapsed, repeated here to match the original's code */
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
static inline long variant_get_identifier(const s_surface_description *variant)
{
	long result = NONE;
	if (variant)
		result = variant->identifier;
	return result;
}

/* after a failed read: puts the statistics that were being read back in line */
static __forceinline void query_restore_pending()
{
    for (long group = 0; group < 5; group++)
        for (long player = 0; player < 16; player++)
        {
            long *state = &g_matchmaking_statistics.groups[group].players[player].state;
            if (*state == 2) *state = 1;
            else if (*state == 5) *state = 4;
        }
}

bool player_slot_is_guest(long index);

// Reads the statistics of the signed-in local users that are due and the settings of recently met players,
// and writes changed settings of the local players. Reads are 2 seconds apart, or 5 minutes in a running game
// (but not in state 3) and after more than 3 failures in a row; writes are 5 minutes apart. One read asks for
// up to 4 hoppers of each user.
// @retail 0x74aa0
void matchmaking_statistics_update(void)
{
	long i;
	if (online_logon_connected())
	{
		for (long user_index = 0; user_index < 4; user_index++)
		{
			s_search_value_group *group = &g_matchmaking_statistics.groups[user_index];
			XUID xuid;
			long controller_index;
			s_user_properties properties;
			bool valid = false;
			if (g_network_session_interface_globals.users[user_index].valid)
			{
				xuid = g_network_session_interface_globals.users[user_index].xuid;
				if (network_session_interface_get_user_properties(user_index, &controller_index, (byte *)&properties, NULL) &&
					!player_slot_is_guest(controller_index) && !XOnlineIsUserGuest(xuid.dwUserFlags) && xuid.dwUserFlags != 0xbad00000)
				{
					valid = true;
					bool has_team = memcmp(&properties.team, g_network_empty_identifier, sizeof(properties.team)) != 0;
					if (memcmp(&group->owner, &xuid, sizeof(xuid)) != 0 ||
						memcmp(&group->team, &properties.team, sizeof(properties.team)) != 0)
					{
						group->owner = xuid;
						group->team = properties.team;
						for (i = 0; i < 16; i++)
							group->players[i].state = 0;
					}
					for (dword player = 0; player < 16; player++)
					{
						s_surface_description *variant = matchmaking_hopper_at(player);
						if (variant)
						{
							if (variant->type != 5 || has_team)
							{
								if (group->players[player].state == 0)
									group->players[player].state = 1;
							}
						}
						else
							group->players[player].state = 0;
					}
				}
			}
			if (!valid)
			{
				for (i = 0; i < 16; i++)
					group->players[i].state = 0;
			}
		}
		long interval;
		if (g_current_game_options && g_current_game_options->is_running && g_current_game_options->state != 3)
			interval = 300000;
		else
			interval = g_matchmaking_statistics.read_failures > 3 ? 300000 : 2000;
		if (g_matchmaking_statistics.read_state == 0 && g_matchmaking_hopper_request.count && (g_matchmaking_hopper_request.flags & 2) &&
			(!g_matchmaking_statistics.read_time || query_time_since(g_matchmaking_statistics.read_time) > interval))
		{
			long record_count, property_count;
			property_count = record_count = 0;
			long now = query_time_get();
			for (long group_index = 0; group_index < 5; group_index++)
			{
				s_search_value_group *group = &g_matchmaking_statistics.groups[group_index];
				long added = 0;
				for (long player = 0; player < 16 && added < 4; player++)
				{
					bool due = false;
					if (group->players[player].state == 1)
						due = true;
					if (group->players[player].state == 4 && now - group->players[player].time >= g_network_configuration.statistics_reread_time)
						due = true;
					if (due)
					{
						s_surface_description *variant = matchmaking_hopper_at(player);
						if (variant)
						{
							XUID identity;
							bool duplicate = false;
							if (variant->type == 5)
							{
								identity = group->team;
								for (long i = 0; i < record_count; i++)
								{
									const s_cache_property_record *record = &g_matchmaking_statistics.read_records[i];
									if (memcmp(&record->identity, &identity, sizeof(identity)) == 0 && record->type == variant_get_identifier(variant))
									{
										duplicate = true;
										break;
									}
								}
							}
							else
								identity = group->owner;
							if (!duplicate)
							{
								s_cache_property_record *record = &g_matchmaking_statistics.read_records[record_count];
								record->identity = identity;
								record->type = variant_get_identifier(variant);
								record->properties = &g_matchmaking_statistics.read_properties[property_count];
								record->count = 6;
								record_count++;
								for (long i = 0; i < 6; i++)
								{
									s_cache_property *property = &g_matchmaking_statistics.read_properties[property_count];
									property->id = (word)(i + 1);
									property->type = 1;
									property_count++;
								}
								added++;
								group->players[player].state = group->players[player].state == 1 ? 2 : 5;
							}
						}
					}
				}
			}
			long record_space = 80 - record_count;
			long property_space = 480 - property_count;
			if (record_space > 0 && property_space > 0)
			{
				long records_added = 0;
				long properties_added = 0;
				long buffers_added;
				player_configuration_cache_build_read_requests(record_space, &g_matchmaking_statistics.read_records[record_count], property_space,
					&g_matchmaking_statistics.read_properties[property_count], 32, g_matchmaking_statistics.read_buffers, &records_added, &properties_added, &buffers_added);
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
					g_matchmaking_statistics.read_state = 1;
				}
				else
				{
					query_restore_pending();
					g_matchmaking_statistics.read_failures++;
				}
			}
		}
		if (g_matchmaking_statistics.read_state == 1)
		{
			switch (online_task_poll(g_matchmaking_statistics.read_task))
			{
			case 0:
			case 1:
				break;
			case 2:
				{
					bool failed = false;
					if (online_stats_read_result(g_matchmaking_statistics.read_task, (XONLINE_STAT_SPEC *)g_matchmaking_statistics.read_records,
						(word)g_matchmaking_statistics.read_record_count, g_matchmaking_statistics.read_buffers, sizeof(g_matchmaking_statistics.read_buffers)))
					{
						for (long group_index = 0; group_index < 5; group_index++)
						{
							s_search_value_group *group = &g_matchmaking_statistics.groups[group_index];
							for (long player = 0; player < 16; player++)
							{
								if (group->players[player].state == 2 || group->players[player].state == 5)
								{
									s_surface_description *variant = matchmaking_hopper_at(player);
									if (variant)
									{
										long received = 0;
										for (i = 0; i < g_matchmaking_statistics.read_record_count; i++)
										{
											s_cache_property_record *record = &g_matchmaking_statistics.read_records[i];
											const XUID *identity = variant->type == 5 ? &group->team : &group->owner;
											if (memcmp(identity, &record->identity, sizeof(*identity)) == 0 && record->type == variant_get_identifier(variant))
											{
												for (dword j = 0; j < record->count; j++)
												{
													s_cache_property *property = &record->properties[j];
													long value = property->type == 0 ? 0 : property->value;
													long index;
													if (matchmaking_hopper_find_by_identifier(record->type, &index))
														matchmaking_statistics_set_value(group_index, index, property->id - 1, value);
													received++;
												}
											}
										}
										if (received == 6)
											group->players[player].state = 3;
										else
										{
											if (group->players[player].state == 2)
												group->players[player].state = 1;
											else if (group->players[player].state == 5)
												group->players[player].state = 4;
											failed = true;
										}
									}
									else
										group->players[player].state = 1;
								}
							}
						}
						player_configuration_cache_store_read_results(g_matchmaking_statistics.read_records, g_matchmaking_statistics.read_record_count);
					}
					else
					{
						query_restore_pending();
						failed = true;
					}
					online_task_close(g_matchmaking_statistics.read_task);
					g_matchmaking_statistics.read_task = NONE;
					g_matchmaking_statistics.read_state = 0;
					g_matchmaking_statistics.read_time = query_time_get();
					if (failed)
						g_matchmaking_statistics.read_failures++;
					else
						g_matchmaking_statistics.read_failures = 0;
				}
				break;
			default:
				query_restore_pending();
				g_matchmaking_statistics.read_state = 0;
				online_task_close(g_matchmaking_statistics.read_task);
				g_matchmaking_statistics.read_task = NONE;
				g_matchmaking_statistics.read_time = query_time_get();
				g_matchmaking_statistics.read_failures++;
				break;
			}
		}
		if (g_matchmaking_statistics.write_state == 0 &&
			(!g_matchmaking_statistics.write_time || query_time_since(g_matchmaking_statistics.write_time) > 300000))
		{
			long record_count = 0;
			long property_count = 0;
			long buffer_count;
			player_configuration_cache_build_write_requests(32, g_matchmaking_statistics.write_records, 128, g_matchmaking_statistics.write_properties, g_matchmaking_statistics.write_buffers,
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
					g_matchmaking_statistics.write_state = 1;
				}
			}
		}
		if (g_matchmaking_statistics.write_state == 1)
		{
			switch (online_task_poll(g_matchmaking_statistics.write_task))
			{
			case 0:
			case 1:
				break;
			case 2:
				if (online_stats_write_succeeded(g_matchmaking_statistics.write_task))
					player_configuration_cache_finish_write(g_matchmaking_statistics.write_records, g_matchmaking_statistics.write_record_count);
				online_task_close(g_matchmaking_statistics.write_task);
				g_matchmaking_statistics.write_state = 0;
				g_matchmaking_statistics.write_task = NONE;
				g_matchmaking_statistics.write_time = query_time_get();
				break;
			default:
				online_task_close(g_matchmaking_statistics.write_task);
				g_matchmaking_statistics.write_state = 0;
				g_matchmaking_statistics.write_task = NONE;
				g_matchmaking_statistics.write_time = query_time_get();
				break;
			}
		}
	}
	else
	{
		for (long group_index = 0; group_index < 5; group_index++)
			for (i = 0; i < 16; i++)
				g_matchmaking_statistics.groups[group_index].players[i].state = 0;
		if (g_matchmaking_statistics.read_state == 1)
		{
			online_task_close(g_matchmaking_statistics.read_task);
			g_matchmaking_statistics.read_state = 0;
		}
		if (g_matchmaking_statistics.write_state == 1)
		{
			online_task_close(g_matchmaking_statistics.write_task);
			g_matchmaking_statistics.write_state = 0;
		}
		g_matchmaking_statistics.read_time = 0;
		g_matchmaking_statistics.write_time = 0;
	}
}

long online_round_report(XNKID const *session_id, ULONGLONG const *round_key,
    long count, XONLINE_STAT_PROC const *procedures, bool flag0, bool flag1);

// Reports the game's results for the online round, or an empty report when they do not belong to the round or
// this machine took no part. The round ends at once if the report cannot be started.
// @retail 0x73ca0
void online_round_report_results(byte *results)
{
    byte storage[0xc090];
    bool valid = true;
    bool local_host = false;
    if (results)
    {
        s_surface_description *variant = matchmaking_hopper_get(*(long *)(results + 4));
        if (!variant || ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->results_round_id.a != *(long *)(results + 0x130) ||
            ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->results_round_id.b != *(long *)(results + 0x134))
            valid = false;
        for (long i = 0; i < 16 && valid; i++) {}
        if (valid)
        {
            long local = game_results_find_machine((s_address_table *)results, g_transport_and_bandwidth_globals.hardware_address);
            if (local == NONE) valid = false;
            else if (!results[2]) local_host = local == game_results_find_host_machine(results);
        }
    }
    else valid = false;
    long count = 0;
    const XONLINE_STAT_PROC *procedures = NULL;
    if (valid)
    {
        s_query_batch *batch = (s_query_batch *)storage;
        online_round_build_statistics((s_match_player_rating_collection *)results, batch);
        count = batch->operation_count;
        procedures = (const XONLINE_STAT_PROC *)batch->operations;
    }
    long task = online_round_report((const XNKID *)&((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->session_id, (const ULONGLONG *)&((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->round_key,
        count, procedures, local_host, ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->should_skip_statistics);
    if (task != NONE)
    {
        ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task = task;
        ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state = 3;
    }
    else
        online_round_end(2);
}

bool online_task_service_unavailable(long task_index);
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
    case 1:
    {
        if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state == 2 && ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->should_end_early)
            online_round_report_results(NULL);
        if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state == 3 || ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state == 1)
        {
            long state = ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state;
            long task = ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task;
            long status = online_task_poll(task);
            if (status < 0)
                goto poll_failed;
            if (status > 1)
            {
                if (status == 2)
                {
                    switch (state)
                    {
                    case 1:
                        ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state = 2;
                        ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->extend_time = network_clock_now();
                    default:
                        /* reached from state 1 and by any unknown state */
                        online_task_close(((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task);
                        ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task = NONE;
                        break;
                    case 3:
                        ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state = 0;
                        ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->end_reason = 0;
                        online_task_close(((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task);
                        ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task = NONE;
                        break;
                    }
                }
                else
                {
                poll_failed:
                    online_task_close(task);
                    ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task = NONE;
                    switch (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state)
                    {
                    case 1: online_round_end(1); break;
                    case 3: online_round_end(2); break;
                    }
                }
            }
        }
        if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state == 2)
        {
            long task = ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->extend_task;
            if (task == NONE)
            {
                long interval = g_network_configuration.round_registration_time * 1000 / 3;
                long last = ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->extend_time;
                if (query_time_now() - last >= interval)
                {
                    word seconds = (word)g_network_configuration.round_registration_time;
                    long created = online_round_extend((const XNKID *)&((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->session_id,
                        (const ULONGLONG *)&((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->round_key, seconds);
                    if (created != NONE)
                        ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->extend_task = created;
                }
            }
            else
            {
                long status = online_task_poll(task);
                long time;
                if (status < 0)
                    goto extension_failed;
                if (status <= 1)
                    return;
                if (status == 2)
                    time = network_clock_now();
                else
                {
                extension_failed:
                    if (status != 3 || !online_task_service_unavailable(task))
                        online_round_end(3);
                    time = query_time_now();
                }
                ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->extend_time = time;
                online_task_close(((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->extend_task);
                ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->extend_task = NONE;
            }
        }
        break;
    }
    }
}
