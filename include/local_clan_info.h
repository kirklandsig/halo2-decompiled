/* The signed-in player's clan, used for invitations and membership changes. */

#ifndef LOCAL_CLAN_INFO_H
#define LOCAL_CLAN_INFO_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "layout_checks.h"

/* Bytes between xuid and member_count at offset 0x69e. */
enum { k_local_clan_data_size = 0x69e - sizeof(XUID) };

/* The game's view of the online service's XONLINE_TEAM. The clan lookup writes that record straight into the
   controller slot (player_slots_update.cpp), and player_slot_get_clan copies it from there. Invitations use
   the name at the start of the clan data. The name view spans the rest of that data as well.
   xuid identifies the clan. clan_id reads the qwUserID part of that identifier. */
#pragma pack(push, 2)
struct s_local_clan_info
{
	union
	{
		XUID xuid;
		unsigned __int64 clan_id;  /* Zero means no clan. */
	};
	union
	{
		byte data[k_local_clan_data_size];  /* XONLINE_TEAM's properties and the bytes after them */
		wchar_t name[k_local_clan_data_size / sizeof(wchar_t)];
	};
	dword member_count;  /* The last member to leave deletes the clan. */
};
#pragma pack(pop)
/* The menus round the storage for a local clan up to a whole number of dwords. */
#define k_local_clan_buffer_size 0x6a4
CHECK_SIZE(s_local_clan_info, 0x6a2);
CHECK_OFFSET(s_local_clan_info, xuid, 0);
CHECK_OFFSET(s_local_clan_info, name, 0xc);
CHECK_OFFSET(s_local_clan_info, member_count, 0x69e);

#endif
