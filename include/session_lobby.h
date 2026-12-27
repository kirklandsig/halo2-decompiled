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
	_lobby_status_playlist_access_level_too_low
};

/* The matchmaking screen uses these stages for the search steps, success and cancellation.
   Failures give _matchmaking_stage_none. The lobby reports them separately. */
enum e_matchmaking_stage
{
	_matchmaking_stage_none = 0,
	_matchmaking_stage_inactive,     /* no matchmaking */
	_matchmaking_stage_stopped,      /* a member of the party asked for it */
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

/* A player who delays the start resets the countdown to ten seconds. A player who shortens it
   can skip ahead only as far as the last three seconds. For the party's own game, the host
   adds one second each time the timer reaches zero while a machine still needs the map.
   For matchmaking, the host stops the timer at zero and checks playlist eligibility. */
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

/* True if the party has a free slot and its privacy, player limit and game mode allow a new player. */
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

/* Tells whether the countdown waits for a machine that does not have the map ready yet. The host then adds a
   second whenever the timer reaches zero. */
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
bool __fastcall session_hopper_is_team_limited(void);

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

/* Returns true if this machine transfers party leadership to another player's machine or asks the host to do so.
   NONE selects the first remote player. Otherwise supply a slot index from 0 through 15.
   The transfer request uses the full index even though the preliminary tests use only its low 16 bits. */
bool __fastcall session_party_transfer_leadership(long player_index);

/* Opens the browser's search for up to 32 sessions, online or over System Link, the local network. */
void __fastcall session_search_menu_open(bool is_online);

/* Closes the browser's search. The shared search ends when its last user closes it. */
void __fastcall session_search_menu_close(void);

/* Starts or stops the browser's search. Stopping frees the results but keeps the browser registered for a restart. */
void __fastcall session_search_menu_set_running(bool start);

/* Returns the next used, listed result slot after start, or NONE at the end.
   NONE as start begins at slot zero. */
long __fastcall session_search_menu_next(long start);

/* True for a used, listed slot in an open search, even before the host replies. */
bool __fastcall session_search_menu_has_result(long index);

/* Returns the browser's s_session_description, or a null pointer for a missing result or invalid player count
   (outside 0 to 16). */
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

/* Starts an attempt to join a friend with all local users. friend_record points to an XONLINE_FRIEND
   that supplies the friend's session ID. An invitation allows a private session. An active online round
   is marked to end early without statistics. Without a signed-in player the failure dialog appears
   on the shared window, where only the requesting controller can answer it. */
void __fastcall session_lobby_join_target(const void *friend_record, long controller, bool is_invited);

/* Returns the e_matchmaking_stage for the matchmaking screen. */
long __fastcall session_matchmaking_get_stage(void);

/* Returns true if the live match can report its player counts while it gathers or registers players.
   Each argument is the address of a long or zero. Without a playlist, requesting the maximum also writes
   the minimum, so supply both addresses. Requesting only the minimum then leaves it unchanged. */
bool __fastcall session_matchmaking_get_counts(
	long player_count_out, long maximum_players_out, long minimum_players_out);

/* Leaves the party and the match and opens a task screen that covers the return to the main menu. Both sessions
   close immediately if the party has no other machines. Otherwise the session manager handles the departure. */
void __fastcall session_lobby_begin_leave(long controller);

/* True if the selected playlist can take the entire party. */
bool __fastcall session_lobby_can_enter_hopper(long hopper_index);

/* Gives the joining screen its message for the connection stage. Its progress bar stays empty. */
void __stdcall session_join_get_progress(long *string_handle, real *progress);

/* Requests a playlist for the party and saves it on this machine if the request could be made. NONE clears
   the session's choice but keeps the saved playlist. */
void __fastcall session_lobby_set_hopper(long hopper_index);

/* Uses the upload rate in one s_qos_result to update the bandwidth estimate, then saves the result and the NAT type,
   the kind of address translation between this machine and the internet. */
void __fastcall session_record_connection_probe(const byte *probe, long nat_type);

/* Brings the menus in line with the session. If it ended, the previous focus and lobby mode determine
   where to return and which disconnect dialog to show. */
void __fastcall session_lobby_update_screen(void);

/* Returns true if the lobby leader requests the custom game rules, the simulation settings and a countdown stop.
   A remote host still has to apply the requests. A null pointer clears the rules. Only active variants need
   validation. On success a non-null choice also requests a reset of the difficulty and saves the variant name. */
bool __stdcall session_lobby_set_variant(s_game_variant *variant);

/* Returns true if the lobby leader requests the campaign difficulty and a countdown stop.
   On success the leader also asks to clear the variant unless the difficulty is NONE.
   The result of clearing the variant does not affect the return value. */
bool __fastcall session_lobby_set_difficulty(short difficulty);

/* Tries to restore the saved map and variant for a custom game, each on its own.
   Campaign play can also set the saved map ID. The fallbacks are the first multiplayer map
   and the default Slayer variant. */
void __fastcall session_lobby_restore_custom_game(void);

/* Clears the local campaign choices and requests a playlist reset. Only the leader clears the session's variant. */
void __fastcall session_lobby_reset_settings(void);

/* Returns an e_session_join_result. A missing probe or reply counts as an unreachable host. */
long __fastcall session_join_get_result(void);

/* Returns the string ID for an e_lobby_status, or zero if the status has no fixed message. */
long __fastcall session_lobby_status_string(long status);

/* Returns an e_lobby_status. Matchmaking checks playlist eligibility. Other games check the map and roster.
   Optional progress starts at zero. It stays there without an established party, outside the lobby,
   in matchmaking or on a map failure. Otherwise it reports the slowest copy from 0 to 1.
   A machine that has yet to report its map status does not count, so progress can reach 1 before
   every machine is ready. */
long __fastcall session_lobby_get_status(real *progress);

/* Returns true if a local user requests a start or a shorter countdown.
   The leader starts a ready game with the given number of seconds. While the timer runs above minimum,
   each press requests one second less. Another machine that hosts the party still has to apply the request. */
bool __fastcall session_lobby_advance_countdown(long controller, long countdown, long minimum);

/* Returns true if a local user requests a stop or a delay to a running countdown.
   The leader requests a stop. Other players can ask to reset the time to the given number of seconds
   while the lobby shows the countdown. */
bool __fastcall session_lobby_interrupt_countdown(long controller, long seconds);

/* Returns the seconds left while the lobby shows the countdown.
   Returns zero when the timer ends, is inactive or another lobby status hides it. */
long __fastcall session_lobby_countdown_seconds(void);

/* Returns true while the lobby shows the countdown or a party game starts or runs.
   A running timer hidden by another lobby status does not count. Match start and play do not count. */
bool __fastcall session_lobby_is_counting_down_starting_or_playing(void);

/* Returns true if the leader sets its editing flag or asks the host to set it.
   Other players see a different waiting message while the leader edits the game settings. */
bool __fastcall session_leader_set_editing(byte leader_edits);

/* Returns true if the party leader sets who may join or asks the host to do so.
   The choice is an e_lobby_privacy. Any value except open or invite-only closes the party. */
bool __fastcall session_lobby_set_privacy(long privacy);

/* Returns true if the party leader requests an early end to the current game. Only the leader may ask. */
bool __fastcall session_party_request_game_end(void);

/* Returns true if the lobby leader requests both a map for the party and a stop to the countdown.
   Only then does the lobby save the map ID as the last one chosen. */
bool __fastcall session_lobby_set_map(long campaign_id, long map_id);

/* Tells whether the party has the player with this XUID, the online ID. Its guest number distinguishes players who
   share the same account. */
bool __fastcall session_party_has_xuid(XUID const *xuid);

/* Returns the player slot or NONE. Searches the match from its start through its results, otherwise the party. */
long __fastcall session_active_find_xuid(XUID const *xuid);

/* Returns the party slot matching both account and guest number, or NONE. */
long __fastcall session_party_find_xuid(XUID const *xuid);

/* Requests cancellation of a pending join if this machine leads the party or has none. The lobby then forgets
   its open search, the session ID and membership version it saw last, the presence and the reasons for leaving. */
void __fastcall session_lobby_reset_tracking(void);

/* Updates the recent players list, which follows session membership, and the activity shown to friends, which
   follows the scenario. */
void __fastcall session_lobby_update_presence(void);

/* Requests a return to the pregame lobby if this machine leads the party.
   A remote host still has to apply the request. */
void __fastcall session_party_return_to_lobby(void);

/* Sets up the lobby for a new e_lobby_game. The first available player name becomes both machine and session name.
   For campaign the leader chooses a level and Normal difficulty. A custom game restores its map and rules.
   Matchmaking and NONE only set names. */
void __fastcall session_lobby_initialize_game(long game);

#endif
