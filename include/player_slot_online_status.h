/* The online status that a local player slot keeps (see player_slots.h). */

#ifndef PLAYER_SLOT_ONLINE_STATUS_H
#define PLAYER_SLOT_ONLINE_STATUS_H

#include "base_definitions.h"

/* The clan roster entry occupies 0x92 bytes at slot offset 0xb82. */
struct s_player_clan_roster_entry
{
	byte data[0x92];
};

/* Copies the membership record or clears it and returns false if the player has no clan. */
bool player_slot_get_clan_roster_entry(long index, s_player_clan_roster_entry *block);

void __fastcall player_slot_get_online_user(long player, dword *out);

#endif
