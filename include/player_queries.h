/* Finding players and the objectives they carry, and announcing how many points they still need to win. */

#ifndef PLAYER_QUERIES_H
#define PLAYER_QUERIES_H

#include "base_definitions.h"
#include "player_datum.h"
#include "data_array.h"

/* The caller sets data to the player pool and index to NONE before the first step.
   The three fields from data onward form an s_record_pool_iterator. ctf_assault.cpp uses
   the same cursor with s_player_view for the current player. */
struct s_player_iterator
{
	s_player_datum *player;  /* Current player, null at the end of the walk. */
	s_record_pool *data;
	long datum_index;  /* Player index including the pool identifier. */
	long index;  /* Slot in the pool. */
};

CHECK_SIZE(s_player_iterator, 0x10);
CHECK_OFFSET(s_player_iterator, data, 0x4);

/* Returns true if the iterator advances to a player who has not left the game.
   Returns false when there are no more. */
bool __fastcall player_iterator_next(long *iterator_storage);

/* Returns true if the iterator advances to a player who has a unit.
   A player who has left the game still counts. Returns false when there are no more. */
bool __fastcall player_iterator_next_with_unit(long *iterator_storage);

/* Returns the object index of the first weapon with this objective type, or NONE. */
long __fastcall player_find_unit_item_of_type(long player_index, long objective_type);

/* Announces when the player or team needs exactly 10, 30 or 60 more points to win.
   Team games use the team's round score and their own events. Distributed clients leave
   the announcement to the host. */
void __fastcall player_announce_points_to_win(long player_index, long score);

#endif
