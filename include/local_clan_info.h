#ifndef LOCAL_CLAN_INFO_H
#define LOCAL_CLAN_INFO_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "layout_checks.h"

/* player_slot_get_clan copies the record at +0x4e0 of the controller slot. A zero clan ID
   means no clan. Invitations use the name after the XUID. When the last member leaves,
   the game deletes the clan. */
#pragma pack(push, 2)
struct s_local_clan_info
{
	union { XUID xuid; unsigned __int64 clan_id; };
	union
	{
		byte data[0x69e - sizeof(XUID)];
		wchar_t name[(0x69e - sizeof(XUID)) / sizeof(wchar_t)];
	};
	dword member_count;
};
#pragma pack(pop)
CHECK_SIZE(s_local_clan_info, 0x6a2);
CHECK_OFFSET(s_local_clan_info, xuid, 0);
CHECK_OFFSET(s_local_clan_info, name, 0xc);
CHECK_OFFSET(s_local_clan_info, member_count, 0x69e);

#endif
