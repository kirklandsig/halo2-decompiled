// @flags /O2 /Gr
/* Steps through the players, finds an item that a player's unit carries, and announces that a player is close
   to the score to win. */

#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "slot_owner.h"
#include "game_engine_events.h"
#include "player_queries.h"
#include "game_engine_state_queries.h"

/* Does the same as record_pool_iterator_step. The first step uses this function and the next ones
   data_iterator_next_inlined, to match the original's code. */
static inline byte *player_iterator_first(s_record_pool_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = record_pool_get_next_used_index(data, iterator->index + 1);
	byte *result;

	if (index != NONE)
	{
		result = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (*(short *)result << 16) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}
	return result;
}

/* Steps to the next player who has not left the game. Returns false when there are no more. */
// @retail 0x19f240
bool player_iterator_next(long *iterator_)
{
	s_player_iterator *iterator = (s_player_iterator *)iterator_;
	s_record_pool_iterator *data_iterator = (s_record_pool_iterator *)&iterator->data;

	iterator->player = (s_player_datum *)player_iterator_first(data_iterator);
	while (iterator->player && (iterator->player->flags & 2))
		iterator->player = (s_player_datum *)data_iterator_next_inlined(data_iterator);

	return iterator->player != 0;
}

/* Steps to the next player who has a unit, even if the player has left the game.
   Returns false when there are no more. */
// @retail 0x19f300
bool player_iterator_next_with_unit(long *iterator_)
{
	s_player_iterator *iterator = (s_player_iterator *)iterator_;
	s_record_pool_iterator *data_iterator = (s_record_pool_iterator *)&iterator->data;

	iterator->player = (s_player_datum *)player_iterator_first(data_iterator);
	while (iterator->player && iterator->player->unit_index == NONE)
		iterator->player = (s_player_datum *)data_iterator_next_inlined(data_iterator);

	return iterator->player != 0;
}

/* Returns the first of the four items of the player's unit whose tag has the given type, or NONE. */
// @retail 0x19f3c0
long player_find_unit_item_of_type(long player_index, long type)
{
	s_player_datum *player = (s_player_datum *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_player_datum));
	long result = NONE;

	if (player->unit_index != NONE)
	{
		s_player_object_header *headers = (s_player_object_header *)g_object_headers->data;
		s_player_unit *unit = (s_player_unit *)headers[player->unit_index & 0xffff].object;
		long i;

		for (i = 0; i < 4; i++)
		{
			long item_index = unit->items[i];

			if (item_index != NONE)
			{
				s_player_item *item = (s_player_item *)headers[item_index & 0xffff].object;
				s_player_item_tag *tag = (s_player_item_tag *)g_tag_instances[item->tag_index & 0xffff].bytes;

				if (tag->type == type)
				{
					result = item_index;
					break;
				}
			}
		}
	}

	return result;
}

/* Clears a game engine event to no players and teams, with its type and subtype. */
static inline void score_event_initialize(s_event *event, long type, long subtype)
{
	event->type = type;
	event->subtype = subtype;
	event->a = NONE;
	event->cause_player_index = NONE;
	event->cause_team = NONE;
	event->effect_player_index = NONE;
	event->effect_team = NONE;
	event->f = 0;
	event->g = NONE;
}

/* Names the player, and with it the team, that caused an event. */
static inline void score_event_set_cause_player(s_event *event, long player_index)
{
	event->cause_player_index = player_index;
	event->cause_team = ((s_player_datum *)g_player_records->data)[player_index & 0xffff].team;
}

/* Announces that a player is exactly 10, 30 or 60 points away from the score to win. Team games have events
   of their own. A network client (mode 4) leaves the announcement to the host. */
// @retail 0x19f470
void player_announce_points_to_win(long player_index, long score)
{
	if (g_current_game_options->score_to_win - score == 10)
	{
		s_event event;

		score_event_initialize(&event, 0, game_engine_is_team_game() ? 0x30 : 0x2f);
		score_event_set_cause_player(&event, player_index);
		if (g_current_game_options->mode != 4)
		{
			simulation_event_send_game_engine(&event);
			game_engine_event_dispatch(&event);
		}
	}
	if (g_current_game_options->score_to_win - score == 30)
	{
		s_event event;

		score_event_initialize(&event, 0, game_engine_is_team_game() ? 10 : 9);
		score_event_set_cause_player(&event, player_index);
		if (g_current_game_options->mode != 4)
		{
			simulation_event_send_game_engine(&event);
			game_engine_event_dispatch(&event);
		}
	}
	if (g_current_game_options->score_to_win - score == 60)
	{
		s_event event;

		score_event_initialize(&event, 0, game_engine_is_team_game() ? 8 : 7);
		score_event_set_cause_player(&event, player_index);
		if (g_current_game_options->mode != 4)
		{
			simulation_event_send_game_engine(&event);
			game_engine_event_dispatch(&event);
		}
	}
}
