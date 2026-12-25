/* Iteration, carried objectives and scoring announcements. */

#ifndef PLAYER_QUERIES_H
#define PLAYER_QUERIES_H

#include "base_definitions.h"
#include "player_datum.h"
#include "data_array.h"

/* An iterator over the players. From +4 it is an s_record_pool_iterator. The functions take it as a pointer
   to longs. */
struct s_player_iterator
{
	s_player_datum *player;
	s_record_pool *data;
	long datum_index;
	long index;
};

CHECK_SIZE(s_player_iterator, 0x10);
CHECK_OFFSET(s_player_iterator, data, 0x4);

/* Steps to the next player who has not left the game. Returns false when there are no more. */
bool __fastcall player_iterator_next(long *iterator_storage);

/* Steps to the next player who has a unit, even if the player has left the game. Returns false when there
   are no more. */
bool __fastcall player_iterator_next_with_unit(long *iterator_storage);

/* Returns the first of the unit's weapons with this objective type, or NONE. */
long __fastcall player_find_unit_item_of_type(long player_index, long objective_type);

/* Announces that a player is exactly 10, 30 or 60 points away from the score to win. Team games have
   events of their own. A network client (mode 4) leaves the announcement to the host. */
void __fastcall player_announce_points_to_win(long player_index, long score);

#endif
