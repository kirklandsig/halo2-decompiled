/* The lobby turns party and match state into the menus and messages players see. */

#ifndef SESSION_LOBBY_H
#define SESSION_LOBBY_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

struct s_game_variant;

/* On success, a receives the campaign ID and b receives the map ID. A multiplayer map has no campaign ID. */
bool __fastcall session_lobby_get_map(long *a, long *b);

/* Campaign and custom games form pairs, with campaign first. Local play uses modes 0 and 1, system link
   uses 2 and 3, and Xbox Live uses 4 and 5. Matchmaking uses 6. The lobby returns NONE (-1) if it
   cannot identify a mode. */
long __fastcall session_lobby_get_mode(void);

bool __fastcall session_lobby_is_custom_game(void);
bool __fastcall session_lobby_is_matchmaking(void);
bool __fastcall session_lobby_is_campaign(void);
bool __fastcall session_lobby_is_offline(void);
bool __fastcall session_lobby_is_online(void);
byte __fastcall session_leader_is_in_settings(void);

/* The party and match counts are zero until their respective sessions are established. */
long __fastcall session_party_player_count(void);

long __fastcall session_match_player_count(void);

/* Each machine counts as one member even when several local players share it. */
long __fastcall session_party_machine_count(void);

/* This counts unused slots out of all 16, even if the game sets a lower player limit. */
long __fastcall session_party_free_slots(void);

/* An open slot is usable only if the session's privacy, player limit and game mode allow a new player. */
bool __fastcall session_party_can_add_player(void);

/* The party can be open (0), invite-only (1) or closed (2). Unknown settings appear as closed. */
long __fastcall session_lobby_get_privacy(void);

/* The menu blocks joining a friend while a game starts, while another join is in progress and from the
   start of matchmaking through the end of the match. */
bool __fastcall session_lobby_can_join_friend(void);

/* The session and the focused screen use the same menu codes. Matchmaking uses 2, the lobby uses 3, play
   uses 4, results use 6 and joining uses 7. Zero means there is no active session. */
long __fastcall session_lobby_get_menu_state(void);

/* In mode 2 the host adds a second whenever the timer reaches zero before all machines have the map ready. */
bool __fastcall session_countdown_is_waiting(void);

/* The session can use Xbox Live before the party selects a game and gets a lobby mode. */
bool __fastcall session_network_is_xbox_live(void);

/* The membership query puts the local machine's index in host_member_index, even on a client. */
long __fastcall session_party_local_player_count(void);

/* Party and match lookups use the low 16 bits of the player index to select a slot in the occupancy mask. */
bool __fastcall session_party_has_player(long player_index);

bool __fastcall session_match_has_player(long player_index);

/* The search covers the four player slots on this machine and returns NONE for an unassigned controller. */
long __fastcall session_party_find_controller_player(long value);

/* The party and match lists read the assigned properties. An empty slot returns a null pointer. */
byte *__fastcall session_party_get_player_properties(long player_index);

byte *__fastcall session_match_get_player_properties(long player_index);

/* Here host_member_index receives this machine's index, even when another machine hosts the party. */
bool __fastcall session_party_player_is_local(long player_index);

/* Leadership belongs to a machine, so all players on that machine pass this test. */
bool __fastcall session_leader_has_player(long player_index);

/* This returns the first player index on the leader's machine, or NONE if it has no players. */
short __fastcall session_party_get_leader(void);

/* Restricted playlists require solo play, set a separate party size limit or cap a party at one team. */
bool __fastcall session_hopper_has_party_limits(void);

/* In a type 5 hopper each party forms a team of its own. */
bool __fastcall session_hopper_is_team_limited(void);

bool __fastcall session_hopper_has_teams(void);

/* Only the party leader can remove players. A playlist with party limits blocks removals during a match. */
bool __fastcall session_party_can_boot_player(void);

/* Removing a remote player removes everyone on that machine from the party. */
bool __fastcall session_party_boot_player(long player_index);

/* The leader can pass control to another machine. NONE selects the first remote player. */
bool __fastcall session_party_transfer_leadership(long player_index);

/* The browser requests space for 32 sessions from the menu allocator. A true flag selects an online search
   and a false flag selects system link. */
void __fastcall session_search_menu_open(bool flag);

/* The shared search ends when its last user closes it. */
void __fastcall session_search_menu_close(void);

/* Stopping the search frees the results but keeps the browser registered for a restart. */
void __fastcall session_search_menu_set_running(bool start);

/* Pass NONE to begin at slot zero. Each call skips empty slots and returns NONE at the end. */
long __fastcall session_search_menu_next(long start);

bool __fastcall session_search_menu_has_result(long index);

/* The browser ignores a description if the reported player count falls outside the range 0 to 16. */
byte *__fastcall session_search_menu_get_description(long index);

/* The session name is required and can hold 31 characters. The machine name can hold 15 and defaults to an
   empty string when the caller passes a null pointer. */
bool __fastcall session_lobby_set_names(const word *machine_name, const word *session_name);

/* All local session users join the selected squad together. The status screen tracks the attempt. */
void __fastcall session_search_menu_join(long index);

/* The caller sets flag for an invitation so local users can join a friend's private session. If nobody is
   signed in, only the controller that requested the join gets the dialog. */
void __fastcall session_lobby_join_target(const void *target, long controller, bool flag);

/* The matchmaking screen uses a single stage number. In mode 3, the five steps of the search and match
   startup occupy stages 3 through 7. Zero means there is no stage to show. */
long __fastcall session_matchmaking_get_stage(void);

/* Stages 4 and 6 report how many players have gathered. The arguments a, b and c hold the addresses of the
   current count, maximum and minimum, respectively. */
bool __fastcall session_matchmaking_get_counts(long a, long b, long c);

/* The task screen covers the return to the main menu. Both sessions close immediately if the party has no
   other machines. Otherwise the session manager handles the departure. */
void __fastcall session_lobby_begin_leave(long controller);

bool __fastcall session_lobby_can_enter_hopper(long index);

/* The joining screen changes its message with the connection stage. Its progress bar stays empty. */
void __stdcall session_join_get_progress(long *string_handle, real *progress);

/* The saved playlist changes only when the session accepts the selection. */
void __fastcall session_lobby_set_hopper(long value);

/* The probe updates the bandwidth estimate. The session also receives the NAT type in value. */
void __fastcall session_record_connection_probe(const byte *data, long value);

/* Both steps use the screen that had focus before the menu changed. */
void __fastcall session_lobby_update_screen(void);

bool __stdcall session_lobby_set_variant(s_game_variant *variant);

/* Choosing a campaign difficulty clears the variant. Passing NONE leaves the variant in place. */
bool __fastcall session_lobby_set_difficulty(short index);

/* The lobby restores the last map and variant independently. If either is unavailable, the first
   multiplayer map or the default rules take its place. */
void __fastcall session_lobby_restore_custom_game(void);

/* The lobby clears local campaign choices and requests a playlist reset. Only the leader clears the
   session's variant. */
void __fastcall session_lobby_reset_settings(void);

/* The join screen waits on 0 and shows no dialog on success (3). Other results select a message, with 11
   as the fallback. The screen closes once the session manager leaves the joining state. */
long __fastcall session_join_get_result(void);

/* The lobby uses these default messages unless the status needs details about the party or game. */
long __fastcall session_lobby_status_string(long state);

/* Matchmaking checks playlist eligibility. */
long __fastcall session_lobby_get_status(real *progress);

/* The leader starts the countdown at the requested number of seconds in status 9. In status 10 each press
   removes one second until the timer reaches minimum. */
bool __fastcall session_lobby_advance_countdown(long controller, long countdown, long minimum);

/* The leader stops the countdown. Other players can delay it by requesting a new time in seconds. Mode 1
   records which player requested the delay so the lobby can explain the wait. */
bool __fastcall session_lobby_interrupt_countdown(long controller, long value);

/* The clock reads zero both when the countdown ends and when it is inactive. */
long __fastcall session_lobby_countdown_seconds(void);

/* The lobby treats the game as starting during the countdown and while the session manager is starting the
   game (state 2) or already in play (state 3). */
bool __fastcall session_lobby_is_starting(void);

/* Other players see a different waiting message while the leader edits the game settings. */
bool __fastcall session_leader_set_editing(byte value);

/* Any choice other than 0 or 1 closes the party to new join requests. */
bool __fastcall session_lobby_set_privacy(long privacy);

bool __fastcall session_party_request_game_end(void);

/* Changing the map stops the countdown. The lobby saves the map ID only if the session accepts its path. */
bool __fastcall session_lobby_set_map(long campaign_id, long map_id);

/* The guest number distinguishes players who share the same account. */
bool __fastcall session_party_has_xuid(XUID const *xuid);

/* The search uses the party in states 1 through 6, then the match from startup through results (7 to 9). */
long __fastcall session_active_find_xuid(XUID const *xuid);

long __fastcall session_party_find_xuid(XUID const *xuid);

/* The lobby tries to cancel a pending join before clearing its saved membership and presence state. */
void __fastcall session_lobby_reset_tracking(void);

/* The recent players list follows session membership. The activity shown to friends follows the scenario. */
void __fastcall session_lobby_update_presence(void);

/* Only the party leader can send the party back to the pregame lobby. */
void __fastcall session_party_return_to_lobby(void);

/* The first signed-in player gives the machine and session their names. Mode 0 selects the campaign and
   mode 2 restores a custom game. Other values only set the names. */
void __fastcall session_lobby_initialize_game(long mode);

#endif
