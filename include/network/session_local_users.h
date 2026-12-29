/* Through the session interface the menus and the game read and change the party's settings: its map, rules,
   countdown, privacy and playlist. It also keeps this machine's local users, up to four, in sync with each roster.
   The active session is the party through matchmaking and the match from its start through its results.
   Start with network_session_interface_update for the users, the network_session_interface_set functions for the
   choices of the leader and network_session_check_hopper_eligibility for whether a playlist, which the code calls
   a hopper, takes the party. */

#ifndef SESSION_LOCAL_USERS_H
#define SESSION_LOCAL_USERS_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"

enum { k_map_load_complete_percent = 100 };

/* The first reason a playlist (hopper) cannot take the party, or _hopper_party_eligible. Codes 3 to 5 are unused. */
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

/* Returns the player limit that the lobby uses to warn about insufficient host bandwidth.
   The best host candidate's upload rate and the configured minimum set this limit.
   The roster has a separate player limit. Without a party the function returns zero. */
long __fastcall network_session_interface_player_limit(void);

/* Returns true if the account IDs match and, when requested, the guest numbers also match.
   A null pointer never matches. */
bool __fastcall xuid_equal(XUID const *left, XUID const *right, bool compare_guest_number);

/* Clears local users and settings, keeps the list of session pointers and returns true. */
bool __fastcall network_session_interface_initialize(s_network_session_list *session_list);

/* True if this machine leads a party that is in the lobby and so can change its settings. Another machine can
   host the session. */
bool __fastcall network_session_interface_local_is_lobby_leader(void);

/* Returns the party's e_party_purpose, or _party_purpose_none without a live party.
   A live session has a roster and settings. It can still be leaving or disbanding. */
long __fastcall network_session_interface_get_party_purpose(void);

/* Returns true if the lobby leader requests the game rules, the simulation mode and a stop to the countdown.
   A null or inactive variant clears the rules. Each step depends on the previous one succeeding.
   If any step fails, the function returns false.
   With a remote host, true means only that all three requests were made. */
bool __stdcall network_session_interface_set_variant(s_game_variant *variant);

/* Returns the index of the party's playlist, or NONE without a selection. */
long __fastcall network_session_interface_get_hopper_index(void);

/* Returns an e_network_session_privacy. Without a live party it is public. */
long __fastcall network_session_interface_get_privacy(void);

/* Returns a pointer to the live party's flag that tells whether the leader is editing the settings,
   or a null pointer without a live party. */
byte *__fastcall network_session_interface_get_leader_editing_flags(void);

/* Sets the names this machine reports to its sessions. Both names are required.
   The interface keeps up to 15 characters of the machine name and 31 of the session name. */
void __fastcall network_session_interface_set_local_name(
	const wchar_t *machine_name, const wchar_t *session_name);

/* Frees the local slot. Roster updates can then request removal of the player. */
void __fastcall network_session_interface_clear_user(long user_index);

/* Takes the first free local slot for a user and returns its index (0 to 3).
   The caller must have room. A null XUID selects an ID made from the machine address and slot. */
long __stdcall network_session_interface_allocate_user(dword *xuid);

/* Copies the user's XUID and returns true if the local slot is in use.
   The ID can come from an online account or from this machine.
   An unused slot returns false and leaves the output untouched. */
bool __fastcall network_session_interface_get_user_xuid(long user_index, XUID *xuid);

/* Returns true if the local slot is in use and copies the requested controller index, settings and voice flags.
   All outputs are optional. The settings fill one s_player_properties.
   An unused slot returns false and leaves all outputs untouched. */
bool __fastcall network_session_interface_get_user_properties(
	long user_index, long *controller_index, byte *properties, long *voice_flags);

/* Replaces a local user's XUID, for example when a local ID gives way to an online one. */
void __fastcall network_session_interface_set_user_xuid(long user_index, const XUID *xuid);

/* Copies one s_player_properties and the controller and voice settings for the next roster update. */
void __fastcall network_session_interface_set_user_properties(
	long user_index, long controller_index, const byte *properties, long voice_flags);

/* Saves one s_qos_result with the NAT type, estimated upload rate and player limit. */
void __fastcall network_session_interface_set_connection_probe(const byte *probe, long nat_type);

/* Returns true if a saved connection probe is available and copies it with the NAT type, upload estimate
   and player limit. The estimate is in bits per second, or NONE for an unknown rate.
   The menu shows player_limit as the maximum number of machines. All outputs are required on success.
   Without a saved probe, the function returns false and leaves all outputs untouched. */
bool __fastcall network_session_interface_get_connection_probe(
	byte *probe, long *nat_type, long *estimated_bandwidth, long *player_limit);

/* Returns true if the active session is live and has a map ID and a nonempty scenario path.
   On success it supplies the campaign ID, map ID and a pointer to the session's scenario path.
   Otherwise it returns false and leaves all outputs untouched. */
bool __fastcall network_session_interface_get_map_selection(long *campaign_id, long *map_id, byte **scenario_path);

/* Returns the active session's multiplayer rules, an s_game_variant, or a null pointer unless the session is live. */
byte *__fastcall network_session_interface_get_game_variant(void);

/* Returns the active session's campaign difficulty, or NONE if none is available. */
short __fastcall network_session_interface_get_campaign_difficulty(void);

/* Returns the seconds left on the party's countdown, or NONE while it is inactive. */
long __fastcall network_session_interface_get_countdown_seconds(void);

/* Returns the party's e_countdown_delay, or _countdown_delay_none while the timer is inactive. */
long __fastcall network_session_interface_get_countdown_mode(void);

/* Returns the party slot of the player who delayed the countdown, or NONE if no such player remains. */
long __fastcall network_session_interface_find_delaying_player(void);

/* Returns true if the active session is live and has a key, and copies the requested ID and key.
   Both outputs are optional. The session needs a key even if the caller asks only for the ID. */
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

/* Returns true if the session is live and supplies the requested roster fields.
   Otherwise it returns false and leaves all outputs untouched. The caller can omit any output.
   The member and player arrays belong to the session. */
bool __fastcall network_session_get_membership(
	c_network_game_session *session, long *membership_version, long *local_member_index, long *host_member_index,
	long *leader_member_index, long *member_count, s_session_member **members, long *player_count,
	dword *player_mask, s_network_session_player **players);

/* Returns true if this machine passes party leadership to a remote player's machine or asks the host to do so.
   This machine must be the current leader. The host and the players on the roster stay the same.
   A request to a remote host does not guarantee the change. */
bool __fastcall network_session_interface_delegate_leader(long player_index);

/* Returns true if the party leader requests removal of a player on another machine.
   The request covers every player on that machine. Only the leader may ask.
   True does not guarantee removal. The host may be handing off control or disbanding the session. */
bool __fastcall network_session_interface_boot_player_machine(long player_index);

/* Returns true when the leader sets or requests the party's map selection, and also when another member
   of a live party calls without changing anything. The selection includes the campaign, map and scenario path.
   A leader that hosts the party applies the selection. A leader with a remote host only requests the change. */
bool __fastcall network_session_interface_set_map_selection(long campaign_id, long map_id, const char *scenario_path);

/* Returns true if the lobby leader changes the party's purpose (e_party_purpose) or asks the host to change it.
   Only the lobby leader can make the change. With a remote host, true means only that the request was made. */
bool __fastcall network_session_interface_set_party_purpose(long party_purpose);

/* Returns true if the lobby leader requests both a map change and a stop to the countdown.
   The leader asks to stop the countdown only if the map request succeeds.
   With a remote host, true means only that both requests were made. */
bool __fastcall network_session_interface_set_map_selection_and_stop_countdown(
	long campaign_id, long map_id, const char *scenario_path);

/* Requests a campaign difficulty as the lobby leader and returns true if both the difficulty
   and the stop to the countdown were requested. The second request depends on the first succeeding.
   NONE clears the difficulty. */
bool __fastcall network_session_interface_set_campaign_difficulty(short difficulty);

/* Returns true if the lobby leader sets the party's playlist or asks the host to set it.
   The leader refreshes statistics and local players even if the request fails.
   Other machines return false without either refresh. */
bool __fastcall network_session_interface_set_hopper(long hopper_index);

/* Returns true if the leader of a live party sets its privacy (e_network_session_privacy) or asks the host to set it.
   Only the leader can make the change. With a remote host, true means only that the request was made. */
bool __fastcall network_session_interface_set_privacy(long privacy);

/* Returns true if the party leader records the supplied editing flag or asks the host to record it.
   The byte tells other players whether the leader is editing the settings. Only the leader can set it.
   With a remote host, true means only that the request was made. */
bool __fastcall network_session_interface_set_leader_editing_flags(const byte *leader_edits);

/* Returns true if the leader requests an early end to the party's current game.
   The session manager must be in _session_manager_state_in_game. */
bool __fastcall network_session_interface_request_end(void);

/* Returns true if this machine requests a countdown change for a valid local user.
   The countdown is in seconds. Only the leader can start or stop it.
   Other players can request a shorter countdown or a delay while it runs.
   delay_mode gives the reason for a delay (e_countdown_delay). */
bool __fastcall network_session_interface_request_countdown_change(
	long user_index, bool start, long countdown, long delay_mode);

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

/* Returns the first reason the playlist cannot take the party, or _hopper_party_eligible if it can.
   The result is an e_hopper_eligibility. A clan game also requires a common clan ID and enough host
   bandwidth for a full match. */
long __fastcall network_session_check_hopper_eligibility(c_network_game_session *session, long selected_hopper_index);

/* Returns the party's e_hopper_eligibility, or _hopper_refusal_no_party if there is no party. */
long __stdcall network_session_interface_check_hopper(long hopper_index);

#endif
