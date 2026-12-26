/* The online status that a local player slot keeps (see player_slots.h). */

#ifndef PLAYER_SLOT_ONLINE_STATUS_H
#define PLAYER_SLOT_ONLINE_STATUS_H

#include "base_definitions.h"

/* The clan roster entry occupies 0x92 bytes at slot offset 0xb82. */
struct s_player_clan_roster_entry
{
	byte data[0x92];
};

/* The part of the record that the menus read; it is an XONLINE_TEAM_MEMBER. The record has 0x92 bytes and the long pads
   this to 0x94. */
#pragma pack(push, 4)
struct s_clan_membership
{
	unsigned __int64 member_id; /* zero without a clan */
	byte unknown08[0x1c - 0x8];
	long rank; /* an e_clan_rank */
	byte unknown20[0x94 - 0x20];
};
#pragma pack(pop)

/* Copies the membership record or clears it and returns false if the player has no clan. */
bool player_slot_get_clan_roster_entry(long index, s_player_clan_roster_entry *membership);

void __fastcall player_slot_get_online_user(long player, dword *user);

#endif
