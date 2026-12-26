/* The session interface keeps up to four local users in sync with each roster and lets the party
   leader choose the game. The active session is the party through matchmaking and the match
   from its start through its results. Start with network_session_interface_update for the users,
   the network_session_interface_set functions for the choices of the leader and
   network_session_check_hopper_eligibility for whether a playlist, or hopper, takes the party. */

#ifndef SESSION_LOCAL_USERS_H
#define SESSION_LOCAL_USERS_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"

enum { k_map_load_complete_percent = 100 };

/* The first reason a playlist (hopper) cannot take the party, or _hopper_party_eligible. */
enum e_hopper_eligibility
{
	_hopper_party_eligible,
	_hopper_refusal_no_party,
	_hopper_refusal_invalid_hopper,        /* this machine or a member does not know the playlist */
	_hopper_refusal_too_few_players = 6,
	_hopper_refusal_too_many_players,
	_hopper_refusal_player_without_clan,
	_hopper_refusal_different_clans,
	_hopper_refusal_no_host_for_match,     /* the chosen host's player limit is below the size of a full clan match */
	_hopper_refusal_maps_missing,
	_hopper_refusal_guest,
	_hopper_refusal_player_without_account,
	_hopper_refusal_maps_unchecked,        /* a member has not looked for the maps yet */
	_hopper_refusal_access_level,

	k_hopper_eligibility_count
};

/* The host sorts players by these keys before sending its description to the browser.
   player_index is the party slot. Both scores start at zero when no scores are available. */
struct s_sort_key
{
	long player_index;
	long score;
	long team_score;
};

struct s_game_variant;
struct s_network_session_list;
struct s_session_id;
class c_network_game_session;
struct s_session_member;
struct s_network_session_player;

/* Returns how many players the party can have. The best host candidate's upload rate sets the limit.
   Without a party it is zero. */
long __fastcall network_session_interface_player_limit(void);

/* Compares account IDs and, if requested, guest numbers. A null pointer never matches. */
bool __fastcall xuid_equal(XUID const *left, XUID const *right, bool compare_guest_number);

/* Clears local users and settings, keeps the list of session pointers and returns true. */
bool __fastcall network_session_interface_initialize(s_network_session_list *session_list);

/* True if this machine leads a party that is in the lobby and so can change its settings. Another machine can
   host the session. */
bool __fastcall network_session_interface_local_is_lobby_leader(void);

/* Returns the party's e_party_purpose, or _party_purpose_none without a live party. */
long __fastcall network_session_interface_get_lobby_mode(void);

/* Requests the game rules, simulation mode and a stop to the countdown as the lobby leader.
   A null or inactive variant clears the rules. Returns false if any step fails.
   With a remote host, true means only that all three requests were made. */
bool __stdcall network_session_interface_set_variant(s_game_variant *variant);

/* Returns the index of the party's playlist, or NONE without a selection. */
long __fastcall network_session_interface_get_hopper_index(void);

/* Returns an e_network_session_privacy. Without a live party it is public. */
long __fastcall network_session_interface_get_privacy(void);

/* Returns the live party's editing flag, or a null pointer without a live party. */
byte *__fastcall network_session_interface_get_leader_editing_flags(void);

/* Keeps up to 15 characters of the machine name and 31 of the session name. Both are required. */
void __fastcall network_session_interface_set_local_name(
	const wchar_t *machine_name, const wchar_t *session_name);

/* Frees the local slot. Roster updates can then request removal of the player. */
void __fastcall network_session_interface_clear_user(long user_index);

/* Returns the first free local slot (0 to 3). The caller must have room. A null XUID selects an ID
   made from the machine address and slot. */
long __stdcall network_session_interface_allocate_user(dword *xuid);

/* Copies a local user's XUID, the online ID. Returns false for an unused slot and leaves the output untouched. */
bool __fastcall network_session_interface_get_user_xuid(long user_index, XUID *xuid);

/* Copies a local user's controller index, settings and voice flags. Returns false for an unused slot. All outputs
   are optional. The settings fill one s_player_properties. */
bool __fastcall network_session_interface_get_user_properties(
	long user_index, long *controller_index, byte *properties, long *voice_flags);

/* Replaces a local user's XUID, for example when a local ID gives way to an online one. */
void __fastcall network_session_interface_set_user_xuid(long user_index, const XUID *xuid);

/* Copies one s_player_properties and the controller and voice settings for the next roster update. */
void __fastcall network_session_interface_set_user_properties(
	long user_index, long controller_index, const byte *properties, long voice_flags);

/* Saves one s_qos_result with the NAT type, estimated upload rate and player limit. */
void __fastcall network_session_interface_set_connection_probe(const byte *probe, long nat_type);

/* Copies the saved probe, NAT type and estimated upload rate in bits per second, or NONE for an unknown rate.
   The menu shows player_limit as the maximum number of machines. All outputs are required on success.
   Without a saved probe, returns false and leaves all outputs untouched. */
bool __fastcall network_session_interface_get_connection_probe(
	byte *probe, long *nat_type, long *estimated_bandwidth, long *player_limit);

/* Returns the active session's IDs and a pointer to its scenario path. A missing map ID or empty path
   leaves all outputs untouched and returns false. */
bool __fastcall network_session_interface_get_map_selection(long *campaign_id, long *map_id, byte **scenario_path);

/* Returns the active session's multiplayer rules, or a null pointer unless the session is live. */
byte *__fastcall network_session_interface_get_game_variant(void);

/* Returns the active session's campaign difficulty, or NONE if none is available. */
short __fastcall network_session_interface_get_campaign_difficulty(void);

/* Returns the seconds left on the party's countdown, or NONE while it is inactive. */
long __fastcall network_session_interface_get_countdown_seconds(void);

/* Returns the party's e_countdown_delay, or _countdown_delay_none while the timer is inactive. */
long __fastcall network_session_interface_get_countdown_mode(void);

/* Returns the party slot of the player who delayed the countdown, or NONE if no such player remains. */
long __fastcall network_session_interface_find_delaying_player(void);

/* Copies the active session's ID and key. Both outputs are optional, but a live session and key are required. */
bool __fastcall network_session_interface_get_id(s_session_id *id, byte *key);

/* Returns the party's e_network_session_type, or NONE without a live party. */
long __fastcall network_session_interface_get_network_type(void);

/* Tells whether the active session has a player with this XUID, comparing account ID and guest number. */
bool __fastcall network_session_interface_has_user(const XUID *xuid);

/* Returns the ID of the live party's entry in the online listings, or a null pointer if it has none. */
s_session_id *__fastcall network_session_interface_get_listing_id(void);

/* True if the left player ranks below the right one: by a lower team score or, on a tie, a lower player score.
   Equal scores favor the lower player index. */
bool __stdcall sort_key_less_than(const s_sort_key *left, const s_sort_key *right, void *unused);

/* Returns this machine's e_map_load_status for the selected map. Optional progress from 0 to 100 includes
   the maps it depends on. During matchmaking this machine already reports the match's map. */
long __fastcall network_session_interface_get_map_load_status(long *percent);

/* Returns the active session's e_map_load_status. Optional progress is the slowest copy in percent,
   zero on failure or without a live session. Members without a status do not hold up the others. */
long __fastcall network_session_interface_get_members_status(long *progress);

/* Tells whether another player can be added to the party. It must be public and have room. A campaign difficulty
   selection or any stage from matchmaking through post-match blocks additions. */
bool __fastcall network_session_interface_can_add_player(void);

/* Reads a session's roster. Returns false and leaves all outputs untouched unless the session is live.
   The caller can omit any output. The member and player arrays belong to the session. */
bool __fastcall network_session_get_membership(
	c_network_game_session *session, long *membership_version, long *local_member_index, long *host_member_index,
	long *leader_member_index, long *member_count, s_session_member **members, long *player_count,
	dword *player_mask, s_network_session_player **players);

/* Passes the party's leadership from this machine to a remote player's. The host and roster stay the same.
   With a remote host, true means only that the request was made. */
bool __fastcall network_session_interface_delegate_leader(long player_index);

/* Asks to remove a remote player's machine from the party. All players on it leave together. Only the leader may ask.
   True does not guarantee removal: the host may be handing off control or disbanding the session. */
bool __fastcall network_session_interface_boot_player_machine(long player_index);

/* Requests the party's campaign, map and scenario path if this machine leads it.
   A leader that hosts the party applies the selection. A leader with a remote host returns true
   after requesting the change. Other members of a live party return true without changing anything. */
bool __fastcall network_session_interface_set_map_selection(long campaign_id, long map_id, const char *scenario_path);

/* Requests a change to the party's purpose (e_party_purpose). Only the lobby leader can.
   With a remote host, true means only that the request was made. */
bool __fastcall network_session_interface_set_lobby_mode(long lobby_mode);

/* Requests a map change as the lobby leader and, if that request could be made, a stop to the countdown.
   With a remote host, true means only that both requests were made. */
bool __fastcall network_session_interface_set_map_selection_and_stop_countdown(
	long campaign_id, long map_id, const char *scenario_path);

/* Requests a campaign difficulty as the lobby leader and returns true if both the difficulty
   and the stop to the countdown were requested. The second request depends on the first succeeding.
   NONE clears the difficulty. */
bool __fastcall network_session_interface_set_campaign_difficulty(short difficulty);

/* Requests a playlist for the party as the lobby leader. The interface then refreshes statistics and local players
   even if the request fails. */
bool __fastcall network_session_interface_set_hopper(long hopper_index);

/* Requests a change to the party's privacy (e_network_session_privacy). Only the leader of a live
   party can. With a remote host, true means only that the request was made. */
bool __fastcall network_session_interface_set_privacy(long privacy);

/* Reports whether the party leader is editing the settings. Only the party leader can supply
   this byte. With a remote host, true means only that the request was made. */
bool __fastcall network_session_interface_set_leader_editing_flags(const byte *leader_edits);

/* Asks for an early end of the party's game as its leader. */
bool __fastcall network_session_interface_request_end(void);

/* Requests a countdown in seconds for a valid local user. Only the leader can start or stop it. Others
   can request a delay (e_countdown_delay). A true result means the request was made. */
bool __fastcall network_session_interface_start_countdown(
	long user_index, bool start, long countdown, long delay);

/* Brings one session up to date with this machine. Until it starts leaving a live session, it reports its
   settings and checks local users against the roster. The host also assigns player settings. Reuse of a session slot
   clears its request times and refusals. */
void __fastcall network_session_interface_update_session(c_network_game_session *session);

/* Refreshes map progress and player levels once, then updates each open session. */
void __fastcall network_session_interface_update(void);

/* Refreshes a local user's controller index and voice flags and preserves the other settings. */
void __fastcall voice_update_local_properties(long controller_index);

/* Updates a local user's displayed level, highest level and the level and rating for matchmaking. The party's
   playlist supplies the last two. The displayed level belongs to the playlist of the session whose map this machine
   loads, which from matchmaking on is the match. The highest level covers ranked playlists whose maps are present.
   A missing ranked level ends the scan and leaves the highest level unknown. */
void __stdcall network_session_interface_update_ratings(long user_index);

/* Returns an e_hopper_eligibility. A clan game also requires a common clan ID and enough host bandwidth for a
   full match. */
long __fastcall network_session_check_hopper_eligibility(c_network_game_session *session, long selected_hopper_index);

/* Returns the party's e_hopper_eligibility, or _hopper_refusal_no_party if there is no party. */
long __stdcall network_session_interface_check_hopper(long hopper_index);

#endif
