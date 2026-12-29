/* Walks over the players, finds the objective, such as a flag, that a player's unit carries, and announces that a
   player or team is close to the score to win. */

#ifndef PLAYER_QUERIES_H
#define PLAYER_QUERIES_H

#include "base_definitions.h"
#include "player_datum.h"
#include "data_array.h"

/* A walk over the players with player_iterator_next or player_iterator_next_with_unit.
   The caller sets data to the player pool and index to NONE before the first step.
   The three fields from data onward form an s_record_pool_iterator. */
struct s_player_iterator
{
	s_player_datum *player;  /* Current player, null at the end of the walk. */
	s_record_pool *data;
	long datum_index;  /* Player index including the pool identifier. */
	long index;  /* Slot in the pool. */
};

CHECK_SIZE(s_player_iterator, 0x10);
CHECK_OFFSET(s_player_iterator, data, 0x4);

/* Goes on to the next player who has not left the game and returns true, or returns false when there are no more.
   Pass the address of an s_player_iterator cast to long *. */
bool __fastcall player_iterator_next(long *iterator_storage);

/* Goes on to the next player who has a unit and returns true, or returns false when there are no more.
   A player who has left the game still counts. */
bool __fastcall player_iterator_next_with_unit(long *iterator_storage);

/* Returns the object index of the first weapon of this objective type that the player's unit carries,
   or NONE. The type is _weapon_objective_flag_or_bomb (weapon_objective_type.h) or _weapon_objective_ball
   (game_engine_defaults.h). */
long __fastcall player_find_unit_item_of_type(long player_index, long objective_type);

/* Announces when the player or team needs exactly 10, 30 or 60 more points to win.
   Team games use the team's round score and their own events. Distributed clients leave
   the announcement to the host. */
void __fastcall player_announce_points_to_win(long player_index, long score);

#endif
