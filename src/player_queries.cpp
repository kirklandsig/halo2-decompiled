// @flags /O2 /Gr
/* Walks over the players (player_iterator_next and player_iterator_next_with_unit), finds the flag, bomb or ball
   that a player's unit carries (player_find_unit_item_of_type), and announces that a player or team is close to
   the score to win (player_announce_points_to_win). */

#include "base_definitions.h"
#include "unit_record.h"
#include "weapon_definition.h"
#include "globals.h"
#include "game_engine_events.h"
#include "player_queries.h"
#include "game_engine_state_queries.h"

enum
{
	k_weapon_slot_count = sizeof(((s_unit_record *)0)->weapon_object_indices) / sizeof(long),
	k_ten_points_left = 10,
	k_thirty_points_left = 30,
	k_sixty_points_left = 60
};

/* The events that announce how many points are left to win. They are subtypes in the event group
   _game_event_group_general (game_engine_events.h). */
enum e_score_warning_event
{
	_score_warning_sixty = 7,
	_score_warning_team_sixty = 8,
	_score_warning_thirty = 9,
	_score_warning_team_thirty = 10,
	_score_warning_ten = 0x2f,
	_score_warning_team_ten = 0x30
};

// Both functions take a pointer to the caller's s_player_iterator cast to long *.
// The pool cursor starts just after the player pointer.

// Goes on to the next player who has not left the game and returns true, or returns false when there are no more.
// A player waiting for a unit counts.
// @retail 0x19f240
bool player_iterator_next(long *iterator_storage)
{
	s_player_iterator *iterator = (s_player_iterator *)iterator_storage;
	s_record_pool_iterator *data_iterator = (s_record_pool_iterator *)&iterator->data;

	iterator->player = (s_player_datum *)data_iterator_next_calling(data_iterator);
	while (iterator->player && (iterator->player->flags & k_player_has_left_flag))
		iterator->player = (s_player_datum *)data_iterator_next_inlined(data_iterator);

	return iterator->player != 0;
}

/* Goes on to the next player who has a unit and returns true, or returns false when there are no more.
   A player who has left the game still counts. */
// @retail 0x19f300
bool player_iterator_next_with_unit(long *iterator_storage)
{
	s_player_iterator *iterator = (s_player_iterator *)iterator_storage;
	s_record_pool_iterator *data_iterator = (s_record_pool_iterator *)&iterator->data;

	iterator->player = (s_player_datum *)data_iterator_next_calling(data_iterator);
	while (iterator->player && iterator->player->unit_index == NONE)
		iterator->player = (s_player_datum *)data_iterator_next_inlined(data_iterator);

	return iterator->player != 0;
}

// Returns the object index of the first weapon of this objective type that the player's unit carries, or NONE.
// An objective, such as a flag or ball, is a weapon that takes one of the unit's weapon slots.
// @retail 0x19f3c0
long player_find_unit_item_of_type(long player_index, long objective_type)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long result = NONE;

	if (player->unit_index != NONE)
	{
		s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
		s_unit_record *unit = (s_unit_record *)headers[player->unit_index & k_object_pool_index_mask].object;
		long i;

		for (i = 0; i < k_weapon_slot_count; i++)
		{
			long item_index = unit->weapon_object_indices[i];

			if (item_index != NONE)
			{
				s_object_common_datum *item = headers[item_index & k_object_pool_index_mask].object;
				s_weapon_definition *definition =
					(s_weapon_definition *)g_tag_instances[item->definition_index & k_tag_index_mask].bytes;

				if (definition->objective_type == objective_type)
				{
					result = item_index;
					break;
				}
			}
		}
	}

	return result;
}

// Names the player who scored and that player's team as the cause of the announcement.
static inline void score_event_set_cause_player(s_event *event, long player_index)
{
	event->cause_player_index = player_index;
	event->cause_team = ((s_player_datum *)g_player_records->data)[player_index & k_player_slot_mask].team;
}

/* Announces exactly 10, 30 or 60 points left to win. In a team game the caller supplies the team's
   score and the event names the player who scored. A distributed client leaves the announcement to the host. */
// @retail 0x19f470
void player_announce_points_to_win(long player_index, long score)
{
	if (g_current_game->score_to_win - score == k_ten_points_left)
	{
		s_event event;

		game_engine_event_initialize_inline(&event, _game_event_group_general,
			game_engine_is_team_game() ? _score_warning_team_ten : _score_warning_ten);
		score_event_set_cause_player(&event, player_index);
		game_engine_event_send_inline(&event);
	}
	if (g_current_game->score_to_win - score == k_thirty_points_left)
	{
		s_event event;

		game_engine_event_initialize_inline(&event, _game_event_group_general,
			game_engine_is_team_game() ? _score_warning_team_thirty : _score_warning_thirty);
		score_event_set_cause_player(&event, player_index);
		game_engine_event_send_inline(&event);
	}
	if (g_current_game->score_to_win - score == k_sixty_points_left)
	{
		s_event event;

		game_engine_event_initialize_inline(&event, _game_event_group_general,
			game_engine_is_team_game() ? _score_warning_team_sixty : _score_warning_sixty);
		score_event_set_cause_player(&event, player_index);
		game_engine_event_send_inline(&event);
	}
}
