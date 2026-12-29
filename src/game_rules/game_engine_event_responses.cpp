// @flags /O2 /Ob1 /arch:SSE /Gr
/* Chooses and presents messages and sounds for multiplayer events. An event can name a cause (a player
   and a team) and an effect (a player and a team). For each recipient the game looks for a response in the
   multiplayer globals (the match settings that the map file brings along) by the event's type and subtype and
   the player's role.
   The player can be the cause, the one affected, a teammate of either or anyone else.
   Start at game_engine_event_dispatch, near the end. For text substitutions, start at
   game_engine_event_format_text. It also formats player status messages that have no event. */

#include "base_definitions.h"
#include "globals.h"
#include "multiplayer_globals.h"
#include "game_engine_events.h"
#include "game_engine_interface.h"
#include "language.h"
#include "real_math_types.h"
#include "player_queries.h"
#include "saved_game_variant_types.h"
#include "layout_checks.h"

#include "view_context_storage.h"

#include "game_engine_event_responses.h"
#include "localized_string_tables.h"
#include "string_id_numbers.h"
#include "unicode_strings.h"
#include "unicode_string_format.h"
#include "local_player_lookup.h"
#include "game_engine_state_queries.h"
#include "game_engine_team_lookup.h"
#include "game_engine_shared_rules.h"
#include "game_engine_round_clock.h"
#include "user_interface_text_parser.h"
#include "game_event_sounds.h"
#include "hud_message_display.h"
#include "port_differences.h"

enum
{
	k_no_team_name = 8, /* The name for no team follows those of the eight teams. */
	k_event_text_limit = k_engine_text_capacity - 1 /* characters without the terminator */
};

// Whom a response is for, by the part in the event.
enum e_event_audience
{
	_audience_cause_player,
	_audience_cause_team,
	_audience_effect_player,
	_audience_effect_team,
	_audience_anyone
};

// The participant whom a response needs in the event or whom it skips. 0 stands for nobody.
enum e_event_condition
{
	_condition_cause_player = 1,
	_condition_cause_team,
	_condition_effect_player,
	_condition_effect_team
};

// Each language has its own sound tag.
struct s_event_sound
{
	long group; /* tag group */
	long index; /* tag index, or NONE */
};

// A variation can override the queue setting as well as the sound.
struct s_event_sound_permutation
{
	struct
	{
		byte uses_sound_queue : 1;
	} flags;
	byte unknown01[3];
	s_event_sound sounds[k_language_count];
	real weight;
};

// What one audience sees and hears of one kind of event: a message, a timed text and a sound, each optional.
// The event must include the required participant. The excluded participant skips this response.
struct s_event_response
{
	struct
	{
		byte plural : 1;
	} flags;
	byte unknown01[3];
	short subtype; /* as in s_event */
	short audience; /* e_event_audience */
	byte unknown08[4];
	long message_string_id;
	short required; /* e_event_condition */
	short excluded; /* e_event_condition */
	long timed_text_string_id;
	long text_display_seconds; /* how long the timed text stays */
	long plural_string_id; /* the message for a count above one */
	byte unknown20[0x3c - 0x20];
	real sound_delay; /* seconds, for a queued sound */
	struct
	{
		byte uses_sound_queue : 1;
	} sound_flags;
	byte unknown41[3];
	s_event_sound sounds[k_language_count];
	byte unknown8c[0xa0 - 0x8c];
	long permutation_count;
	s_event_sound_permutation *permutations;
};

// The responses to all events of one type.
struct s_event_response_block
{
	long count;
	s_event_response *responses;
};

/* The part of the multiplayer globals for a running match: the tag of the event strings and the responses by
   event type. */
struct s_event_globals
{
	byte unknown00[0x8c];
	long strings; /* tag index */
	byte unknown90[0x98 - 0x90];
	s_event_response_block blocks[k_game_event_group_count];
};

CHECK_SIZE(s_event_sound_permutation, 0x50);
CHECK_SIZE(s_event_response, 0xa8);
CHECK_OFFSET(s_event_globals, blocks, 0x98);

long game_engine_event_expand_token(s_event *event, long token_length, word const *token, word *destination, long count);
void game_engine_event_present_response(long player_index, s_event_response *response, s_event *event);

/* Converts seconds to game ticks, rounded to the nearest one. */
inline long game_seconds_to_ticks_round(real seconds)
{
	real ticks_real = (real)g_game_time_globals->ticks_per_second * seconds;
	long ticks;
	__asm
	{
		fld ticks_real
		fistp ticks
	}
	return ticks;
}

// Returns the first response in tag order that fits the event, the audience and the player, or null if none
// does. The event's type has to be one of the groups below. Any other one leaves block null.
// @retail 0x19df10
s_event_response *game_engine_event_find_response(s_event *event, long player_index, long audience)
{
	s_event_response *result = 0;
	s_event_globals *globals = ((s_multiplayer_globals *)g_tag_instances[g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes)->globals;
	s_event_response_block *block = 0;

	// The table leaves gaps for groups 5 and 7.
	switch (event->type)
	{
	case _game_event_group_general:
		block = &globals->blocks[_game_event_group_general];
		break;
	case _game_event_group_slayer:
		block = &globals->blocks[_game_event_group_slayer];
		break;
	case _game_event_group_ctf:
		block = &globals->blocks[_game_event_group_ctf];
		break;
	case _game_event_group_oddball:
		block = &globals->blocks[_game_event_group_oddball];
		break;
	case _game_event_group_king_of_the_hill:
		block = &globals->blocks[_game_event_group_king_of_the_hill];
		break;
	case _game_event_group_kill_bonus:
		block = &globals->blocks[_game_event_group_kill_bonus];
		break;
	case _game_event_group_juggernaut:
		block = &globals->blocks[_game_event_group_juggernaut];
		break;
	case _game_event_group_territories:
		block = &globals->blocks[_game_event_group_territories];
		break;
	case _game_event_group_assault:
		block = &globals->blocks[_game_event_group_assault];
		break;
	}

	for (long i = 0; i < block->count; i++)
	{
		s_event_response *response = &block->responses[i];

		if (response->subtype == event->subtype && response->audience == audience)
		{
			bool has_required_participant = true;
			bool match;
			// The event must name any required player or team.
			switch (response->required)
			{
			case _condition_cause_player:
				has_required_participant = event->cause_player_index != NONE;
				break;
			case _condition_cause_team:
				has_required_participant = event->cause_team != NONE;
				break;
			case _condition_effect_player:
				has_required_participant = event->effect_player_index != NONE;
				break;
			case _condition_effect_team:
				has_required_participant = event->effect_team != NONE;
				break;
			}
			// A response can skip one listener or a whole team.
			switch (response->excluded)
			{
			case _condition_cause_player:
				match = has_required_participant && event->cause_player_index != player_index;
				break;
			case _condition_cause_team:
				match = has_required_participant && event->cause_team != event_player_get(player_index)->team;
				break;
			case _condition_effect_player:
				match = has_required_participant && event->effect_player_index != player_index;
				break;
			case _condition_effect_team:
				match = has_required_participant && event->effect_team != event_player_get(player_index)->team;
				break;
			default:
				match = has_required_participant;
				break;
			}

			if (match)
			{
				result = response;
				break;
			}
		}
	}

	return result;
}

// Presents one response to a player. The player's own part in the event comes before the team's, and the
// response for anyone comes last.
// @retail 0x19de80
void game_engine_event_notify_player(s_event *event, long player_index)
{
	s_player_datum *player = event_player_get(player_index);
	s_event_response *response;

	if (player_index == event->cause_player_index &&
			(response = game_engine_event_find_response(event, player_index, _audience_cause_player)) != 0 ||
		player_index == event->effect_player_index &&
			(response = game_engine_event_find_response(event, player_index, _audience_effect_player)) != 0 ||
		player->team == event->cause_team &&
			(response = game_engine_event_find_response(event, player_index, _audience_cause_team)) != 0 ||
		player->team == event->effect_team &&
			(response = game_engine_event_find_response(event, player_index, _audience_effect_team)) != 0 ||
		(response = game_engine_event_find_response(event, player_index, _audience_anyone)) != 0)
	{
		game_engine_event_present_response(player_index, response, event);
	}
}

/* Copies a string into the buffer and replaces each token, a '#' with the lower-case letters and underscores
   after it, by its text for the event. size is in characters. A token without a text also takes away the
   character after it. If the final stretch of text is cut short, the console writes the terminator
   where the full text would have ended, past the buffer. The port writes it at the cut. */
// @retail 0x19e0f0
void game_engine_event_format_text(word const *string, long size, word *buffer, s_event *event)
{
	word const *source = string;
	word *destination = buffer;
	long remaining = size - 1;
	word const *token;
	word const *end;

	do
	{
		token = wcschr(source, '#');
		if (token)
		{
			long prefix_length = token - source;
			long token_length;
			long written;

			for (end = token + 1; *end >= 'a' && *end <= 'z' || *end == '_'; end++)
				;
			token_length = end - token;

			if (prefix_length > remaining)
				prefix_length = remaining;
			wcsncpy(destination, source, prefix_length);
			destination += prefix_length;
			remaining -= prefix_length;

			/* Written this way to match the original's code. */
			long (__fastcall *const expand_token)(s_event *, long, word const *, word *, long) = game_engine_event_expand_token;
			written = expand_token(event, token_length, token, destination, remaining);
			destination += written;
			remaining -= written;
			source = end;
			// An empty final substitution skips past the terminator on the console. In the port the text ends there.
			if (!written PORT_AND(*source))
				source++;
		}
	}
	while (token);

	{
		long length = wcslen(source);
		PORT_SET_IF(length > remaining, length, remaining);
		wcsncpy(destination, source, length <= remaining ? length : remaining);
		destination[length] = 0;
	}
}

// Expands one token and returns the number of characters written. The first eligible name that starts
// with the token wins. Local tokens use the current view. A recognized token can produce no text.
// If no shared rule matches, the game mode gets the last try. If it returns zero, the token stays
// in the text as written, up to the space available.
// Status text passes no event. On the console the opponent score needs one in team games.
// @retail 0x19e1c0
long game_engine_event_expand_token(s_event *event, long token_length, word const *token, word *destination, long count)
{
	// Reuse the capacity argument for the number of characters written.
	long remaining = count;
	s_event_name_buffer buffer;

	count = 0;

	// Resolve the two players by their roles in the event.
	if (!wcsncmp(L"#cause_player", token, token_length) && event && event->cause_player_index != NONE)
	{
		buffer.text[0] = 0;
		buffer.game_engine_event_player_name(event->cause_player_index);
		long length = wcslen(buffer.text);
		count = remaining > length ? length : remaining;
		wcsncpy(destination, buffer.text, count);
	}
	else if (!wcsncmp(L"#effect_player", token, token_length) && event && event->effect_player_index != NONE)
	{
		buffer.text[0] = 0;
		buffer.game_engine_event_player_name(event->effect_player_index);
		long length = wcslen(buffer.text);
		count = remaining > length ? length : remaining;
		wcsncpy(destination, buffer.text, count);
	}

	// The text of two general events can name the entry for no team. One is a change of team. The meaning of the other,
	// which nothing sends, is unknown.
	else if (!wcsncmp(L"#cause_team", token, token_length) && event)
	{
		if (event->type == _game_event_group_general &&
			(event->subtype == _match_event_allows_no_team || event->subtype == _match_event_changed_team) ||
			event->cause_team != NONE)
		{
			buffer.text[0] = 0;
			buffer.game_engine_event_team_name(event->cause_team);
			long length = wcslen(buffer.text);
			count = remaining > length ? length : remaining;
			wcsncpy(destination, buffer.text, count);
		}
	}
	else if (!wcsncmp(L"#effect_team", token, token_length) && event)
	{
		if (event->type == _game_event_group_general &&
			(event->subtype == _match_event_allows_no_team || event->subtype == _match_event_changed_team) ||
			event->effect_team != NONE)
		{
			buffer.text[0] = 0;
			buffer.game_engine_event_team_name(event->effect_team);
			long length = wcslen(buffer.text);
			count = remaining > length ? length : remaining;
			wcsncpy(destination, buffer.text, count);
		}
	}

	// Show the team score or the best score among its opponents.
	else if (!wcsncmp(L"#cause_team_score", token, token_length) && event && event->cause_team != NONE)
	{
		buffer.text[0] = 0;
		game_engine_score_to_text(statborg_get_team_score(event->cause_team), buffer.text);
		count = unicode_string_format_get_length(destination, remaining, L"%s", buffer.text);
		if (count < 0)
			count = remaining;
	}
	// A status text has no event. The console reads its team all the same.
	else if (!wcsncmp(L"#cause_team_opponent_score", token, token_length) PORT_AND(event) && game_engine_is_team_variant())
	{
		long best_score;
		long team;
		long engine_type;

		buffer.text[0] = 0;
		best_score = k_lowest_score;
		for (team = 0; team < k_variant_team_limit; team++)
		{
			if (game_engine_team_has_players(team) && team != event->cause_team && best_score <= statborg_get_team_score(team))
				best_score = statborg_get_team_score(team);
		}

		engine_type = g_current_game->engine_index;
		if (engine_type >= _match_engine_oddball &&
			(engine_type <= _match_engine_king_of_the_hill || engine_type == _match_engine_territories))
			game_engine_format_time(best_score, buffer.text);
		else
			unicode_string_format(buffer.text, L"%d", best_score);

		count = unicode_string_format_get_length(destination, remaining, L"%s", buffer.text);
		if (count < 0)
			count = remaining;
	}

	// Use the viewing player for local scores.
	else if (!wcsncmp(L"#local_player_score", token, token_length))
	{
		if (g_render_view_storage.view_context.local_user != NONE)
		{
			long player_index = g_local_player_assignments->players_by_user[g_render_view_storage.view_context.local_user];
			if (player_index != NONE)
			{
				buffer.text[0] = 0;
				game_engine_score_to_text(game_engine_get_individual_score(player_index), buffer.text);
				count = unicode_string_format_get_length(destination, remaining, L"%s", buffer.text);
				if (count < 0)
					count = remaining;
			}
		}
	}
	else if (!wcsncmp(L"#local_team_score", token, token_length) && game_engine_is_team_game())
	{
		long player_index = player_get_index(g_render_view_storage.view_context.local_user);
		if (player_index != NONE)
		{
			s_player_datum *player = event_player_get(player_index);
			if (player->team != NONE)
			{
				long team = player->team;
				buffer.text[0] = 0;
				game_engine_score_to_text(statborg_get_team_score(team), buffer.text);
				count = unicode_string_format_get_length(destination, remaining, L"%s", buffer.text);
				if (count < 0)
					count = remaining;
			}
		}
	}

	// Format the target score in the units of this game mode.
	else if (!wcsncmp(L"#score_to_win", token, token_length))
	{
		long score = g_current_game->score_to_win;
		buffer.text[0] = 0;
		game_engine_score_to_text(score, buffer.text);
		count = unicode_string_format_get_length(destination, remaining, L"%s", buffer.text);
		if (count < 0)
			count = remaining;
	}

	// Respawn time and lives belong to the player, even in a team game.
	else if (!wcsncmp(L"#local_spawn_time", token, token_length))
	{
		long player_index = player_get_index(g_render_view_storage.view_context.local_user);
		if (player_index != NONE)
		{
			s_player_datum *player = event_player_get(player_index);
			count = unicode_string_format_get_length(destination, remaining, L"%d", player->respawn_seconds);
			if (count < 0)
				count = remaining;
		}
	}
	else if (!wcsncmp(L"#local_lives_remaining", token, token_length))
	{
		long player_index = player_get_index(g_render_view_storage.view_context.local_user);
		if (player_index != NONE)
		{
			long lives = event_player_get(player_index)->remaining_life_count;
			count = unicode_string_format_get_length(destination, remaining, L"%d", lives);
			if (count < 0)
				count = remaining;
		}
	}

	else if (!wcsncmp(L"#switch_side_time", token, token_length))
	{
		long seconds = (short)g_multiplayer_match_state->round_time;
		count = unicode_string_format_get_length(destination, remaining, L"%d", seconds);
		if (count < 0)
			count = remaining;
	}
	else
	{
		// The game mode takes the token, event and output addresses as longs.
		long mode_characters = g_game_engine_table[g_multiplayer_match_state->engine_index]->get_event_token_text(
			(long)token, token_length, (long)event, (long)destination, remaining);
		if (mode_characters)
			count = mode_characters;
		else
		{
			count = remaining > token_length ? token_length : remaining;
			wcsncpy(destination, token, count);
		}
	}

	return count;
}

// Chooses the sound for an event response and requests playback. A variation can change whether
// the sound queues but keeps the language chosen for the original sound. Only queued sounds use the delay.
// @retail 0x19e770
void game_engine_event_play_sound(s_event_response *response, s_event *event)
{
	long delay_ticks;
	long sound_index;
	bool use_queue = TEST_FIELD_BIT(response->sound_flags.uses_sound_queue);
	long language = use_queue ? get_current_language() : _language_english;

	sound_index = response->sounds[language].index;
	if (response->sound_delay == 0.0f)
		delay_ticks = 0;
	else
		delay_ticks = game_seconds_to_ticks_round(response->sound_delay);

	if (response->permutation_count > 0)
	{
		real draw = random_next_real(&g_random_seeds->local_seed, __FILE__, __LINE__);
		real cumulative_weight = 0.0f;
		long i;

		for (i = 0; i < response->permutation_count; i++)
		{
			s_event_sound_permutation *permutation = &response->permutations[i];

			cumulative_weight += permutation->weight;
			// With nonnegative weights, only the first variation can win. Otherwise the base sound stays.
			if (draw > cumulative_weight)
			{
				use_queue = TEST_FIELD_BIT(permutation->flags.uses_sound_queue);
				sound_index = permutation->sounds[language].index;
				break;
			}
		}
	}

	if (sound_index != NONE)
		game_event_sound_request(sound_index, delay_ticks, event, use_queue);
}

// Presents a local player's response, which can include a message, timed text and a sound.
// After the finish countdown starts, only the game-over response is still presented.
// @retail 0x19e890
void game_engine_event_present_response(long player_index, s_event_response *response, s_event *event)
{
	s_player_datum *player = event_player_get(player_index);
	s_event_globals *globals = ((s_multiplayer_globals *)g_tag_instances[g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes)->globals;
	s_event *const *event_reference = &event; /* Keep this indirection for the game-over test, to match the original's code. */

	if (player->user_index != NONE && (!g_current_game->finish_countdown_started ||
		(*event_reference)->type == _game_event_group_general && event->subtype == _match_event_game_over))
	{
		// Plural responses also format a second form so the HUD can pick one for the count.
		if (response->message_string_id != NONE && response->message_string_id != 0)
		{
			word string[k_engine_text_capacity];
			word plural_string[k_engine_text_capacity];
			word text[k_engine_text_capacity];
			word plural_text[k_engine_text_capacity];

			string[0] = 0;
			localized_text_copy(globals->strings, response->message_string_id, string);
			game_engine_event_format_text(string, k_engine_text_capacity, text, event);
			if (TEST_FIELD_BIT(response->flags.plural))
			{
				plural_string[0] = 0;
				localized_text_copy(globals->strings, response->plural_string_id, plural_string);
				game_engine_event_format_text(plural_string, k_engine_text_capacity, plural_text, event);
				hud_message_add_count(player->user_index, text, plural_text, event->display_count);
			}
			else
			{
				hud_message_queue_text(player->user_index, text);
			}
		}

		// Timed text has its own string and lifetime.
		if (response->timed_text_string_id != NONE && response->timed_text_string_id != 0)
		{
			long seconds = response->text_display_seconds;
			word string[k_engine_text_capacity];
			word text[k_engine_text_capacity];

			string[0] = 0;
			localized_text_copy(globals->strings, response->timed_text_string_id, string);
			game_engine_event_format_text(string, k_engine_text_capacity, text, event);
			hud_set_timed_event_text(player->user_index, text, game_seconds_to_ticks_round((real)seconds));
		}

		game_engine_event_play_sound(response, event);
	}
}

/* Fills the buffer with a player's name, whose special characters parse_text_substitutions replaces. */
// @retail 0x19ea60
void s_event_name_buffer::game_engine_event_player_name(long player_index)
{
	word substituted_name[k_engine_text_capacity];

	// The console relies on a terminator within the player's 32-character name.
	// The port copies at most those 32 characters and supplies a terminator.
	wcsncpy(text, event_player_get(player_index)->name, PORT_OR_CONSOLE(s_player_datum::k_name_capacity, k_event_text_limit));
	text[PORT_OR_CONSOLE(s_player_datum::k_name_capacity, k_event_text_limit)] = 0;
	wcsncpy(substituted_name, text, k_event_text_limit);
	substituted_name[k_event_text_limit] = 0;
	parse_text_substitutions(substituted_name, k_engine_text_capacity);
	wcsncpy(text, substituted_name, k_event_text_limit);
	text[k_event_text_limit] = 0;
}

/* Fills the buffer with a team's name; NONE gives the ninth name, for no team. It is inline to match the
   original's code, which has a copy of it in game_engine_scoreboard_build. */
// @retail 0x19eae0
inline void s_event_name_buffer::game_engine_event_team_name(long team)
{
	s_multiplayer_globals_element *universal =
		((s_multiplayer_globals *)g_tag_instances[g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes)->universal;
	long team_names;

	text[0] = 0;
	team_names = universal->team_names.tag_index;
	if (team_names != NONE)
	{
		localized_text_copy(team_names, string_get_number_handle(team == NONE ? (long)k_no_team_name : team), text);
	}
}

// Presents an event to the one player it is meant for, or to all players. Only local players see it.
// @retail 0x19eb30
void game_engine_event_dispatch(s_event *event)
{
	// The recipient field is NONE for a broadcast.
	if (event->recipient_player_index == NONE)
	{
		// player_iterator_next takes the iterator as an array of longs.
		s_player_iterator iterator;

		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next((long *)&iterator))
			game_engine_event_notify_player(event, iterator.datum_index);
	}
	else
	{
		game_engine_event_notify_player(event, event->recipient_player_index);
	}
}

// Announces an event on this machine. The distributed host also sends it to the others.
// A distributed client does nothing here, since it gets the events from the host.
// @retail 0x19eb90
void game_engine_event_send(s_event *event)
{
	game_engine_event_send_inline(event);
}

// Initializes a broadcast event with no participants and returns the event.
// @retail 0x19ebb0
s_event *game_engine_event_initialize(long type, long subtype, s_event *event)
{
	game_engine_event_initialize_inline(event, type, subtype);
	return event;
}

// Records the player who caused the event and that player's team.
// @retail 0x19ebe0
void game_engine_event_set_cause_player(long player_index, s_event *event)
{
	event->cause_player_index = player_index;
	event->cause_team = event_player_get(player_index)->team;
}

// Records the player affected by the event and that player's team.
// @retail 0x19ec10
void game_engine_event_set_effect_player(s_event *event, long player_index)
{
	game_engine_event_set_effect_player_inline(event, player_index);
}
