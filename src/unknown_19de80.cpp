#include "unknown_11c920.h"
#include "globals.h"
#include "game_engine_events.h"
#include "engine_peer.h"
#include "language.h"
#include "unknown_0259d0.h"
#include <string.h>

// @flags /O2 /Ob1 /arch:SSE /Gr
#include "view_context_storage.h"

/* UNKNOWN_19DE80.CPP: the game engine events. An event names a cause (a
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
		byte bit0 : 1;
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
	long field_18_3;
	long plural_string_id;
	byte unknown20[0x3c - 0x20];
	real sound_delay;
	struct
	{
		byte bit0 : 1;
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
long function_19e1c0(s_event *event, long token_length, word const *token, word *destination, long count);
void function_19e890(long player_index, s_event_response *response, s_event *event);
/* a wide-string buffer filled by the event player- and team-name helpers */
struct s_event_name_buffer
{
	word text[0x100];
	void function_19ea60(long player_index);
	void function_19eae0(long team);
};

void function_1a0180(long tag_index, long string_handle, word *buffer);
long function_19fd00(long index);
int unicode_string_vsnprintf(word *buffer, long maximum_count, const word *format, ...);
word *function_1630e0(word *buffer, const word *format, ...);
long function_14de70(long local_player_index);
bool function_15eaf0();
bool function_161e10(long team);
long function_1587b0(long player_index);
long function_1587f0(long team);
void function_159130(long score, word *buffer);
void game_engine_format_time(long seconds, word *text);
void function_22d2ee(word *string, long maximum_length);
void function_23ef80(long sound_index, long delay, s_event *event, bool flag);
void function_24caac(long player_index, word const *text, word const *plural_text, long count);
void function_24cbee(long player_index, word const *text);
void function_24cc73(long player_index, word const *text, long value);


inline long game_seconds_to_ticks_round(real seconds)
{
	real ticks_real = (real)g_510c54->field_2_3 * seconds;
	long ticks;
	__asm
	{
		fld ticks_real
		fistp ticks
	}
	return ticks;
}


// @retail 0x19df10
s_event_response *function_19df10(s_event *event, long player_index, long audience)
{
	s_event_response *result = 0;
	s_event_globals *globals = ((s_event_globals_definition *)g_4e3b44[g_4e034c->index & 0xffff].bytes)->globals;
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

// @retail 0x19de80
void function_19de80(s_event *event, long player_index)
{
	s_event_player *player = event_player_get(player_index);
	s_event_response *response;

	if (player_index == event->cause_player_index && (response = function_19df10(event, player_index, 0)) != 0 ||
		player_index == event->effect_player_index && (response = function_19df10(event, player_index, 2)) != 0 ||
		player->team == event->cause_team && (response = function_19df10(event, player_index, 1)) != 0 ||
		player->team == event->effect_team && (response = function_19df10(event, player_index, 3)) != 0 ||
		(response = function_19df10(event, player_index, 4)) != 0)
	{
		function_19e890(player_index, response, event);
	}
}

/* copies the source into the buffer, replacing each token (a '#' and the
   lower-case letters and underscores after it) by its text for the event */
// @retail 0x19e0f0
void function_19e0f0(word const *string, long size, word *buffer, s_event *event)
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

			long (__fastcall *const expand_token)(s_event *, long, word const *, word *, long) = function_19e1c0;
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
static inline bool teams_enabled_19e1c0()
{
	bool result = false;

	if (g_55e4d0[g_4e9ae8->engine_index])
		result = TEST_FIELD_BIT(g_4e6948->flags184.bit0);
	return result;
}

/* writes the text of one token for the event, returning its length */
// @retail 0x19e1c0
long function_19e1c0(s_event *event, long token_length, word const *token, word *destination, long count)
{
	/* count comes in as the room left at destination and goes out as the count written */
	long remaining = count;
	s_event_name_buffer buffer;

	count = 0;

	if (!wcsncmp(L"#cause_player", token, token_length) && event && event->cause_player_index != NONE)
	{
		buffer.text[0] = 0;
		buffer.function_19ea60(event->cause_player_index);
		long length = wcslen(buffer.text);
		count = remaining > length ? length : remaining;
		wcsncpy(destination, buffer.text, count);
	}
	else if (!wcsncmp(L"#effect_player", token, token_length) && event && event->effect_player_index != NONE)
	{
		buffer.text[0] = 0;
		buffer.function_19ea60(event->effect_player_index);
		long length = wcslen(buffer.text);
		count = remaining > length ? length : remaining;
		wcsncpy(destination, buffer.text, count);
	}
	else if (!wcsncmp(L"#cause_team", token, token_length) && event)
	{
		if (event->type == 0 && (event->subtype == 0x2d || event->subtype == 0x17) || event->cause_team != NONE)
		{
			buffer.text[0] = 0;
			buffer.function_19eae0(event->cause_team);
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
			buffer.function_19eae0(event->effect_team);
			long length = wcslen(buffer.text);
			count = remaining > length ? length : remaining;
			wcsncpy(destination, buffer.text, count);
		}
	}
	else if (!wcsncmp(L"#cause_team_score", token, token_length) && event && event->cause_team != NONE)
	{
		buffer.text[0] = 0;
		function_159130(function_1587f0(event->cause_team), buffer.text);
		count = unicode_string_vsnprintf(destination, remaining, L"%s", buffer.text);
		if (count < 0)
			count = remaining;
	}
	else if (!wcsncmp(L"#cause_team_opponent_score", token, token_length) && teams_enabled_19e1c0())
	{
		long best_score;
		long team;
		long mode;

		buffer.text[0] = 0;
		best_score = 0x80000000;
		for (team = 0; team < 8; team++)
		{
			if (function_161e10(team) && team != event->cause_team && best_score <= function_1587f0(team))
				best_score = function_1587f0(team);
		}

		mode = g_4e6948->mode_180;
		if (mode >= 3 && (mode <= 4 || mode == 8))
			game_engine_format_time(best_score, buffer.text);
		else
			function_1630e0(buffer.text, L"%d", best_score);

		count = unicode_string_vsnprintf(destination, remaining, L"%s", buffer.text);
		if (count < 0)
			count = remaining;
	}
	else if (!wcsncmp(L"#local_player_score", token, token_length))
	{
		if (g_4b9ed8 != NONE)
		{
			long player_index = g_4e8c20->entries[g_4b9ed8];
			if (player_index != NONE)
			{
				buffer.text[0] = 0;
				function_159130(function_1587b0(player_index), buffer.text);
				count = unicode_string_vsnprintf(destination, remaining, L"%s", buffer.text);
				if (count < 0)
					count = remaining;
			}
		}
	}
	else if (!wcsncmp(L"#local_team_score", token, token_length) && function_15eaf0())
	{
		long player_index = function_14de70(g_4b9ed8);
		if (player_index != NONE)
		{
			s_event_player *player = event_player_get(player_index);
			if (player->team != NONE)
			{
				long team = player->team;
				buffer.text[0] = 0;
				function_159130(function_1587f0(team), buffer.text);
				count = unicode_string_vsnprintf(destination, remaining, L"%s", buffer.text);
				if (count < 0)
					count = remaining;
			}
		}
	}
	else if (!wcsncmp(L"#score_to_win", token, token_length))
	{
		long score = g_4e6948->score_to_win;
		buffer.text[0] = 0;
		function_159130(score, buffer.text);
		count = unicode_string_vsnprintf(destination, remaining, L"%s", buffer.text);
		if (count < 0)
			count = remaining;
	}
	else if (!wcsncmp(L"#local_spawn_time", token, token_length))
	{
		long player_index = function_14de70(g_4b9ed8);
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
		long player_index = function_14de70(g_4b9ed8);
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
		long seconds = (short)g_4e9ae8->we0;
		count = unicode_string_vsnprintf(destination, remaining, L"%d", seconds);
		if (count < 0)
			count = remaining;
	}
	else
	{
		long engine_count = g_55e4d0[g_4e9ae8->engine_index]->get_event_token_text(token, token_length, event, destination, remaining);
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
void function_19e770(s_event_response *response, s_event *event)
{
	long delay;
	long sound_index;
	bool flag = TEST_FIELD_BIT(response->sound_flags.bit0);
	long language = flag ? get_current_language() : 0;

	sound_index = response->sounds[language].index;
	if (response->sound_delay == 0.0f)
		delay = 0;
	else
		delay = game_seconds_to_ticks_round(response->sound_delay);

	if (response->permutation_count > 0)
	{
		real random = function_x82e52f(&g_4e7408->seed, __FILE__, __LINE__);
		real sum = 0.0f;
		long i;

		for (i = 0; i < response->permutation_count; i++)
		{
			s_event_sound_permutation *permutation = &response->permutations[i];

			sum += permutation->weight;
			if (random > sum)
			{
				flag = TEST_FIELD_BIT(permutation->flags.bit0);
				sound_index = permutation->sounds[language].index;
				break;
			}
		}
	}

	if (sound_index != NONE)
		function_23ef80(sound_index, delay, event, flag);
}

/* shows a player the response's text and timer and plays its sound */
// @retail 0x19e890
void function_19e890(long player_index, s_event_response *response, s_event *event)
{
	s_event_player *player = event_player_get(player_index);
	s_event_globals *globals = ((s_event_globals_definition *)g_4e3b44[g_4e034c->index & 0xffff].bytes)->globals;
	s_event *const *event_reference = &event;

	if (player->local_index != NONE && (!g_4e6948->flag1128 || (*event_reference)->type == 0 && event->subtype == 0x13))
	{
		if (response->string_handle != NONE && response->string_handle != 0)
		{
			word string[0x100];
			word plural_string[0x100];
			word text[0x100];
			word plural_text[0x100];

			string[0] = 0;
			function_1a0180(globals->strings, response->string_handle, string);
			function_19e0f0(string, 0x100, text, event);
			if (TEST_FIELD_BIT(response->flags.plural))
			{
				plural_string[0] = 0;
				function_1a0180(globals->strings, response->plural_string_id, plural_string);
				function_19e0f0(plural_string, 0x100, plural_text, event);
				function_24caac(player->local_index, text, plural_text, event->f);
			}
			else
			{
				function_24cbee(player->local_index, text);
			}
		}

		if (response->timer_string_id != NONE && response->timer_string_id != 0)
		{
			long seconds = response->field_18_3;
			word string[0x100];
			word text[0x100];

			string[0] = 0;
			function_1a0180(globals->strings, response->timer_string_id, string);
			function_19e0f0(string, 0x100, text, event);
			function_24cc73(player->local_index, text, game_seconds_to_ticks_round((real)seconds));
		}

		function_19e770(response, event);
	}
}

/* the player's name, as the text shows it */
// @retail 0x19ea60
void s_event_name_buffer::function_19ea60(long player_index)
{
	word temp[0x100];

	wcsncpy(text, event_player_get(player_index)->name, 0xff);
	text[0xff] = 0;
	wcsncpy(temp, text, 0xff);
	temp[0xff] = 0;
	function_22d2ee(temp, 0x100);
	wcsncpy(text, temp, 0xff);
	text[0xff] = 0;
}

/* the team's name, as the text shows it; inline because retail expands it in
   0x1608e0's team rows (the name buffer cleared twice) while its callers here and in
   the postgame statistics keep the call */
// @retail 0x19eae0
inline void s_event_name_buffer::function_19eae0(long team)
{
	s_event_universal_globals *universal = ((s_event_globals_definition *)g_4e3b44[g_4e034c->index & 0xffff].bytes)->universal;
	long team_names;

	text[0] = 0;
	team_names = universal->team_names;
	if (team_names != NONE)
	{
		if (team == NONE)
			team = 8;
		function_1a0180(team_names, function_19fd00(team), text);
	}
}

// @retail 0x19eb30
void function_19eb30(s_event *event)
{
	if (event->a == NONE)
	{
		s_player_iterator iterator;

		iterator.data = g_4e8c24;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
			function_19de80(event, iterator.index);
	}
	else
	{
		function_19de80(event, event->a);
	}
}

// @retail 0x19eb90
void function_19eb90(s_event *event)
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
