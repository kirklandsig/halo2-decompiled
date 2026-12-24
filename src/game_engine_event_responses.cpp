#include "base_definitions.h"
#include "globals.h"
#include "game_engine_events.h"
#include "engine_peer.h"
#include "language.h"
#include "real_math_types.h"
#include <string.h>

// @flags /O2 /Ob1 /arch:SSE /Gr
#include "view_context_storage.h"

/* GAME_ENGINE_EVENT_RESPONSES.CPP: the game engine events. An event names a cause (a
   player and a team) and an effect (a player and a team); each player is
   shown the response the multiplayer globals define for the event's type and
   subtype, chosen by how the player relates to the event (the cause player,
   the cause team, the effect player, the effect team, or anyone else). */

/* a sound tag reference, one per language */
struct s_event_sound
{
	long group;
	long index;
};

/* one random sound of a response (0x50 bytes), chosen by its weight */
struct s_event_sound_permutation
{
	struct
	{
		byte uses_sound_queue : 1;
	} flags;
	byte unknown01[3];
	s_event_sound sounds[9];
	real weight;
};

/* one response of the multiplayer globals to an event (0xa8 bytes) */
struct s_event_response
{
	struct
	{
		byte plural : 1;
	} flags;
	byte unknown01[3];
	short subtype;
	short audience;
	byte unknown08[4];
	long string_handle;
	short required;
	short excluded;
	long timer_string_id;
	long text_display_time;
	long plural_string_id;
	byte unknown20[0x3c - 0x20];
	real sound_delay;
	struct
	{
		byte uses_sound_queue : 1;
	} sound_flags;
	byte unknown41[3];
	s_event_sound sounds[9];
	byte unknown8c[0xa0 - 0x8c];
	long permutation_count;
	s_event_sound_permutation *permutations;
};

struct s_event_response_block
{
	long count;
	s_event_response *responses;
};

/* the multiplayer globals' runtime data: the event strings and the responses
   by event type */
struct s_event_globals
{
	byte unknown00[0x8c];
	long strings;
	byte unknown90[0x98 - 0x90];
	s_event_response_block blocks[11];
};

/* the multiplayer globals' universal data: the team names */
struct s_event_universal_globals
{
	byte unknown00[0xc];
	long team_names;
};

struct s_event_globals_definition
{
	long universal_count;
	s_event_universal_globals *universal;
	long runtime_count;
	s_event_globals *globals;
};

/* the iterator over the players of 0x19f240 */
struct s_player_iterator
{
	s_event_player *player;
	s_record_pool *data;
	long index;
	long absolute_index;
};

bool player_iterator_next(long *iterator);
long game_engine_event_expand_token(s_event *event, long token_length, word const *token, word *destination, long count);
void game_engine_event_present_response(long player_index, s_event_response *response, s_event *event);
/* a wide-string buffer filled by the event player- and team-name helpers */
struct s_event_name_buffer
{
	word text[0x100];
	void game_engine_event_player_name(long player_index);
	void game_engine_event_team_name(long team);
};

void localized_text_copy(long tag_index, long string_handle, word *buffer);
long string_get_text_handle(long index);
int unicode_string_vsnprintf(word *buffer, long maximum_count, const word *format, ...);
word *unicode_string_format(word *buffer, const word *format, ...);
long player_get_index(long local_player_index);
bool game_engine_is_team_game();
bool game_engine_team_has_players(long team);
long game_engine_get_individual_score(long player_index);
long statborg_get_team_score(long team);
void game_engine_score_to_text(long score, word *buffer);
void game_engine_format_time(long seconds, word *text);
void parse_text_substitutions(word *string, long maximum_length);
void game_event_sound_request(long sound_index, long delay, s_event *event, bool flag);
void hud_message_add_count(long player_index, word const *text, word const *plural_text, long count);
void hud_message_queue_text(long player_index, word const *text);
void hud_set_timed_event_text(long player_index, word const *text, long value);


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


// Finds the first response for an event subtype and audience that meets the player and team restrictions.
// @retail 0x19df10
s_event_response *game_engine_event_find_response(s_event *event, long player_index, long audience)
{
	s_event_response *result = 0;
	s_event_globals *globals = ((s_event_globals_definition *)g_tag_instances[g_globals_tag->index & 0xffff].bytes)->globals;
	s_event_response_block *block = 0;

	switch (event->type)
	{
	case 0:
		block = &globals->blocks[0];
		break;
	case 2:
		block = &globals->blocks[2];
		break;
	case 3:
		block = &globals->blocks[3];
		break;
	case 4:
		block = &globals->blocks[4];
		break;
	case 6:
		block = &globals->blocks[6];
		break;
	case 1:
		block = &globals->blocks[1];
		break;
	case 8:
		block = &globals->blocks[8];
		break;
	case 9:
		block = &globals->blocks[9];
		break;
	case 10:
		block = &globals->blocks[10];
		break;
	}

	for (long i = 0; i < block->count; i++)
	{
		s_event_response *response = &block->responses[i];

		if (response->subtype == event->subtype && response->audience == audience)
		{
			bool valid = true;
			bool match;

			switch (response->required)
			{
			case 1:
				valid = event->cause_player_index != NONE;
				break;
			case 2:
				valid = event->cause_team != NONE;
				break;
			case 3:
				valid = event->effect_player_index != NONE;
				break;
			case 4:
				valid = event->effect_team != NONE;
				break;
			}

			switch (response->excluded)
			{
			case 1:
				match = valid && event->cause_player_index != player_index;
				break;
			case 2:
				match = valid && event->cause_team != event_player_get(player_index)->team;
				break;
			case 3:
				match = valid && event->effect_player_index != player_index;
				break;
			case 4:
				match = valid && event->effect_team != event_player_get(player_index)->team;
				break;
			default:
				match = valid;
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

// Chooses a response for one player, trying individual roles before team roles and the general audience.
// @retail 0x19de80
void game_engine_event_notify_player(s_event *event, long player_index)
{
	s_event_player *player = event_player_get(player_index);
	s_event_response *response;

	if (player_index == event->cause_player_index && (response = game_engine_event_find_response(event, player_index, 0)) != 0 ||
		player_index == event->effect_player_index && (response = game_engine_event_find_response(event, player_index, 2)) != 0 ||
		player->team == event->cause_team && (response = game_engine_event_find_response(event, player_index, 1)) != 0 ||
		player->team == event->effect_team && (response = game_engine_event_find_response(event, player_index, 3)) != 0 ||
		(response = game_engine_event_find_response(event, player_index, 4)) != 0)
	{
		game_engine_event_present_response(player_index, response, event);
	}
}

/* copies the source into the buffer, replacing each token (a '#' and the
   lower-case letters and underscores after it) by its text for the event */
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

			long (__fastcall *const expand_token)(s_event *, long, word const *, word *, long) = game_engine_event_expand_token;
			written = expand_token(event, token_length, token, destination, remaining);
			destination += written;
			remaining -= written;
			source = end;
			if (!written)
				source++;
		}
	} while (token);

	{
		long length = wcslen(source);
		wcsncpy(destination, source, length <= remaining ? length : remaining);
		destination[length] = 0;
	}
}

/* whether the current game engine plays with teams */
static inline bool game_engine_event_is_teamplay()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = TEST_FIELD_BIT(g_current_game_options->variant_flags.bit0);
	return result;
}

/* writes the text of one token for the event, returning its length */
// @retail 0x19e1c0
long game_engine_event_expand_token(s_event *event, long token_length, word const *token, word *destination, long count)
{
	/* count comes in as the room left at destination and goes out as the count written */
	long remaining = count;
	s_event_name_buffer buffer;

	count = 0;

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
	else if (!wcsncmp(L"#cause_team", token, token_length) && event)
	{
		if (event->type == 0 && (event->subtype == 0x2d || event->subtype == 0x17) || event->cause_team != NONE)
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
		if (event->type == 0 && (event->subtype == 0x2d || event->subtype == 0x17) || event->effect_team != NONE)
		{
			buffer.text[0] = 0;
			buffer.game_engine_event_team_name(event->effect_team);
			long length = wcslen(buffer.text);
			count = remaining > length ? length : remaining;
			wcsncpy(destination, buffer.text, count);
		}
	}
	else if (!wcsncmp(L"#cause_team_score", token, token_length) && event && event->cause_team != NONE)
	{
		buffer.text[0] = 0;
		game_engine_score_to_text(statborg_get_team_score(event->cause_team), buffer.text);
		count = unicode_string_vsnprintf(destination, remaining, L"%s", buffer.text);
		if (count < 0)
			count = remaining;
	}
	else if (!wcsncmp(L"#cause_team_opponent_score", token, token_length) && game_engine_event_is_teamplay())
	{
		long best_score;
		long team;
		long mode;

		buffer.text[0] = 0;
		best_score = 0x80000000;
		for (team = 0; team < 8; team++)
		{
			if (game_engine_team_has_players(team) && team != event->cause_team && best_score <= statborg_get_team_score(team))
				best_score = statborg_get_team_score(team);
		}

		mode = g_current_game_options->engine_index;
		if (mode >= 3 && (mode <= 4 || mode == 8))
			game_engine_format_time(best_score, buffer.text);
		else
			unicode_string_format(buffer.text, L"%d", best_score);

		count = unicode_string_vsnprintf(destination, remaining, L"%s", buffer.text);
		if (count < 0)
			count = remaining;
	}
	else if (!wcsncmp(L"#local_player_score", token, token_length))
	{
		if (g_render_view_storage.view_context.local_user != NONE)
		{
			long player_index = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];
			if (player_index != NONE)
			{
				buffer.text[0] = 0;
				game_engine_score_to_text(game_engine_get_individual_score(player_index), buffer.text);
				count = unicode_string_vsnprintf(destination, remaining, L"%s", buffer.text);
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
			s_event_player *player = event_player_get(player_index);
			if (player->team != NONE)
			{
				long team = player->team;
				buffer.text[0] = 0;
				game_engine_score_to_text(statborg_get_team_score(team), buffer.text);
				count = unicode_string_vsnprintf(destination, remaining, L"%s", buffer.text);
				if (count < 0)
					count = remaining;
			}
		}
	}
	else if (!wcsncmp(L"#score_to_win", token, token_length))
	{
		long score = g_current_game_options->score_to_win;
		buffer.text[0] = 0;
		game_engine_score_to_text(score, buffer.text);
		count = unicode_string_vsnprintf(destination, remaining, L"%s", buffer.text);
		if (count < 0)
			count = remaining;
	}
	else if (!wcsncmp(L"#local_spawn_time", token, token_length))
	{
		long player_index = player_get_index(g_render_view_storage.view_context.local_user);
		if (player_index != NONE)
		{
			s_event_player *player = event_player_get(player_index);
			count = unicode_string_vsnprintf(destination, remaining, L"%d", player->respawn_ticks);
			if (count < 0)
				count = remaining;
		}
	}
	else if (!wcsncmp(L"#local_lives_remaining", token, token_length))
	{
		long player_index = player_get_index(g_render_view_storage.view_context.local_user);
		if (player_index != NONE)
		{
			long lives = event_player_get(player_index)->lives;
			count = unicode_string_vsnprintf(destination, remaining, L"%d", lives);
			if (count < 0)
				count = remaining;
		}
	}
	else if (!wcsncmp(L"#switch_side_time", token, token_length))
	{
		long seconds = (short)g_multiplayer_match_state->round_time;
		count = unicode_string_vsnprintf(destination, remaining, L"%d", seconds);
		if (count < 0)
			count = remaining;
	}
	else
	{
		long engine_count = g_game_engine_table[g_multiplayer_match_state->engine_index]->get_event_token_text(token, token_length, event, destination, remaining);
		if (engine_count)
			count = engine_count;
		else
		{
			count = remaining > token_length ? token_length : remaining;
			wcsncpy(destination, token, count);
		}
	}

	return count;
}

/* plays the response's sound for the event, or one of its random sounds */
// @retail 0x19e770
void game_engine_event_play_sound(s_event_response *response, s_event *event)
{
	long delay;
	long sound_index;
	bool flag = TEST_FIELD_BIT(response->sound_flags.uses_sound_queue);
	long language = flag ? get_current_language() : 0;

	sound_index = response->sounds[language].index;
	if (response->sound_delay == 0.0f)
		delay = 0;
	else
		delay = game_seconds_to_ticks_round(response->sound_delay);

	if (response->permutation_count > 0)
	{
		real random = random_next_real(&g_random_seeds->seed, __FILE__, __LINE__);
		real sum = 0.0f;
		long i;

		for (i = 0; i < response->permutation_count; i++)
		{
			s_event_sound_permutation *permutation = &response->permutations[i];

			sum += permutation->weight;
			if (random > sum)
			{
				flag = TEST_FIELD_BIT(permutation->flags.uses_sound_queue);
				sound_index = permutation->sounds[language].index;
				break;
			}
		}
	}

	if (sound_index != NONE)
		game_event_sound_request(sound_index, delay, event, flag);
}

/* shows a player the response's text and timer and plays its sound */
// @retail 0x19e890
void game_engine_event_present_response(long player_index, s_event_response *response, s_event *event)
{
	s_event_player *player = event_player_get(player_index);
	s_event_globals *globals = ((s_event_globals_definition *)g_tag_instances[g_globals_tag->index & 0xffff].bytes)->globals;
	s_event *const *event_reference = &event;

	if (player->local_index != NONE && (!g_current_game_options->finish_countdown_started || (*event_reference)->type == 0 && event->subtype == 0x13))
	{
		if (response->string_handle != NONE && response->string_handle != 0)
		{
			word string[0x100];
			word plural_string[0x100];
			word text[0x100];
			word plural_text[0x100];

			string[0] = 0;
			localized_text_copy(globals->strings, response->string_handle, string);
			game_engine_event_format_text(string, 0x100, text, event);
			if (TEST_FIELD_BIT(response->flags.plural))
			{
				plural_string[0] = 0;
				localized_text_copy(globals->strings, response->plural_string_id, plural_string);
				game_engine_event_format_text(plural_string, 0x100, plural_text, event);
				hud_message_add_count(player->local_index, text, plural_text, event->f);
			}
			else
			{
				hud_message_queue_text(player->local_index, text);
			}
		}

		if (response->timer_string_id != NONE && response->timer_string_id != 0)
		{
			long seconds = response->text_display_time;
			word string[0x100];
			word text[0x100];

			string[0] = 0;
			localized_text_copy(globals->strings, response->timer_string_id, string);
			game_engine_event_format_text(string, 0x100, text, event);
			hud_set_timed_event_text(player->local_index, text, game_seconds_to_ticks_round((real)seconds));
		}

		game_engine_event_play_sound(response, event);
	}
}

/* the player's name, as the text shows it */
// @retail 0x19ea60
void s_event_name_buffer::game_engine_event_player_name(long player_index)
{
	word temp[0x100];

	wcsncpy(text, event_player_get(player_index)->name, 0xff);
	text[0xff] = 0;
	wcsncpy(temp, text, 0xff);
	temp[0xff] = 0;
	parse_text_substitutions(temp, 0x100);
	wcsncpy(text, temp, 0xff);
	text[0xff] = 0;
}

/* the team's name, as the text shows it; inline because retail expands it in
   game_engine_scoreboard_build's team rows (the name buffer cleared twice) while its callers here and in
   the postgame statistics keep the call */
// @retail 0x19eae0
inline void s_event_name_buffer::game_engine_event_team_name(long team)
{
	s_event_universal_globals *universal = ((s_event_globals_definition *)g_tag_instances[g_globals_tag->index & 0xffff].bytes)->universal;
	long team_names;

	text[0] = 0;
	team_names = universal->team_names;
	if (team_names != NONE)
	{
		localized_text_copy(team_names, string_get_text_handle(team == NONE ? 8 : team), text);
	}
}

// Delivers the event to the designated player or to all players when no recipient is specified.
// @retail 0x19eb30
void game_engine_event_dispatch(s_event *event)
{
	if (event->a == NONE)
	{
		s_player_iterator iterator;

		iterator.data = g_player_records;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
			game_engine_event_notify_player(event, iterator.index);
	}
	else
	{
		game_engine_event_notify_player(event, event->a);
	}
}

// Sends the event through the simulation when needed and delivers it locally when the game mode permits.
// @retail 0x19eb90
void game_engine_event_send(s_event *event)
{
	game_engine_event_send_inline(event);
}

// @retail 0x19ebb0
s_event *game_engine_event_initialize(long type, long subtype, s_event *event)
{
	game_engine_event_initialize_inline(event, type, subtype);
	return event;
}

// @retail 0x19ebe0
void game_engine_event_set_cause_player(long player_index, s_event *event)
{
	event->cause_player_index = player_index;
	event->cause_team = event_player_get(player_index)->team;
}

// @retail 0x19ec10
void game_engine_event_set_effect_player(s_event *event, long player_index)
{
	game_engine_event_set_effect_player_inline(event, player_index);
}
