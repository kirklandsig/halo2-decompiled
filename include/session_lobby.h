/* The lobby shows who is in the party, which games they can join and what holds up the countdown.
   The leader chooses the map and rules or a playlist for matchmaking. */

#ifndef SESSION_LOBBY_H
#define SESSION_LOBBY_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

/* The network and game the lobby shows. NONE means the game is still unknown. */
enum e_lobby_mode
{
	_lobby_mode_local_campaign = 0,
	_lobby_mode_local_custom_game,
	_lobby_mode_system_link_campaign,
	_lobby_mode_system_link_custom_game,
	_lobby_mode_online_campaign,
	_lobby_mode_online_custom_game,
	_lobby_mode_matchmaking
};

/* Who may join the party (session_lobby_get_privacy). */
enum e_lobby_privacy
{
	_lobby_privacy_open = 0,
	_lobby_privacy_invite_only,
	_lobby_privacy_closed,
	k_lobby_privacy_count
};

/* The menus for each session state. The focused screen uses the same codes. */
enum e_session_menu_state
{
	_session_menu_none = 0,
	_session_menu_browser,
	_session_menu_matchmaking,
	_session_menu_lobby,
	_session_menu_playing,
	_session_menu_unused_5,        /* handled by the menus but never selected */
	_session_menu_results,
	_session_menu_joining
};

/* The menus have texts for these codes even though the lobby never selects them. */
enum
{
	_lobby_status_unused_2 = 2,
	_lobby_status_unused_3 = 3,
	_hopper_refusal_unused_3 = 3,
	_hopper_refusal_unused_4 = 4,
	_hopper_refusal_unused_5 = 5,

	// Playlist refusals have lobby status numbers ten above their eligibility codes.
	k_lobby_status_hopper_refusal = 10,
	_lobby_status_unused_13 = k_lobby_status_hopper_refusal + _hopper_refusal_unused_3,
	_lobby_status_unused_14 = k_lobby_status_hopper_refusal + _hopper_refusal_unused_4,
	_lobby_status_unused_15 = k_lobby_status_hopper_refusal + _hopper_refusal_unused_5
};

/* Playlist refusals have the same order as e_hopper_eligibility, with 10 added to each code.
   The lobby skips status codes 2, 3 and 13 through 15. */
enum e_lobby_status
{
	_lobby_status_no_party = 0,
	_lobby_status_not_in_lobby,
	_lobby_status_loading_map = 4,
	_lobby_status_map_failed_elsewhere,
	_lobby_status_map_failed_here,
	_lobby_status_wrong_players_or_teams,
	_lobby_status_waiting_for_leader,
	_lobby_status_ready,
	_lobby_status_counting_down,

	_lobby_status_playlist_without_party,
	_lobby_status_playlist_unknown,
	_lobby_status_playlist_too_few_players = 16,
	_lobby_status_playlist_too_many_players,
	_lobby_status_playlist_player_without_clan,
	_lobby_status_playlist_different_clans,
	_lobby_status_playlist_too_little_bandwidth, /* the chosen host cannot take a full clan match */
	_lobby_status_playlist_maps_missing,
	_lobby_status_playlist_has_guests,
	_lobby_status_playlist_player_without_account,
	_lobby_status_playlist_checking_maps,
	_lobby_status_playlist_level_too_low
};

/* The matchmaking screen shows a search step while the search runs and its outcome when it ends. */
enum e_matchmaking_stage
{
	_matchmaking_stage_none = 0,
	_matchmaking_stage_mode_1,       /* matchmaking inactive */
	_matchmaking_stage_mode_4,       /* matchmaking stopped */
	_matchmaking_stage_searching,
	_matchmaking_stage_gathering,
	_matchmaking_stage_joining,
	_matchmaking_stage_match_ready,  /* registering players */
	_matchmaking_stage_starting,
	_matchmaking_stage_match_found
};

/* Game choices passed to session_lobby_initialize_game. */
enum e_lobby_game
{
	_lobby_game_campaign = 0,
	_lobby_game_custom = 2,
	_lobby_game_matchmaking = 3
};

/* The join screen groups failures that show the same message. */
enum e_session_join_result
{
	_session_join_pending = 0,
	_session_join_pending_1, /* never returned */
	_session_join_cancelled,
	_session_join_succeeded,
	_session_join_host_not_found,
	_session_join_host_unreachable,
	_session_join_bad_reply, /* the host's description could not be read */
	_session_join_game_full, /* too few open slots for the players on this machine */
	_session_join_not_allowed, /* the session's privacy setting bars entry */
	_session_join_other_version, /* the host runs another protocol or an incompatible build */
	_session_join_host_busy, /* it joins another session, or is in matchmaking or a match */
	_session_join_failed
};

/* A delay restarts the timer. The leader can skip ahead only as far as the last three seconds. */
enum
{
	k_countdown_restart_seconds = 10,
	k_countdown_least_seconds = 3
};

struct s_game_variant;

/* Returns the active session's selected map. Multiplayer has campaign ID NONE. On failure both IDs stay untouched. */
bool __fastcall session_lobby_get_map(long *campaign_id, long *map_id);

/* Returns an e_lobby_mode or NONE. Outside matchmaking, a campaign map takes precedence over a game variant. */
long __fastcall session_lobby_get_mode(void);

bool __fastcall session_lobby_is_custom_game(void);
bool __fastcall session_lobby_is_matchmaking(void);
bool __fastcall session_lobby_is_campaign(void);

/* Only local games count as offline. System Link games pass neither the offline nor the online test. */
bool __fastcall session_lobby_is_offline(void);
bool __fastcall session_lobby_is_online(void);

/* Returns the party leader's editing flag, or zero without a live party. */
byte __fastcall session_leader_is_in_settings(void);

/* The party and match counts are zero until their respective sessions are established. */
long __fastcall session_party_player_count(void);
long __fastcall session_match_player_count(void);

/* Each machine counts as one member even when several local players share it. */
long __fastcall session_party_machine_count(void);

/* Counts unused slots out of all 16, even with a lower player limit. Without a roster all 16 count as free. */
long __fastcall session_party_free_slots(void);

/* An open slot is usable only if the session's privacy, player limit and game mode allow a new player. */
bool __fastcall session_party_can_add_player(void);

/* Returns an e_lobby_privacy. Unknown settings appear closed. Without a live party the lobby appears open. */
long __fastcall session_lobby_get_privacy(void);

/* Requires networking. Blocks joining while a game starts, during another join and from the start of
   matchmaking through play. Players can join again from the results screen. */
bool __fastcall session_lobby_can_join_friend(void);

/* Returns the e_session_menu_state for the session manager, or _session_menu_none with networking off. */
long __fastcall session_lobby_get_menu_state(void);

/* Tells whether the countdown waits for a machine that does not have the map ready yet. The host then adds a
   second whenever the timer reaches zero. */
bool __fastcall session_countdown_is_waiting(void);

/* The session can use Xbox Live before the party selects a game and gets a lobby mode. */
bool __fastcall session_network_is_xbox_live(void);

/* Counts the players of the party on this machine. */
long __fastcall session_party_local_player_count(void);

/* Party and match lookups use the low 16 bits of the player index to select a slot in the occupancy mask. */
bool __fastcall session_party_has_player(long player_index);
bool __fastcall session_match_has_player(long player_index);

/* The search covers the four player slots on this machine and returns NONE for an unassigned controller. */
long __fastcall session_party_find_controller_player(long controller);

/* The party and match lists read the assigned properties. An empty slot returns a null pointer. */
byte *__fastcall session_party_get_player_properties(long player_index);
byte *__fastcall session_match_get_player_properties(long player_index);

/* True if the occupied slot belongs to this machine. */
bool __fastcall session_party_player_is_local(long player_index);

/* Leadership belongs to a machine, so all players on that machine pass this test. */
bool __fastcall session_leader_has_player(long player_index);

/* This returns the first player index on the leader's machine, or NONE if it has no players. */
short __fastcall session_party_get_leader(void);

/* Restricted playlists require solo play, set a separate party size limit or cap a party at one team. */
bool __fastcall session_hopper_has_party_limits(void);

/* Tells whether each party of the playlist forms a team of its own. */
bool __fastcall session_hopper_is_team_limited(void);

bool __fastcall session_hopper_has_teams(void);

/* Only the leader can remove players. Joining, matchmaking and starting a game block removals.
   During a match the playlist must also allow unrestricted parties. */
bool __fastcall session_party_can_boot_player(void);

/* Removing a remote player removes everyone on that machine from the party. */
bool __fastcall session_party_boot_player(long player_index);

/* The leader can pass control to another machine. NONE selects the first remote player. */
bool __fastcall session_party_transfer_leadership(long player_index);

/* The browser has room for 32 sessions, found online or on the system link. */
void __fastcall session_search_menu_open(bool is_online);

/* The shared search ends when its last user closes it. */
void __fastcall session_search_menu_close(void);

/* Stopping the search frees the results but keeps the browser registered for a restart. */
void __fastcall session_search_menu_set_running(bool start);

/* Pass NONE to begin at slot zero. Each call skips empty slots and returns NONE at the end. */
long __fastcall session_search_menu_next(long start);

/* True for a used, listed slot in an open search, even before the host replies. */
bool __fastcall session_search_menu_has_result(long index);

/* Returns the browser's s_session_description, or a null pointer for a missing result or invalid player count
   (outside 0 to 16). */
byte *__fastcall session_search_menu_get_description(long index);

/* Requires networking and a session name (up to 31 characters). A null machine name means an empty name.
   Otherwise the machine name holds up to 15 characters. */
bool __fastcall session_lobby_set_names(const word *machine_name, const word *session_name);

/* All local session users join the selected squad together. The status screen tracks the attempt. */
void __fastcall session_search_menu_join(long index);

/* Joins a friend with all local users. An invitation allows a private session. Without a signed-in player,
   only the requesting controller sees the failure dialog. */
void __fastcall session_lobby_join_target(const void *friend_record, long controller, bool is_invited);

/* Returns the e_matchmaking_stage for the matchmaking screen. */
long __fastcall session_matchmaking_get_stage(void);

/* Returns counts only while a match gathers or registers players. Each argument is the address of a long
   or zero. Without a playlist, requesting the maximum also writes the minimum, so supply both addresses. */
bool __fastcall session_matchmaking_get_counts(
	long player_count_out, long maximum_players_out, long minimum_players_out);

/* The task screen covers the return to the main menu. Both sessions close immediately if the party has no
   other machines. Otherwise the session manager handles the departure. */
void __fastcall session_lobby_begin_leave(long controller);

/* True if the selected playlist can take the entire party. */
bool __fastcall session_lobby_can_enter_hopper(long hopper_index);

/* The joining screen changes its message with the connection stage. Its progress bar stays empty. */
void __stdcall session_join_get_progress(long *string_handle, real *progress);

/* Saves the playlist if the session accepts it. NONE clears the session's choice but keeps the saved playlist. */
void __fastcall session_lobby_set_hopper(long hopper_index);

/* Uses the upload rate in one s_qos_result to update the bandwidth estimate, then saves the result and NAT type. */
void __fastcall session_record_connection_probe(const byte *probe, long nat_type);

/* Brings the menus in line with the session. If it ended, the previous focus and lobby mode determine
   where to return and which disconnect dialog to show. */
void __fastcall session_lobby_update_screen(void);

/* The lobby leader can clear the rules with a null pointer or choose a variant. Only active variants need
   validation. On success a non-null choice clears the difficulty and saves the variant name. */
bool __stdcall session_lobby_set_variant(s_game_variant *variant);

/* Choosing a campaign difficulty clears the variant. Passing NONE leaves the variant in place. */
bool __fastcall session_lobby_set_difficulty(short difficulty);

/* Restores the last map and variant independently. The fallbacks are the first multiplayer map and
   the default Slayer variant. */
void __fastcall session_lobby_restore_custom_game(void);

/* The lobby clears local campaign choices and requests a playlist reset. Only the leader clears the
   session's variant. */
void __fastcall session_lobby_reset_settings(void);

/* Returns an e_session_join_result. A missing probe or reply counts as an unreachable host. */
long __fastcall session_join_get_result(void);

/* Returns the string ID for an e_lobby_status, or zero if the status has no fixed message. */
long __fastcall session_lobby_status_string(long status);

/* Returns an e_lobby_status. Matchmaking checks playlist eligibility. Other games check the map and roster.
   Optional progress starts at zero. It reports the slowest copy from 0 to 1, or 1 when all maps are ready. */
long __fastcall session_lobby_get_status(real *progress);

/* The leader can start the timer when ready. A press above the minimum requests one second less. Both
   times are in seconds. Returns true when a local user has made the request. */
bool __fastcall session_lobby_advance_countdown(long controller, long countdown, long minimum);

/* Requires a local user and an active timer. The leader requests a stop. Other players can ask to reset
   the time to the given number of seconds while the lobby shows the countdown. */
bool __fastcall session_lobby_interrupt_countdown(long controller, long seconds);

/* The clock reads zero both when the countdown ends and when it is inactive. */
long __fastcall session_lobby_countdown_seconds(void);

/* True during the lobby countdown or while a party game starts or runs. Match start and play do not count. */
bool __fastcall session_lobby_is_starting(void);

/* Other players see a different waiting message while the leader edits the game settings. */
bool __fastcall session_leader_set_editing(byte leader_edits);

/* The party leader chooses an e_lobby_privacy. Any value except open or invite-only closes the party. */
bool __fastcall session_lobby_set_privacy(long privacy);

/* Only the leader of a party in a game may request an early end. */
bool __fastcall session_party_request_game_end(void);

/* Changing the map stops the countdown. The lobby saves the map ID only if the session accepts its path. */
bool __fastcall session_lobby_set_map(long campaign_id, long map_id);

/* The guest number distinguishes players who share the same account. */
bool __fastcall session_party_has_xuid(XUID const *xuid);

/* Returns the player slot or NONE. Searches the match from its start through its results, otherwise the party. */
long __fastcall session_active_find_xuid(XUID const *xuid);

/* Returns the party slot matching both account and guest number, or NONE. */
long __fastcall session_party_find_xuid(XUID const *xuid);

/* Requests cancellation of a pending join if this machine leads the party or has none, then clears
   the saved roster and presence. */
void __fastcall session_lobby_reset_tracking(void);

/* The recent players list follows session membership. The activity shown to friends follows the scenario. */
void __fastcall session_lobby_update_presence(void);

/* Only the party leader can send the party back to the pregame lobby. */
void __fastcall session_party_return_to_lobby(void);

/* The first available player name becomes both machine and session name. For campaign the leader chooses
   a level and Normal difficulty. A custom game restores its map and rules. Other modes only set names. */
void __fastcall session_lobby_initialize_game(long mode);

#endif
