/* This machine keeps its local players, its last connection probe and its map progress here.
   It tracks roster requests separately for the party, the party being joined and the match. */

#ifndef SESSION_INTERFACE_GLOBALS_H
#define SESSION_INTERFACE_GLOBALS_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"
#include "layout_checks.h"
#include "network_qos.h"
#include "network_session_records.h"
#include "saved_game_variant_types.h"

/* Three session pointers in the order of e_network_session_slot, declared in network_lifecycle.h. */
struct s_network_session_list;

#pragma pack(push, 1)
/* One local slot in the session interface. Each session has its own request times in milliseconds.
   Reusing a session slot clears its times and refusals. */
struct s_session_interface_user
{
	bool valid;
	XUID xuid;                      /* Online account and guest number, or a locally generated ID. */
	byte unknown0d[3];
	long controller_index;
	byte properties[sizeof(s_player_properties)]; /* What the user asks the host to assign. */
	long voice_flags;               /* Low word holds the mute mask, high word the e_voice_player_flag bits. */
	long add_request_times[k_network_session_count];
	long update_request_times[k_network_session_count];
	long remove_request_times[k_network_session_count];
	/* A full session, a failed add or a host refusal stops retries for that session. The last byte is unused. */
	byte add_request_failed[k_network_session_count + 1];
};
#pragma pack(pop)
CHECK_SIZE(s_session_interface_user, 0xd0);

/* The session interface shares these settings across all local users. Session arrays use e_network_session_slot. */
struct s_session_interface_globals
{
	bool initialized;
	byte unknown01;
	wchar_t machine_name[k_machine_name_length];
	wchar_t session_name[k_session_name_length];
	bool has_qos_result;
	byte unknown63;
	s_qos_result connection_probe;  /* The other machines learn its downstream rate. */
	long address_translation_mode;  /* NAT type at the time of the probe. */
	long estimated_bandwidth;       /* Upload estimate saved with the probe, in bits per second, or NONE. */
	long player_limit;              /* Most players the upload estimate supports, or 16 without an estimate.
	                                   The menu uses qmaxm to show this as the maximum machine count. */

	long map_load_status;           /* e_map_load_status for the selected map. */
	long map_load_percent;          /* Includes maps the selected map depends on. */
	long hopper_index;              /* Playlist for displayed levels, or NONE. */
	s_session_interface_user users[MAXIMUM_PLAYERS_PER_MACHINE];

	long session_reset_count[k_network_session_count]; /* Last user_reset_count seen in each slot. */
	long last_properties_update_time[k_network_session_count]; /* Last successful machine update in milliseconds. */

	/* The host checks the saved roster version and rules before assigning player settings again. */
	long membership_version[k_network_session_count];
	byte cached_game_variants[k_network_session_count][k_game_variant_size];
	byte unknown790[0x7d4 - 0x790];
	s_network_session_list *session_list; /* The party, the party being joined and the match. */
};
CHECK_SIZE(s_session_interface_globals, 0x7d8);
CHECK_OFFSET(s_session_interface_globals, map_load_status, 0x90);
CHECK_OFFSET(s_session_interface_globals, users, 0x9c);

extern s_session_interface_globals g_network_session_interface_globals;

#endif
