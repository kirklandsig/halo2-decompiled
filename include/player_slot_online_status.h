/* The online account of a local player and the player's membership in a clan, which the menus read for the rank.
   Each controller has one slot for its player (player_slots.h). controller_index is 0 to 3. */

#ifndef PLAYER_SLOT_ONLINE_STATUS_H
#define PLAYER_SLOT_ONLINE_STATUS_H

#include "base_definitions.h"

enum { k_clan_roster_entry_size = 0x92 };

/* The player's own member record in the clan, an XONLINE_TEAM_MEMBER kept as bytes. Read its fields
   through s_clan_membership below. player_slots_update copies it into the slot after the member lookup. */
struct s_player_clan_roster_entry
{
	byte data[k_clan_roster_entry_size];
};

/* The menus' view of an s_player_clan_roster_entry, for the member's ID and rank. The packed
   s_online_player in friends_and_clan_lists.cpp has the same fields in the 0x92 bytes copied from the
   service. Four-byte alignment rounds this view up to 0x94 bytes. */
#pragma pack(push, 4)
struct s_clan_membership
{
	unsigned __int64 member_id; /* Online user ID, zero when the entry is empty. */
	byte user_flags_and_gamertag[0x1c - 0x8];
	long rank; /* an e_clan_rank (online_player_status_texts.h) */
	byte unknown20[0x86 - 0x20];
	byte service_flags[sizeof(dword)];  /* Unaligned. Bits 0 and 2 mark incoming and outgoing clan invites. */
	byte unknown8a[0x92 - 0x8a];
};
#pragma pack(pop)

/* Copies the player's own clan member record and returns true as soon as the clan ID is known, even while the
   member lookup is pending. Without a clan ID, clears the output and returns false. */
bool player_slot_get_clan_roster_entry(long controller_index, s_player_clan_roster_entry *membership);

/* Copies the entire XONLINE_USER of a controller's slot into user, even for a slot that is offline. */
void __fastcall player_slot_get_online_user(long controller_index, dword *user);

#endif
