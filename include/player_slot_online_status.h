/* PLAYER_SLOT_ONLINE_STATUS.H: the online status block of a local player slot (player_slots.h, src/player_slots.cpp) */

#ifndef PLAYER_SLOT_ONLINE_STATUS_H
#define PLAYER_SLOT_ONLINE_STATUS_H

#include "base_definitions.h"

/* a player's online status block at +0xb82 of a slot (0x92 bytes) */
struct s_player_slot_blockb82
{
	byte data[0x92];
};

bool player_slot_get_online_status(long index, s_player_slot_blockb82 *block);

#endif
