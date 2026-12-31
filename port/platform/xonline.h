/* port: the online service header, as the game uses it: users and their
   ids, sign-in, tasks, friends, presence, invitations, mute lists,
   messages, clans (teams), matchmaking, statistics, arbitration, storage,
   feedback and notifications. There is no online service for the port:
   port/online/online_service_offline.cpp answers the calls so that the game carries
   on without one. In a build with PORT_ONLINE_NATIVE, the native network,
   online_native.cpp answers start-up and clean-up, and online_accounts.cpp
   the accounts and sign-in. "Natively" below means that build.

   Start at "the calls" for what the game asks and how the port answers
   with and without the native network. The preceding sections give
   the records and constants for each service.

   Every layout and constant here was read from the game's own code: field
   offsets, widths and sizes from the matched functions named beside them
   (in our own build, which is byte-identical to retail for those
   functions), the constants from the values they compare against or
   pass. Fields the game never touches are padding named for their
   offsets. Several structures are byte-packed because the game's own
   copies of them are an odd number of bytes long. */
#ifndef PORT_XONLINE_H
#define PORT_XONLINE_H

#include "xtl_net.h"

/* ---- users ------------------------------------------------------------ */

/* a user id: 12 bytes, 4-byte aligned (s_online_player_data_globals holds
   three at 0x34, 0x40 and 0x4c; online_friend_copy 0x8cec0 copies three dwords).
   The low two bits of dwUserFlags are the guest number (xuid_equal
   0x63d00, online_mutelists_refresh 0x6c170: test 3). The game names the
   tag (struct _XUID). */
#pragma pack(push, 4)
typedef struct _XUID
{
	ULONGLONG qwUserID;
	DWORD dwUserFlags;
} XUID;
#pragma pack(pop)

#define PORT_XONLINE_GUEST_MASK 3
#define XOnlineUserGuestNumber(flags) ((DWORD)(flags) & PORT_XONLINE_GUEST_MASK)
#define XOnlineIsUserGuest(flags) (XOnlineUserGuestNumber(flags) != 0)
/* the same id and the same guest number (xuid_equal 0x63d00) */
static inline BOOL __stdcall XOnlineAreUsersIdentical(const XUID *a, const XUID *b)
{
	return a->qwUserID == b->qwUserID && ((a->dwUserFlags ^ b->dwUserFlags) & PORT_XONLINE_GUEST_MASK) == 0;
}

/* 16: online_friends.cpp copies at most this many characters; the user
   record's name runs from +0xc to +0x1c */
#define XONLINE_GAMERTAG_SIZE 16
/* online_get_logon_users 0x6ced0 clears and copies four users;
   controller_index_next stops after 3 */
#define XONLINE_MAX_LOGON_USERS 4

/* a signed-in user: 0x70 bytes (online_get_logon_users copies 0x70 dwords
   for four; s_player_slot_view holds one from 0x470 to 0x4e0) */
typedef struct port_xonline_user
{
	XUID xuid;                                /* +0 */
	char szGamertag[XONLINE_GAMERTAG_SIZE];   /* +0xc */
	DWORD dwUserOptions;                      /* +0x1c, online_user_requires_passcode 0x6c830 */
	BYTE passcode[4];                         /* +0x20, c_passcode_screen::on_event 0x2ba531 compares it as a dword */
	BYTE port_unused24[0x6c - 0x24];
	HRESULT hr;                               /* +0x6c, online_mutelists_refresh 0x6c170 */
} XONLINE_USER;

#define XONLINE_USER_OPTION_REQUIRE_PASSCODE 0x01   /* 0x6c830: test byte [ecx+0x1c], 1 */

/* the buttons of a pass code, as online_passcode_from_button 0x6c850 maps the game's */
#define XONLINE_PASSCODE_DPAD_UP 1
#define XONLINE_PASSCODE_DPAD_DOWN 2
#define XONLINE_PASSCODE_DPAD_LEFT 3
#define XONLINE_PASSCODE_DPAD_RIGHT 4
#define XONLINE_PASSCODE_GAMEPAD_X 5
#define XONLINE_PASSCODE_GAMEPAD_Y 6
#define XONLINE_PASSCODE_GAMEPAD_LEFT_TRIGGER 9
#define XONLINE_PASSCODE_GAMEPAD_RIGHT_TRIGGER 10

/* ---- tasks ------------------------------------------------------------ */

/* an asynchronous request; the game keeps it in a void * and compares it
   with 0 and NONE */
typedef struct port_xonlinetask *XONLINETASK_HANDLE;
typedef XONLINETASK_HANDLE *PXONLINETASK_HANDLE;

/* what XOnlineTaskContinue returns while a task lives (online_task_update
   0x6c450: 0 and 0x1500f2 keep it running, 0x1500f1 has results; the
   game's own task result handler online_file_task_finished 0x6c4a0 treats 0x1500f0
   like S_OK as a finished task's result) */
#define XONLINETASK_S_RUNNING ((HRESULT)0x00000000)
#define XONLINETASK_S_SUCCESS ((HRESULT)0x001500f0)
#define XONLINETASK_S_RESULTS_AVAIL ((HRESULT)0x001500f1)
#define XONLINETASK_S_RUNNING_IDLE ((HRESULT)0x001500f2)

/* ---- sign-in ---------------------------------------------------------- */

/* the start-up parameters, an incomplete type because nothing reads them;
   transport_start_network_libraries passes the address of a zeroed dword */
typedef struct port_xonline_startup_params XONLINE_STARTUP_PARAMS;

/* what the sign-in task ends with (online_task_get_logon_status 0x6cd50) */
#define XONLINE_S_LOGON_CONNECTION_ESTABLISHED ((HRESULT)0x001510f0)
#define XONLINE_S_LOGON_USER_HAS_MESSAGE ((HRESULT)0x001512f0)
#define XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE ((HRESULT)0x80151001)
#define XONLINE_E_LOGON_UPDATE_REQUIRED ((HRESULT)0x80151002)
#define XONLINE_E_LOGON_SERVERS_TOO_BUSY ((HRESULT)0x80151003)
#define XONLINE_E_LOGON_CONNECTION_LOST ((HRESULT)0x80151004)
#define XONLINE_E_LOGON_KICKED_BY_DUPLICATE_LOGON ((HRESULT)0x80151005)
#define XONLINE_E_LOGON_INVALID_USER ((HRESULT)0x80151006)
#define XONLINE_E_LOGON_USER_ACCOUNT_REQUIRES_MANAGEMENT ((HRESULT)0x80151200)

/* the saved sign-in a launched program takes over: 0x204 bytes, which
   xbox_launch_content_downloader 0x22387b copies whole */
typedef struct port_xonline_logon_state
{
	BYTE port_unused00[0x204];
} XONLINE_LOGON_STATE;

/* the launch data the downloader is started with: 0xc00 bytes (the size
   of the launch data), zeroed from a first dword; the sign-in state at
   +0x10 (xbox_launch_content_downloader 0x22387b) */
typedef struct port_ld_downloader
{
	DWORD port_unused00;
	BYTE port_unused04[0x10 - 4];
	XONLINE_LOGON_STATE LogonState;
	BYTE port_unused214[MAX_LAUNCH_DATA_SIZE - 0x214];
} LD_DOWNLOADER;

/* a service's address: 0xc bytes, its address at +4
   (online_disconnect_from_service_20 0x6d220) */
typedef struct port_xonline_service_info
{
	DWORD port_unused00;
	IN_ADDR serviceIP;
	DWORD port_unused08;
} XONLINE_SERVICE_INFO;

/* the kinds of address translation between the console and the service
   (online_get_nat_type 0x6b550) */
#define XONLINE_NAT_OPEN 1
#define XONLINE_NAT_MODERATE 2
#define XONLINE_NAT_STRICT 3

/* ---- friends ---------------------------------------------------------- */

/* a friend: 0x56 bytes, byte-packed (online_friends_answer_request 0x8ce40
   copies 0x15 dwords and a word; online_friend_copy 0x8cec0 reads the
   state at +0x1c, the session at +0x28 and the title at +0x30;
   online_friend_get_presence_status reads the state data's size at +0x34 and the data from
   +0x35; handle_start 0x22f3b5 writes the invitation time at +0x20) */
#pragma pack(push, 1)
typedef struct port_xonline_friend
{
	XUID xuid;
	char szGamertag[XONLINE_GAMERTAG_SIZE];
	DWORD dwFriendState;
	FILETIME gameinviteTime;
	XNKID sessionID;
	DWORD dwTitleID;
	BYTE StateDataSize;
	BYTE StateData[32];
	BYTE port_unused55;
} XONLINE_FRIEND;
#pragma pack(pop)

/* the friends a list can hold (online_friends_get_latest 0x8cd60 pushes
   0x64) */
#define MAX_FRIENDS 100

/* dwFriendState (online_friend_state_get_flags 0x8cf00) */
#define XONLINE_FRIENDSTATE_FLAG_ONLINE 0x00000001
#define XONLINE_FRIENDSTATE_FLAG_PLAYING 0x00000002
#define XONLINE_FRIENDSTATE_FLAG_VOICE 0x00000008
#define XONLINE_FRIENDSTATE_FLAG_JOINABLE 0x00000010
#define XONLINE_FRIENDSTATE_FLAG_SENTINVITE 0x04000000
#define XONLINE_FRIENDSTATE_FLAG_RECEIVEDINVITE 0x08000000
#define XONLINE_FRIENDSTATE_FLAG_INVITEREJECTED 0x20000000
#define XONLINE_FRIENDSTATE_FLAG_SENTREQUEST 0x40000000
#define XONLINE_FRIENDSTATE_FLAG_RECEIVEDREQUEST 0x80000000

/* answers to a friend request (online_friends_answer_request 0x8ce40) */
typedef enum port_xonline_request_answer_type
{
	XONLINE_REQUEST_NO = 0,
	XONLINE_REQUEST_YES = 1,
	XONLINE_REQUEST_BLOCK = 2
} XONLINE_REQUEST_ANSWER_TYPE;

/* answers to a game invitation from a friend
   (online_friends_answer_game_invite 0x8d050 turns the game's own answers
   0, 1 and 2 into 1, 0 and 2) */
typedef enum port_xonline_gameinvite_answer_type
{
	XONLINE_GAMEINVITE_NO = 0,
	XONLINE_GAMEINVITE_YES = 1,
	XONLINE_GAMEINVITE_REMOVE = 2
} XONLINE_GAMEINVITE_ANSWER_TYPE;

/* answers to an invitation from another player or a clan
   (online_game_invite_answer 0x8d0b0 turns the game's own answers
   0, 1 and 2 into 1, 0 and 2) */
typedef enum port_xonline_peer_answer_type
{
	XONLINE_PEER_ANSWER_NO = 0,
	XONLINE_PEER_ANSWER_YES = 1,
	XONLINE_PEER_ANSWER_NEVER = 2
} XONLINE_PEER_ANSWER_TYPE;

/* an invitation being answered: 0x30 bytes (online_game_invite_answer
   0x8d0b0 fills the inviter at +0, the name at +0xc, the title at +0x1c,
   the session at +0x20 and the time at +0x28) */
typedef struct port_xonline_gameinvite_answer_info
{
	XUID xuidInvitingUser;
	char szInvitingUserGamertag[XONLINE_GAMERTAG_SIZE];
	DWORD dwTitleID;
	XNKID SessionID;
	FILETIME GameInviteTime;
} XONLINE_GAMEINVITE_ANSWER_INFO;

/* an invitation accepted outside the game (handle_start 0x22f3b5 copies
   the friend from +0 and reads the time at +0x64; its frame leaves up to
   0x9c bytes, of which the game reads these) */
typedef struct port_xonline_accepted_gameinvite
{
	XONLINE_FRIEND InvitingFriend;
	BYTE port_unused56[0x64 - 0x56];
	FILETIME InviteAcceptTime;
} XONLINE_ACCEPTED_GAMEINVITE;

/* how long an accepted invitation stays valid, in seconds (handle_start
   0x22f3b5 compares with 0x218711a00 hundred-nanosecond units) */
#define XONLINE_ACCEPTED_GAMEINVITE_EXPIRATION_INTERVAL 900

/* ---- presence --------------------------------------------------------- */

/* a user's presence: 0x3d bytes, byte-packed (online_presence_get_latest
   0x8c470 clears count * 0x3d bytes; friends_lists_update_presence
   0x1a3dfe reads the state at +0xc, the session at +0x10, the title at
   +0x18, the state data's size at +0x1c and the data from +0x1d) */
#pragma pack(push, 1)
typedef struct port_xonline_presence
{
	XUID xuid;
	DWORD dwUserState;
	XNKID SessionID;
	DWORD dwTitleID;
	BYTE StateDataSize;
	BYTE StateData[32];
} XONLINE_PRESENCE;
#pragma pack(pop)

/* dwUserState (online_presence_get_flags 0x8c280) */
#define XONLINE_PRESENCE_FLAG_ONLINE 0x00000001
#define XONLINE_PRESENCE_FLAG_PLAYING 0x00000002
#define XONLINE_PRESENCE_FLAG_VOICE 0x00000008
#define XONLINE_PRESENCE_FLAG_JOINABLE 0x00000010
#define XONLINE_PRESENCE_FLAG_RECEIVEDTEAMRECRUIT 0x00000100
#define XONLINE_PRESENCE_FLAG_RECEIVEDCOMPREMINDER 0x00000200
#define XONLINE_PRESENCE_FLAG_RECEIVEDCOMPREQUEST 0x00000400
#define XONLINE_PRESENCE_FLAG_RECEIVEDTITLECUSTOM 0x00000800
#define XONLINE_PRESENCE_FLAG_RECEIVEDINVITE 0x08000000
#define XONLINE_PRESENCE_FLAG_RECEIVEDREQUEST 0x80000000

/* a notification: byte-packed, the type at +0, the message at +1 and its
   flags at +5 (online_notification_receive 0x6d080; its frame leaves 0xc bytes) */
#pragma pack(push, 1)
typedef struct port_xonline_notification_ex_info
{
	BYTE bMessageType;
	DWORD dwMessageID;
	DWORD dwNotifyFlags;
} XONLINE_NOTIFICATION_EX_INFO;
#pragma pack(pop)

/* ---- mute lists -------------------------------------------------------- */

/* the users a mute list holds (online_mutelist_get 0x58b70 pushes 0xfa) */
#define MAX_MUTELISTUSERS 250

/* a muted user: 0x10 bytes, the id first (online_mutelist_contains 0x58cb0
   steps by 0x10 and compares three dwords) */
typedef struct port_xonline_mutelistuser
{
	XUID xuid;
	DWORD port_unused0c;
} XONLINE_MUTELISTUSER;

/* ---- messages --------------------------------------------------------- */

/* a message being built or sent; the game keeps it in a dword and
   compares it with 0 and NONE */
typedef struct port_xonline_msg *XONLINE_MSG_HANDLE;

/* a message's summary: 0x40 bytes (online_messages_enumerate 0x8e750
   reserves 0x1f40 for 125). The game reads it through its own
   s_online_message_service_summary (include/network/online/online_message_entries.h), which is the layout a
   native implementation fills. */
typedef struct port_xonline_msg_summary
{
	BYTE port_unused00[0x40];
} XONLINE_MSG_SUMMARY;

/* online_message_details 0x8e950 pushes 0x10 */
#define XONLINE_MSG_FLAG_READ 0x10

/* ---- clans (teams) ---------------------------------------------------- */

/* a clan's description: the name (16 characters), description, motto and
   address (256 each) from +0 (update_title 0x237a74 at 0x3730, 0x3750,
   0x3950 and 0x3b50 of its screen); the screen (0x3db8 bytes,
   virtual_keyboard_screen_load) ends 0x688 bytes after it */
typedef struct port_xonline_team_properties
{
	WCHAR wszTeamName[16];
	WCHAR wszDescription[256];
	WCHAR wszMotto[256];
	WCHAR wszURL[256];
	BYTE port_unused620[0x688 - 0x620];
} XONLINE_TEAM_PROPERTIES;

/* a clan: 0x6a2 bytes, 2-byte aligned (online_team_get_details 0xabdb0
   clears 0x1a8 dwords and a word; the window manager's g_window_manager holds one
   at +0x754 and a member right after it at +0xdf6; s_player_slot_view's
   copy runs from +0x4e0 to +0xb82), its description at +0xc
   (clan_name_cache_update 0x8bf70) */
typedef struct port_xonline_team
{
	BYTE port_unused00[0xc];
	XONLINE_TEAM_PROPERTIES TeamProperties;
	BYTE port_unused694[0x6a2 - 0x694];
} XONLINE_TEAM;

/* a member's standing: 0x6a bytes (online_team_member_set_rank 0xac360
   copies 0x1a dwords and a word; online_team_create 0xabe60 writes the privilege mask at +0 and a
   word size at +4) */
#pragma pack(push, 2)
typedef struct port_xonline_team_member_properties
{
	DWORD dwPrivileges;
	WORD TeamMemberDataSize;
	BYTE port_unused06[0x6a - 6];
} XONLINE_TEAM_MEMBER_PROPERTIES;
#pragma pack(pop)

/* a clan member: 0x92 bytes, 2-byte aligned (online_team_member_get_details
   0xac250 clears 0x24 dwords and a word; g_window_manager holds one at +0xdf6, and
   the slot view in player_slots_update.cpp, whose size the game asserts, one
   at +0xb82 with a long right after it at +0xc14), its id at +0, name at
   +0xc and standing at +0x1c (online_team_member_set_rank) */
#pragma pack(push, 2)
typedef struct port_xonline_team_member
{
	XUID xuidTeamMember;
	char szGamertag[XONLINE_GAMERTAG_SIZE];
	XONLINE_TEAM_MEMBER_PROPERTIES TeamMemberProperties;
	BYTE port_unused86[0x92 - 0x86];
} XONLINE_TEAM_MEMBER;
#pragma pack(pop)

/* ---- matchmaking ------------------------------------------------------- */

/* the game's own table g_online_match_attribute_spec_table holds { 0, 8 } seven times: a type and a
   length, one dword each. The game names the tag (online_attributes.h). */
typedef struct _XONLINE_ATTRIBUTE_SPEC
{
	DWORD port_type;
	DWORD port_length;
} XONLINE_ATTRIBUTE_SPEC;

/* attribute types (g_online_match_attribute_spec_table; online_match_search_build_parameters 0xb4a90
   writes 0xf00000 for an absent value) */
#define X_ATTRIBUTE_DATATYPE_INTEGER 0x00000000
#define X_ATTRIBUTE_DATATYPE_NULL 0x00f00000

/* the game casts its own s_online_search_parameter or s_online_session_attribute array */
typedef struct port_xonline_attribute *PXONLINE_ATTRIBUTE;

/* a search result (online_match_search_get_results 0x8fb30): the session at +4, the host
   at +0xc, its key at +0x30, the open and filled slots from +0x40 and the
   attribute count at +0x50; the attributes follow */
typedef struct port_xonline_match_searchresult
{
	DWORD port_unused00;
	XNKID SessionID;
	XNADDR HostAddress;
	XNKEY KeyExchangeKey;
	DWORD dwPublicOpen;
	DWORD dwPrivateOpen;
	DWORD dwPublicFilled;
	DWORD dwPrivateFilled;
	DWORD dwNumAttributes;
} *PXONLINE_MATCH_SEARCHRESULT;

/* ---- statistics and arbitration ---------------------------------------- */

/* one statistic: 0x10 bytes (s_statistics_report holds 224 in 0xe00), its id at
   +0, its type at +4 and its value at +8 (online_statistics_report_add_entry 0x73e00) */
typedef struct port_xonline_stat
{
	WORD wID;
	DWORD type;
	union
	{
		LONG lValue;
		long long llValue;
	};
} XONLINE_STAT;

#define XONLINE_STAT_LONG 1          /* online_statistics_report_add_entry */
#define XONLINE_STAT_LONGLONG 2

/* A statistics request identifies a player or clan and a leaderboard.
   It gives the count and address of the statistics. The game casts its own
   0x18-byte s_cache_property_record to a pointer to this type.
   The game keeps this type at 0x18 bytes even on 64-bit ARM.
   Native ARM64 host code uses an eight-byte pointer, so its copy of
   this type is 0x20 bytes. The port's statistics calls ignore the records.
   Host code with that larger layout must not index the game's array. */
typedef struct port_xonline_stat_spec
{
	XUID xuidUser;
	DWORD port_unused0c;
	DWORD port_unused10;
	void *port_unused14;
} XONLINE_STAT_SPEC;

/* A statistics procedure holds its id at +0 and its arguments from +8.
   online_statistics_report_add_entry steps by 0x88 bytes per procedure.
   On 32-bit x86, the host's C compiler can align a 64-bit integer to
   four bytes. The explicit gaps keep the arguments at +8 and
   Conditional.StatToCompare at +0x20 on that layout too. */
typedef struct port_xonline_stat_proc
{
	WORD wProcedureID;
	BYTE port_unused02[6];
	union
	{
		struct
		{
			XUID xuid;                  /* +8 */
			DWORD dwLeaderBoardID;      /* +0x14 */
			BYTE bComparisonType;       /* +0x18 */
			BYTE port_unused19[7];
			XONLINE_STAT StatToCompare; /* +0x20 */
		} Conditional;
		struct
		{
			XUID xuid;                  /* +8 */
			DWORD dwLeaderBoardID;      /* +0x14 */
			DWORD dwConditionalIndex;   /* +0x18 */
			DWORD dwNumStats;           /* +0x1c */
			XONLINE_STAT *pStats;       /* +0x20 */
		} Update;
		BYTE port_unused08[0x88 - 8];
	};
} XONLINE_STAT_PROC;

/* procedure ids and comparisons (online_statistics_report_add_entry) */
#define XONLINE_STAT_PROCID_UPDATE_REPLACE 0x8001
#define XONLINE_STAT_PROCID_UPDATE_INCREMENT 0x8003
#define XONLINE_STAT_PROCID_CONDITIONAL 0x8007
#define XONLINE_STAT_COMPTYPE_LESS 4
#define XONLINE_STAT_COMPTYPE_EXISTS 6
#define XONLINE_STAT_COMPTYPE_NOT_EXISTS 7

/* what a statistics write returns (online_stats_write_succeeded only
   passes its address) */
typedef struct port_xonline_stat_attachment_reference *PXONLINE_STAT_ATTACHMENT_REFERENCE;

/* a round of a session: the session at +0 and the round at +8
   (online_round_register 0x924e0) */
typedef struct port_xonline_arb_id
{
	XNKID SessionID;
	ULONGLONG qwRoundID;
} XONLINE_ARB_ID;

/* ---- feedback ---------------------------------------------------------- */

/* the kinds of feedback (online_feedback_send 0x8d3d0's table) */
typedef enum port_xonline_feedback_type
{
	XONLINE_FEEDBACK_NEG_NICKNAME = 0,
	XONLINE_FEEDBACK_NEG_GAMEPLAY = 1,
	XONLINE_FEEDBACK_NEG_SCREAMING = 2,
	XONLINE_FEEDBACK_NEG_HARASSMENT = 3,
	XONLINE_FEEDBACK_NEG_LEWDNESS = 4,
	XONLINE_FEEDBACK_POS_ATTITUDE = 5,
	XONLINE_FEEDBACK_POS_SESSION = 6
} XONLINE_FEEDBACK_TYPE;

/* one pointer (online_feedback_send reserves 4 bytes and writes NULL) */
typedef struct port_xonline_feedback_params
{
	const void *lpStringParam;
} XONLINE_FEEDBACK_PARAMS;

/* ---- the calls ---------------------------------------------------------
   Each call returns an HRESULT unless noted. Calls that start a task
   take the address of its handle. Most also take an event, which the
   game always passes as NULL. The storage transfers take two zeros in
   front of the task's address, and nothing in the game says which of
   them is the event.
   Arguments the game always passes as 0 are declared DWORD. Those it
   always passes as NULL are declared const void *. A parameter named zero
   or null is one of these. A number after the name is its place among the
   arguments, counted from 0.

   Calling convention: at every call site in the game's compiled code the
   arguments are pushed and the caller never takes them off the stack
   again, so every call is __stdcall (the game's own declaration of
   XOnlineQuerySearch in online_result_cache.cpp says the same).

   Natively (port/online/online_native.cpp): XOnlineStartup
   returns S_OK, so transport_start_network_libraries 0x8d840 starts the transport when the
   link is up, and XOnlineCleanup S_OK. The accounts and
   sign-in are native too (online_accounts.cpp: XOnlineGetUsers, XOnlineLogon,
   XOnlineLogonTaskGetResults, XOnlineTaskContinue, XOnlineTaskClose):
   the machine's accounts are the port's setting (PORT_ONLINE_ACCOUNTS,
   port/online/online_host.h), and with none every answer is the offline
   one below. A sign-in with a local account gets a task when a slot
   and an output pointer are available. online_logon_add_user keeps
   its index in g_online_logon_task_index. XOnlineTaskContinue and
   XOnlineLogonTaskGetResults both return XONLINETASK_S_RUNNING while
   the task runs. The online task screen waits on status 0 from
   online_task_get_logon_status (0x6cd50).
   The first XOnlineTaskContinue after one second ends the task.
   Both calls then return XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE
   (status 4). online_logon_task_update (0x6c2a0) marks the task
   as failed and the profile's sign_in_failed (0x24ba33) runs, as
   when a console cannot reach the service. Status 1 (connected)
   is never given, so nobody is signed in and the rest stays as it is
   offline. Every other call answers as below.

   With the transport up and no accounts, the game makes these calls, each
   answered offline (port/online/online_service_test.cpp checks them
   through the game's own code, and online_service_offline.cpp names each answer's
   readers): its frames make none (online_tasks_update 0x6b4a0 updates the
   online tasks only with a sign-in task); sign-in calls XOnlineLogon once
   per attempt and gets no task; the screens call XOnlineGetUsers,
   XOnlineGetLogonUsers, XOnlineFriendsGetAcceptedGameInvite,
   XOnlineFriendsGetTitleName and XOnlineTitleIdIsSameTitle; storage calls
   XOnlineStorageCreateServerPath. The downloader launch also calls
   XOnlineSaveLogonState without a sign-in.

   Offline, from the callers. The transport never starts (xtl_net.h,
   XNetGetEthernetLinkStatus), so sign-in never starts (online_logon_add_user
   0x6c8b0 needs the transport), the sign-in task g_online_logon_task_index stays NONE and
   online_logon_connected() is false.
   - New tasks other than sign-in require that test through
     online_task_new_if_logged_on 0x6b730 or online_task_allocate_if_logged_on's
     own test for statistics and arbitration. Restarting an existing
     friends task skips the test. If one is reached anyway, it
     returns a negative HRESULT. The game usually frees the task slot
     (online_task_close 0x6b640) and treats the service as unavailable.
     Failed mute list startup, mute list reads and game invitation
     answers leave the new slot allocated.
     XOnlineTaskContinue and XOnlineTaskClose only see tasks that started.
   - The sign-in check also guards XOnlineMessageEnumerate, XOnlineMessageDelete,
     the message details and attachment results, XOnlineMutelistAdd and
     XOnlineMutelistRemove, XOnlineNotificationSetState,
     XOnlineGetNotificationEx (FALSE if reached), XOnlineGetNatType (0),
     XOnlineArbitrationCreateRoundID (online_round_create_id 0x73ae0), and the
     result calls of presence, clans, statistics, storage and matchmaking,
     which take a task that started. See XOnlineMessageCreate below for
     when the game calls XOnlineMessageDestroy.
     XOnlineFriendsJoinGame needs a friend from the signed-in friends list
     (online_friend_join_game 0x2395dc), and its result is not read.
   - Reached offline, without sign-in:
     XOnlineGetUsers (online_get_users 0x6c800, from the gamertag select
     screens): S_OK with a count of 0, or a failure, which the game also
     takes as 0. Its callers' arrays hold 16 users; never write more.
     XOnlineGetLogonUsers: NULL (online_get_logon_users 0x6ced0 then
     leaves the four users cleared).
     XOnlineFriendsGetAcceptedGameInvite: a failure (no invitation).
     See XOnlineStorageCreateServerPath below for storage requests.
     XOnlineFriendsGetTitleName: a failure; online_get_title_name 0x6b590
     then shows "?".
     XOnlineSaveLogonState: a failure; xbox_launch_content_downloader 0x22387b then tries
     to start the downloader without a saved sign-in.
     XOnlineTitleIdIsSameTitle: FALSE for every title id. Callers check
     titles from friends, clan members, presence records and messages
     (online_friend_state_get_flags 0x8cf00, online_presence_get_flags
     0x8c280, online_title_is_this_title 0x8c540).
     The selected-player menu also checks zero when neither list has the player.
     XOnlineTitleIdIsSamePublisher also returns FALSE, but its only caller,
     online_friend_get_presence_status 0x8d230, requires a connection.
     XOnlineTitleUpdate: a failure, and nothing else happens. On the console
     it restarts into the updater and comes back only after an error;
     dialog_callback_update_title 0x236926 then goes to the main menu. */
#ifdef __cplusplus
extern "C" {
#endif

/* start-up and sign-in */
HRESULT __stdcall XOnlineStartup(const XONLINE_STARTUP_PARAMS *parameters);
HRESULT __stdcall XOnlineCleanup(void);
HRESULT __stdcall XOnlineLogon(const XONLINE_USER *users, const DWORD *services, DWORD service_count,
	HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineLogonTaskGetResults(XONLINETASK_HANDLE task);
XONLINE_USER *__stdcall XOnlineGetLogonUsers(void);                 /* NULL before sign-in */
HRESULT __stdcall XOnlineGetUsers(XONLINE_USER *users, DWORD *count);
HRESULT __stdcall XOnlineChangeLogonUsers(const XONLINE_USER *users, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineChangeLogonUsersTaskGetResults(XONLINETASK_HANDLE task, HRESULT *results);
HRESULT __stdcall XOnlineSaveLogonState(XONLINE_LOGON_STATE *state);
HRESULT __stdcall XOnlineGetServiceInfo(DWORD service, XONLINE_SERVICE_INFO *info);
DWORD __stdcall XOnlineGetNatType(void);                            /* 0 for unknown, otherwise XONLINE_NAT_... */
BOOL __stdcall XOnlineTitleIdIsSameTitle(DWORD title_id);
BOOL __stdcall XOnlineTitleIdIsSamePublisher(DWORD title_id);
HRESULT __stdcall XOnlineTitleUpdate(DWORD context);

/* tasks */
HRESULT __stdcall XOnlineTaskContinue(XONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineTaskClose(XONLINETASK_HANDLE task);

/* friends and invitations */
HRESULT __stdcall XOnlineFriendsStartup(HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineFriendsEnumerate(DWORD user, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineFriendsEnumerateFinish(XONLINETASK_HANDLE task);
DWORD __stdcall XOnlineFriendsGetLatest(DWORD user, DWORD maximum, XONLINE_FRIEND *friends);  /* a count */
HRESULT __stdcall XOnlineFriendsRemove(DWORD user, const XONLINE_FRIEND *friend_);
HRESULT __stdcall XOnlineFriendsAnswerRequest(DWORD user, const XONLINE_FRIEND *friend_, XONLINE_REQUEST_ANSWER_TYPE answer);
HRESULT __stdcall XOnlineFriendsRevokeGameInvite(DWORD user, XNKID session, DWORD count, const XONLINE_FRIEND *friends);
HRESULT __stdcall XOnlineFriendsAnswerGameInvite(DWORD user, const XONLINE_FRIEND *friend_,
	XONLINE_GAMEINVITE_ANSWER_TYPE answer);
HRESULT __stdcall XOnlineFriendsJoinGame(DWORD user, const XONLINE_FRIEND *friend_);
HRESULT __stdcall XOnlineFriendsGetTitleName(DWORD title_id, DWORD language, DWORD length, WCHAR *name);
HRESULT __stdcall XOnlineFriendsRequestEx(DWORD user, XUID xuid, XONLINE_MSG_HANDLE message, HANDLE event,
	PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineFriendsRequestByNameEx(DWORD user, const char *gamertag, XONLINE_MSG_HANDLE message,
	HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineFriendsGetAcceptedGameInvite(XONLINE_ACCEPTED_GAMEINVITE *invite);
HRESULT __stdcall XOnlineGameInviteAnswer(DWORD user, const XONLINE_GAMEINVITE_ANSWER_INFO *info,
	XONLINE_PEER_ANSWER_TYPE answer, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineGameInviteSend(DWORD user, WORD count, const XUID *recipients, XNKID session,
	DWORD zero, XONLINE_MSG_HANDLE message, HANDLE event, PXONLINETASK_HANDLE task);

/* mute lists */
HRESULT __stdcall XOnlineMutelistStartup(HANDLE event, PXONLINETASK_HANDLE task);
/* Asks for the user's mute list: a task, and up to maximum users with their
   count. The stand-in fails and gives no task and a count of 0. */
HRESULT __stdcall XOnlineMutelistGet(DWORD user, DWORD maximum, HANDLE event, PXONLINETASK_HANDLE task,
	XONLINE_MUTELISTUSER *users, DWORD *count);
HRESULT __stdcall XOnlineMutelistAdd(DWORD user, XUID xuid);
HRESULT __stdcall XOnlineMutelistRemove(DWORD user, XUID xuid);

/* presence and notifications */
HRESULT __stdcall XOnlinePresenceInit(DWORD user, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlinePresenceAdd(XONLINETASK_HANDLE task, DWORD group, DWORD count, const XUID *users);
HRESULT __stdcall XOnlinePresenceSubmit(XONLINETASK_HANDLE task);
HRESULT __stdcall XOnlinePresenceGetLatest(XONLINETASK_HANDLE task, DWORD group, DWORD count, XONLINE_PRESENCE *presences);
HRESULT __stdcall XOnlinePresenceClear(XONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineNotificationSetState(DWORD user, DWORD flags, XNKID session, DWORD size, const BYTE *data);
/* nonzero when one was waiting */
BOOL __stdcall XOnlineGetNotificationEx(DWORD user, XONLINE_NOTIFICATION_EX_INFO *info, DWORD *state_flags);

/* messages */
HRESULT __stdcall XOnlineMessageEnumerate(DWORD user, XONLINE_MSG_SUMMARY *summaries, DWORD *count);
HRESULT __stdcall XOnlineMessageDelete(DWORD user, DWORD message_id, BOOL block_sender);
HRESULT __stdcall XOnlineMessageDetails(DWORD user, DWORD message_id, DWORD flags, DWORD zero, HANDLE event,
	PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineMessageDetailsGetResultsProperty(XONLINETASK_HANDLE task, WORD property, DWORD size,
	void *buffer, DWORD *required_size, const void *null);
HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemory(XONLINETASK_HANDLE details, WORD property,
	BYTE *buffer, DWORD size, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineMessageDownloadAttachmentToMemoryGetResults(XONLINETASK_HANDLE task, BYTE **data,
	DWORD *received_size, DWORD *total_size);
/* XOnlineMessageCreate returns a failure. The game calls
   XOnlineMessageDestroy only for a message it creates successfully,
   so online_message_block_reset (0x8eee0) has nothing to destroy. */
HRESULT __stdcall XOnlineMessageCreate(BYTE type, WORD property_count, DWORD zero, ULONGLONG context,
	DWORD flags, WORD expire_minutes, XONLINE_MSG_HANDLE *message);
HRESULT __stdcall XOnlineMessageSetProperty(XONLINE_MSG_HANDLE message, WORD tag, DWORD size, const void *value, DWORD zero);
HRESULT __stdcall XOnlineMessageSend(DWORD user, XONLINE_MSG_HANDLE message, DWORD count,
	const XUID *recipients, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineMessageDestroy(XONLINE_MSG_HANDLE message);

/* clans */
HRESULT __stdcall XOnlineTeamCreate(DWORD user, const XONLINE_TEAM_PROPERTIES *properties,
	const XONLINE_TEAM_MEMBER_PROPERTIES *creator, DWORD maximum_members, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineTeamDelete(DWORD user, XUID team, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineTeamEnumerateByUserXUID(DWORD user, XUID xuid, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineTeamEnumerateGetResults(XONLINETASK_HANDLE task, DWORD *count, XUID *teams);
HRESULT __stdcall XOnlineTeamGetDetails(XONLINETASK_HANDLE task, XUID team, XONLINE_TEAM *details);
HRESULT __stdcall XOnlineTeamMembersEnumerate(DWORD user, XUID team, DWORD flags, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineTeamMembersEnumerateGetResults(XONLINETASK_HANDLE task, DWORD *count, XUID *members);
HRESULT __stdcall XOnlineTeamMemberGetDetails(XONLINETASK_HANDLE task, XUID member, XONLINE_TEAM_MEMBER *details);
HRESULT __stdcall XOnlineTeamMemberSetProperties(DWORD user, XUID team, XUID member,
	const XONLINE_TEAM_MEMBER_PROPERTIES *properties, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineTeamMemberRemove(DWORD user, XUID team, XUID member, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineTeamMemberRecruit(DWORD user, XUID team, XUID member,
	const XONLINE_TEAM_MEMBER_PROPERTIES *properties, XONLINE_MSG_HANDLE message, HANDLE event,
	PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineTeamMemberRecruitByName(DWORD user, XUID team, const char *gamertag,
	const XONLINE_TEAM_MEMBER_PROPERTIES *properties, XONLINE_MSG_HANDLE message, HANDLE event,
	PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineTeamMemberAnswerRecruit(DWORD user, XUID team, XONLINE_PEER_ANSWER_TYPE answer,
	HANDLE event, PXONLINETASK_HANDLE task);

/* matchmaking */
/* the bytes that so many search results take. The port answers 0: only
   XOnlineMatchSearch uses the size, and it fails. */
DWORD __stdcall XOnlineMatchSearchResultsLen(DWORD maximum_results, DWORD attribute_count,
	const XONLINE_ATTRIBUTE_SPEC *specs);
HRESULT __stdcall XOnlineMatchSearch(DWORD procedure, DWORD maximum_results, DWORD attribute_count,
	const PXONLINE_ATTRIBUTE attributes, DWORD results_size, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineMatchSearchGetResults(XONLINETASK_HANDLE task, PXONLINE_MATCH_SEARCHRESULT **results, DWORD *count);
HRESULT __stdcall XOnlineMatchSearchParse(PXONLINE_MATCH_SEARCHRESULT result, DWORD attribute_count,
	const XONLINE_ATTRIBUTE_SPEC *specs, void *values);
HRESULT __stdcall XOnlineMatchSessionCreate(DWORD public_filled, DWORD public_open, DWORD private_filled,
	DWORD private_open, DWORD attribute_count, const PXONLINE_ATTRIBUTE attributes, HANDLE event,
	PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineMatchSessionUpdate(XNKID session, DWORD public_filled, DWORD public_open,
	DWORD private_filled, DWORD private_open, DWORD attribute_count, const PXONLINE_ATTRIBUTE attributes,
	HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineMatchSessionGetInfo(XONLINETASK_HANDLE task, XNKID *session, XNKEY *key);
HRESULT __stdcall XOnlineMatchSessionDelete(XNKID session, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineMatchSessionFindFromID(XNKID session, HANDLE event, PXONLINETASK_HANDLE task);

/* statistics and arbitration */
HRESULT __stdcall XOnlineStatRead(DWORD count, XONLINE_STAT_SPEC *specs, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineStatReadGetResult(XONLINETASK_HANDLE task, DWORD count, XONLINE_STAT_SPEC *specs,
	DWORD extra_size, BYTE *extra);
HRESULT __stdcall XOnlineStatWrite(DWORD count, const XONLINE_STAT_SPEC *specs, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineStatWriteGetResult(XONLINETASK_HANDLE task, HANDLE *result,
	PXONLINE_STAT_ATTACHMENT_REFERENCE *references, DWORD *count);
HRESULT __stdcall XOnlineArbitrationCreateRoundID(ULONGLONG *round);
HRESULT __stdcall XOnlineArbitrationRegister(const XONLINE_ARB_ID *id, DWORD seconds, DWORD flags, HANDLE event,
	PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineArbitrationExtendRound(const XONLINE_ARB_ID *id, DWORD seconds, HANDLE event,
	PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineArbitrationReport(const XONLINE_ARB_ID *id, DWORD count,
	const XONLINE_STAT_PROC *procedures, const void *null, DWORD flags, HANDLE event, PXONLINETASK_HANDLE task);

/* storage */
/* XOnlineStorageCreateServerPath returns a negative HRESULT.
   This makes online_storage_build_server_path (0xb4120) return false.
   The upload and download helpers ask for the path before checking
   sign-in, so they return error 1 without starting a transfer task. */
HRESULT __stdcall XOnlineStorageCreateServerPath(DWORD facility, ULONGLONG user, ULONGLONG team,
	const WCHAR *name, WCHAR *path, DWORD *path_size);
HRESULT __stdcall XOnlineStorageDownload(DWORD facility, DWORD user, const WCHAR *path, const char *directory,
	DWORD zero4, DWORD zero5, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineStorageDownloadToMemory(DWORD facility, DWORD user, const WCHAR *path, BYTE *buffer,
	DWORD size, DWORD zero5, DWORD zero6, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineStorageDownloadToMemoryGetResults(XONLINETASK_HANDLE task, BYTE **data,
	DWORD *received_size, DWORD *total_size, ULONGLONG *owner, FILETIME *created);
HRESULT __stdcall XOnlineStorageUploadByServerPath(DWORD facility, DWORD user, const WCHAR *path,
	FILETIME expiration, const char *directory, DWORD zero5, DWORD zero6, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineStorageUploadFromMemory(DWORD facility, DWORD user, const WCHAR *path,
	FILETIME expiration, const BYTE *buffer, DWORD size, DWORD zero6, DWORD zero7, PXONLINETASK_HANDLE task);
/* Gives how much of a storage transfer is done, in hundredths. The stand-in
   gives 0 and returns a failure. */
HRESULT __stdcall XOnlineStorageGetProgress(XONLINETASK_HANDLE task, DWORD *hundredths, const void *null2,
	const void *null3);

/* feedback and downloadable content */
HRESULT __stdcall XOnlineFeedbackSend(DWORD user, XUID target, XONLINE_FEEDBACK_TYPE type,
	const XONLINE_FEEDBACK_PARAMS *parameters, HANDLE event, PXONLINETASK_HANDLE task);
HRESULT __stdcall XOnlineOfferingIsNewContentAvailable(DWORD categories, HANDLE event, PXONLINETASK_HANDLE task);

/* XOnlineQuerySearch and XOnlineQuerySearchGetResults are left out on
   purpose: online_result_cache.cpp declares them itself. */

#ifdef __cplusplus
}
#endif

#endif
