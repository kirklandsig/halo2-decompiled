/* The iterator over the players, and the fields of a player, its unit and the items it carries that the
   queries in player_queries.cpp read. */

#ifndef PLAYER_QUERIES_H
#define PLAYER_QUERIES_H

#include "base_definitions.h"
#include "data_array.h"
#include <stddef.h>

/* A player record of g_player_records (0x21c bytes). */
struct s_player_datum
{
	short identifier;
	byte flags;             /* bit 1: the player has left; player_iterator_next skips it */
	byte unknown03[0x2c - 3];
	long unit_index;        /* NONE when the player has no unit */
	byte unknown30[0xc0 - 0x30];
	char team;
	byte unknownc1[0x21c - 0xc1];
};
typedef char assert_player_datum_size[(sizeof(s_player_datum) == 0x21c) ? 1 : -1];
typedef char assert_player_datum_unit_index[(offsetof(s_player_datum, unit_index) == 0x2c) ? 1 : -1];
typedef char assert_player_datum_team[(offsetof(s_player_datum, team) == 0xc0) ? 1 : -1];

/* An iterator over the players. From +4 it is an s_record_pool_iterator. The functions take it as a pointer
   to longs. */
struct s_player_iterator
{
	s_player_datum *player;
	s_record_pool *data;
	long datum_index;
	long index;
};

/* An element of g_object_headers. */
struct s_player_object_header
{
	byte unknown00[8];
	byte *object;
};

/* A unit object with the four items it carries, NONE where there is none. */
struct s_player_unit
{
	byte unknown00[0x218];
	long items[4];
};

/* An item object. */
struct s_player_item
{
	long tag_index;
};

/* The tag of an item. */
struct s_player_item_tag
{
	byte unknown00[0x290];
	short type;
};

#endif
