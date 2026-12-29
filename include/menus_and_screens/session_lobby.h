/* The lobby shows who is in the party, which games they can join and what holds up the countdown.
   The leader chooses the map and rules or a playlist for matchmaking, which the code calls a hopper.
   The lobby also searches for sessions and joins them, moves between the menus as the session changes and
   tells friends what the players do. Start with session_lobby_update_screen, which chooses the screen,
   and session_lobby_get_status, which gives the status code the screen uses to choose its message. */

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

/* The menus have text for the unused status codes even though the lobby never selects them.
   The playlist refusal codes below account for the gap from status 13 through 15. */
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

/* Whether the party can start, or what it waits for (session_lobby_get_status). Playlist refusals have the same
   order as e_hopper_eligibility, with 10 added to each code. The lobby skips status codes 2, 3 and 13 through 15. */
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
	_lobby_status_playlist_access_level_too_low
};

/* The matchmaking screen uses these stages for the search steps, success and cancellation.
   Failures give _matchmaking_stage_none. The lobby reports them separately. */
enum e_matchmaking_stage
{
	_matchmaking_stage_none = 0,
	_matchmaking_stage_inactive,     /* no matchmaking */
	_matchmaking_stage_stopped,      /* the party stops matchmaking before its machines report registration */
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

/* How far the attempt to join a session is or how it ended (session_join_get_result), for the join screen.
   Failures that show the same message share a value. */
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

/* The leader starts the countdown at ten seconds, or at three after choosing the last playlist again.
   Players can request a reset to ten seconds or a cut to as little as three. The host can decline.
   At zero the host adds a second while a machine needs the party's map.
   In matchmaking the timer stops at zero and only online parties get a playlist check. */
enum
{
	k_countdown_restart_seconds = 10,
	k_countdown_least_seconds = 3
};

/* The lobby uses this message for the loading map status. When a machine holds up the countdown,
   multiplayer uses the same message and campaign uses a separate one. */
enum { _text_lobby_loading_map = 0x0a000208 };

struct s_game_variant;

/* Returns true if it writes the active session's selected campaign and map IDs.
   Multiplayer has campaign ID NONE. On failure both IDs stay untouched. */
bool __fastcall session_lobby_get_map(long *campaign_id, long *map_id);

/* Returns an e_lobby_mode or NONE. Outside matchmaking, a campaign map takes precedence over a game variant. */
long __fastcall session_lobby_get_mode(void);

/* These three tell which kind of game the lobby is set to, whatever the network. */
bool __fastcall session_lobby_is_custom_game(void);
bool __fastcall session_lobby_is_matchmaking(void);
bool __fastcall session_lobby_is_campaign(void);

/* The offline test returns true for local games. The online test returns true for Xbox Live campaign,
   custom games and matchmaking. System Link games pass neither test. */
bool __fastcall session_lobby_is_offline(void);
bool __fastcall session_lobby_is_online(void);

/* Returns the party leader's editing flag, or zero without a live party. */
byte __fastcall session_leader_is_in_settings(void);

/* Count the players in the party or the match. Each count is zero until its session is established. */
long __fastcall session_party_player_count(void);
long __fastcall session_match_player_count(void);

/* Counts the machines in the party. Several local players on one machine count once. */
long __fastcall session_party_machine_count(void);

/* Counts unused slots out of all 16, even with a lower player limit. Without a roster all 16 count as free. */
long __fastcall session_party_free_slots(void);

/* Returns true if a live public party has room for another player. A selected campaign
   difficulty blocks additions, as does matchmaking from the search through the results screen. */
bool __fastcall session_party_can_add_player(void);

/* Returns an e_lobby_privacy. Unknown settings appear closed. Without a live party the lobby appears open. */
long __fastcall session_lobby_get_privacy(void);

/* Returns true if networking is running and the session state lets the menu offer a join with a friend.
   The menu blocks the offer while a game starts, during another join and from the start of matchmaking
   through play. It allows the offer again on the results screen. The session manager also checks party
   leadership and rejects a join during a party game even though this test passes. */
bool __fastcall session_lobby_can_join_friend(void);

/* Returns the e_session_menu_state for the session manager, or _session_menu_none with networking off. */
long __fastcall session_lobby_get_menu_state(void);

/* Returns true if the countdown waits for every machine to report the map ready or already in play.
   The host then adds a second whenever the timer reaches zero. */
bool __fastcall session_countdown_is_waiting(void);

/* True if the party's session uses Xbox Live, even before the party selects a game and gets a lobby mode. */
bool __fastcall session_network_is_xbox_live(void);

/* Counts the players of the party on this machine. */
long __fastcall session_party_local_player_count(void);

/* Tell whether the party or the match has a player in this slot. Only the low 16 bits of the index count. */
bool __fastcall session_party_has_player(long player_index);
bool __fastcall session_match_has_player(long player_index);

/* Returns the party's player index for a controller of this machine, or NONE if the controller has no player. */
long __fastcall session_party_find_controller_player(long controller);

/* Return the s_player_properties that the host assigned to a player, or a null pointer for an empty slot.
   The low 16 bits of player_index must select a slot from 0 through 15. Neither getter checks the range. */
byte *__fastcall session_party_get_player_properties(long player_index);
byte *__fastcall session_match_get_player_properties(long player_index);

/* Returns true if the occupied slot belongs to this machine.
   The low 16 bits of player_index must select a slot from 0 through 15. The test does not check the range. */
bool __fastcall session_party_player_is_local(long player_index);

/* Returns true if the player is on the party leader's machine. Leadership belongs to a machine, so all players
   on it pass this test. The low 16 bits of player_index must select a slot from 0 through 15.
   The test does not check the range. */
bool __fastcall session_leader_has_player(long player_index);

/* Returns the first player index on the party leader's machine, or NONE if it has no players. */
short __fastcall session_party_get_leader(void);

/* Tells whether the party's playlist restricts the size of a party. It can require solo play, set a separate
   limit or cap a party at one team. */
bool __fastcall session_hopper_has_party_limits(void);

/* Tells whether each party of the playlist forms a team of its own. */
bool __fastcall session_hopper_party_forms_team(void);

/* Tells whether the party's playlist has games with teams. */
bool __fastcall session_hopper_has_teams(void);

/* Tells whether this machine can remove players from the party. Only the leader can. Joining, matchmaking and
   starting a game block removals. During a match the playlist must also have no party limits. */
bool __fastcall session_party_can_boot_player(void);

/* Returns true if the leader requests removal of a remote player and everyone else on that machine.
   Supply a slot index from 0 through 15. The removal request uses the full index even though
   the preliminary tests use only its low 16 bits.
   The request can succeed even if the machine stays in the party. */
bool __fastcall session_party_boot_player(long player_index);

/* Passes party leadership to a remote player's machine. Returns true if this machine is the leader and makes
   the change or the request. Without a channel to a remote host, the request goes unsent even on success.
   Supply a slot from 0 through 15 or NONE for the first remote player.
   The preliminary tests use the low 16 bits of the index, but the transfer uses the full index. */
bool __fastcall session_party_transfer_leadership(long player_index);

/* Tries to open the shared search for the session browser, the menu that lists games to join.
   It requests 32 search slots. The first caller sets the capacity and chooses Xbox Live or System Link,
   the local network. */
void __fastcall session_search_menu_open(bool is_online);

/* Closes the browser's search. The shared search ends when its last user closes it. */
void __fastcall session_search_menu_close(void);

/* Starts or stops the browser's open search. Stopping frees everyone's results
   but keeps all callers registered. */
void __fastcall session_search_menu_set_running(bool start);

/* Returns the next used, listed result slot after start, or NONE at the end.
   NONE as start begins at slot zero. */
long __fastcall session_search_menu_next(long start);

/* True for a used, listed slot in an open search, even before the host replies. */
bool __fastcall session_search_menu_has_result(long index);

/* Returns the browser's s_session_description, or null for a missing result or player count
   outside 0 to 16. Online descriptions can be empty until the host replies.
   Stopping the search frees the record. */
byte *__fastcall session_search_menu_get_description(long index);

/* Returns true if networking is running and it sets the names that this machine and its session show to others.
   The session name is required and holds up to 31 characters. A null machine name means an empty name.
   Otherwise it holds up to 15 characters. */
bool __fastcall session_lobby_set_names(const word *machine_name, const word *session_name);

/* Starts an attempt to join a session from the search results with all local session users. The attempt reads
   the description unchecked, so session_search_menu_get_description must return a pointer for index.
   The status screen tracks the attempt. An active online round, a match registered with the online service,
   is marked to end early without statistics. */
void __fastcall session_search_menu_join(long index);

/* Tries to join a friend with all local session users. The XONLINE_FRIEND at friend_record supplies the session ID.
   Invitations allow private slots. Even a failed attempt marks an active online round to end early without statistics.
   With nobody signed in, only the requesting controller can answer the shared failure dialog. */
void __fastcall session_lobby_join_target(const void *friend_record, long controller, bool is_invited);

/* Returns the e_matchmaking_stage for the matchmaking screen. */
long __fastcall session_matchmaking_get_stage(void);

/* Gives the match's player count and its limits while matchmaking gathers or registers players.
   Returns true if the live match reports them.
   Pass the address of a long or zero for each output. Without a playlist, requesting the maximum
   writes the session limit to both addresses, so supply both. A minimum alone stays unchanged. */
bool __fastcall session_matchmaking_get_counts(
	long player_count_out, long maximum_players_out, long minimum_players_out);

/* Starts leaving the party and match and shows a task screen until the session menu state is _session_menu_none.
   Both sessions close immediately if the party roster is missing or lists at most one machine. */
void __fastcall session_lobby_begin_leave(long controller);

/* True if the selected playlist can take the entire party. */
bool __fastcall session_lobby_can_enter_hopper(long hopper_index);

/* Gives the joining screen its message for the connection stage. Its progress bar stays empty. */
void __stdcall session_join_get_progress(long *string_handle, real *progress);

/* As lobby leader, requests a playlist for the party and saves it locally without waiting for the host.
   NONE requests a reset without changing the saved playlist. */
void __fastcall session_lobby_set_hopper(long hopper_index);

/* Uses the upload rate in one s_qos_result to update the bandwidth estimate, then saves the result and the NAT type,
   the kind of address translation between this machine and the internet. */
void __fastcall session_record_connection_probe(const byte *probe, long nat_type);

/* Brings the menus in line with the session. When it ends, the initial focus and last lobby
   mode determine where to return. A pending map change delays the return.
   During play the reason for leaving also affects the disconnect dialog. */
void __fastcall session_lobby_update_screen(void);

/* Requests game rules, simulation settings and a countdown stop as lobby leader.
   Returns true if all are requested. A remote host must apply them.
   Null or inactive variants request empty rules. Only active variants need validation.
   On success any non-null choice also requests a campaign difficulty reset and saves the variant name. */
bool __stdcall session_lobby_set_variant(s_game_variant *variant);

/* Returns true if the lobby leader requests the campaign difficulty and a countdown stop.
   On success the leader also asks to clear the variant unless the difficulty is NONE.
   The result of clearing the variant does not affect the return value. */
bool __fastcall session_lobby_set_difficulty(short difficulty);

/* Tries to restore the saved map and variant for a custom game, each on its own.
   Campaign play can also set the saved map ID. The fallbacks are the first multiplayer map
   and the default Slayer variant. */
void __fastcall session_lobby_restore_custom_game(void);

/* Clears the local campaign and playlist selections and sets the local difficulty to Easy.
   Only the lobby leader can ask the session to clear its variant and playlist. */
void __fastcall session_lobby_reset_settings(void);

/* Returns an e_session_join_result. A missing probe or reply counts as an unreachable host. */
long __fastcall session_join_get_result(void);

/* Returns the string ID for an e_lobby_status, or zero if the status has no fixed message. */
long __fastcall session_lobby_status_string(long status);

/* Returns an e_lobby_status. Matchmaking checks playlist eligibility. Other games check the map
   and roster. If the roster passes, the countdown can start during copying and replaces the loading status.
   The screen can still show a loading message while the countdown waits for other machines.
   Optional progress is zero outside an established party lobby, in matchmaking or on map failure.
   Otherwise it gives the slowest reported copy from 0 to 1, or 1 if none is in progress.
   Machines without a map status do not count. */
long __fastcall session_lobby_get_status(real *progress);

/* Returns true if a local user requests a start or a shorter countdown. The host may leave the timer unchanged.
   Only the leader can request a start with the given number of seconds when the party is ready.
   While the timer shows more than the minimum, each press requests one second less. */
bool __fastcall session_lobby_advance_countdown(long controller, long countdown, long minimum);

/* Stops the countdown for the leader or sets it back for another local user.
   Returns true if the request is made. The leader can stop a hidden countdown.
   Others can request a reset to the given seconds only while the timer shows.
   The host can leave it unchanged. */
bool __fastcall session_lobby_interrupt_countdown(long controller, long seconds);

/* Returns the seconds left while the lobby shows the countdown.
   Returns zero when the timer ends, is inactive or another lobby status hides it. */
long __fastcall session_lobby_countdown_seconds(void);

/* Returns true while the lobby shows the countdown or a party game starts or runs.
   A running timer hidden by another lobby status does not count. Match start and play do not count. */
bool __fastcall session_lobby_is_counting_down_starting_or_playing(void);

/* Tells the party whether its leader is editing the game settings. Returns true if this machine is the leader
   and sets the flag or makes the request. Without a channel to a remote host, the request goes unsent
   even on success. The flag changes the waiting message for other players. */
bool __fastcall session_leader_set_editing(byte leader_edits);

/* Sets who may join the party. Returns true if this machine is the leader and sets the privacy or makes
   the request. Without a channel to a remote host, the request goes unsent even on success.
   Pass an e_lobby_privacy. Anything except open or invite-only selects closed privacy. */
bool __fastcall session_lobby_set_privacy(long privacy);

/* Requests an early end to the party's own running game. Returns true if the party leader makes the request.
   Without a channel to a remote host, the request goes unsent even on success. */
bool __fastcall session_party_request_game_end(void);

/* Returns true if the lobby leader requests both a map for the party and a stop to the countdown.
   Only then does the lobby save the map ID as the last one chosen. */
bool __fastcall session_lobby_set_map(long campaign_id, long map_id);

/* Returns true if the party has a player with this local or Xbox Live user ID (XUID).
   The guest number distinguishes players who share an account. */
bool __fastcall session_party_has_xuid(XUID const *xuid);

/* Returns the slot for this XUID, or NONE if the player or session is missing.
   Searches the established match from start through results, otherwise the active party. */
long __fastcall session_active_find_xuid(XUID const *xuid);

/* Returns the party slot matching both account and guest number, or NONE. */
long __fastcall session_party_find_xuid(XUID const *xuid);

/* Requests cancellation of a pending join if this machine leads the party or has none. The lobby then forgets
   its open search, the session ID and membership version it saw last, the presence and the reasons for leaving. */
void __fastcall session_lobby_reset_tracking(void);

/* Updates the recent players list, which follows session membership, and the activity shown to friends, which
   follows the scenario. */
void __fastcall session_lobby_update_presence(void);

/* Requests a return to the pregame lobby if this machine leads a party outside the lobby.
   A remote host still has to apply the request. */
void __fastcall session_party_return_to_lobby(void);

/* Sets up the lobby for an e_lobby_game. With networking on, the first signed-in player's name becomes both names.
   For campaign the leader requests an available level and Normal difficulty. Custom games try to restore their map
   and rules. Matchmaking and NONE only set the machine and session names. */
void __fastcall session_lobby_initialize_game(long game);

#endif
