/* The online status that a local player slot keeps (see player_slots.h). */

#ifndef PLAYER_SLOT_ONLINE_STATUS_H
#define PLAYER_SLOT_ONLINE_STATUS_H

#include "base_definitions.h"

/* The online status of a player (0x92 bytes, at +0xb82 of a slot). */
struct s_player_slot_blockb82
{
	byte data[0x92];
};

/* Copies the online status of a slot. Without an online identity it is all zeros and the result is false. */
bool player_slot_get_online_status(long index, s_player_slot_blockb82 *block);

void __fastcall player_slot_get_online_user(long player, dword *out);

#endif
