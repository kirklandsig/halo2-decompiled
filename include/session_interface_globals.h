/* What the session interface (session_local_users.cpp) keeps: the users of this machine, its names, the state of its
   connection and of the selected map, and what it last told each session. */

#ifndef SESSION_INTERFACE_GLOBALS_H
#define SESSION_INTERFACE_GLOBALS_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"
#include "layout_checks.h"
#include "network_session_records.h"
#include "saved_game_variant_types.h"

/* The party's session, the one being joined and the match's. The owner_index of a session selects its entries in
   the arrays below. */
enum { k_interface_session_count = 3 };

/* A user of this machine, with the times in milliseconds of the last requests to each session. */
#pragma pack(push, 1)
struct s_session_interface_user
{
	bool valid;
	XUID xuid;
	byte unknown0d[3];
	long controller_index;
	byte properties[sizeof(s_player_properties)];
	long voice_flags;
	long add_request_times[k_interface_session_count];
	long update_request_times[k_interface_session_count];
	long remove_request_times[k_interface_session_count];
	byte add_request_failed[k_interface_session_count + 1];
};
#pragma pack(pop)
CHECK_SIZE(s_session_interface_user, 0xd0);

struct s_session_interface_globals
{
	bool initialized;
	byte unknown01;
	wchar_t machine_name[k_member_name_length];
	wchar_t session_name[k_member_description_length];
	bool has_qos_result;
	byte unknown63;
	union
	{
		byte connection_probe[32];
		struct
		{
			byte unknown64_00[0x14];
			long downstream_bandwidth;
		};
	};
	long address_translation_mode;
	long estimated_bandwidth;
	long maximum_machine_count;
	long map_load_status;
	long map_load_percent;
	long matchmaking_list_index;
	s_session_interface_user users[MAXIMUM_PLAYERS_PER_MACHINE];
	long session_reset_count[k_interface_session_count];
	long last_properties_update_time[k_interface_session_count];
	long membership_version[k_interface_session_count];
	byte cached_game_variants[k_interface_session_count][k_game_variant_size];
	byte unknown790[0x7d4 - 0x790];
	void *session_manager;
};
CHECK_SIZE(s_session_interface_globals, 0x7d8);
CHECK_OFFSET(s_session_interface_globals, map_load_status, 0x90);
CHECK_OFFSET(s_session_interface_globals, users, 0x9c);

extern s_session_interface_globals g_network_session_interface_globals;

#endif
