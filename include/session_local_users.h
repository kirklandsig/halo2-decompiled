/* The session interface keeps up to four local users in sync with the players on each session's roster. */

#ifndef SESSION_LOCAL_USERS_H
#define SESSION_LOCAL_USERS_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"

struct s_game_variant;
struct s_session_id;
class c_network_game_session;
struct s_session_member;
struct s_network_session_player;

/* The best host candidate's upload rate sets the player limit. Without a party the limit is zero. */
long __fastcall network_session_interface_player_limit(void);

/* Guests share an account ID. Comparing guest numbers distinguishes players on the same account. */
bool __fastcall xuid_equal(XUID const *left, XUID const *right, bool compare_guest_number);

bool __fastcall network_session_interface_initialize(void *session_manager);

/* The party leader can change lobby settings even when another machine hosts the session. */
bool __fastcall network_session_interface_local_is_lobby_leader(void);

long __fastcall network_session_interface_get_lobby_mode(void);

/* The lobby leader selects the rules and the corresponding simulation mode before stopping the countdown. */
bool __stdcall network_session_interface_set_variant(s_game_variant *variant);

/* The party's matchmaking list index selects the hopper. NONE means there is no selection. */
long __fastcall network_session_interface_get_hopper_index(void);

/* Returns an e_network_session_privacy. Without a live party it is public. */
long __fastcall network_session_interface_get_privacy(void);

byte *__fastcall network_session_interface_get_leader_editing_flags(void);
void __fastcall network_session_interface_set_local_name(
	const wchar_t *machine_name, const wchar_t *session_name);
void __fastcall network_session_interface_clear_user(long user_index);

/* The caller needs a free slot. Without an online ID, the machine address and slot index form a local ID. */
long __stdcall network_session_interface_allocate_user(dword *xuid);

bool __fastcall network_session_interface_get_user_xuid(long user_index, XUID *xuid);

/* For a valid slot the caller can request any combination of controller index, settings and voice flags. */
bool __fastcall network_session_interface_get_user_properties(
	long user_index, long *controller_index, byte *properties, long *voice_flags);

void __fastcall network_session_interface_set_user_xuid(long user_index, const XUID *xuid);
void __fastcall network_session_interface_set_user_properties(
	long user_index, long controller_index, const byte *properties, long voice_flags);

/* The connection probe and the current bandwidth estimates form one snapshot for the lobby. */
void __fastcall network_session_interface_set_connection_probe(const byte *probe, long nat_type);

bool __fastcall network_session_interface_get_connection_probe(
	byte *probe, long *nat_type, long *estimated_bandwidth, long *maximum_machine_count);

/* A valid map supplies its campaign ID, map ID and scenario path together. */
bool __fastcall network_session_interface_get_map_selection(long *campaign_id, long *map_id, byte **scenario_path);

byte *__fastcall network_session_interface_get_game_variant(void);

/* The active session supplies the campaign difficulty. NONE means no difficulty is available. */
short __fastcall network_session_interface_get_campaign_difficulty(void);

/* The lobby counts down in seconds. NONE means the countdown is inactive. */
long __fastcall network_session_interface_get_countdown_seconds(void);

/* Returns an e_countdown_delay: what holds the countdown up. */
long __fastcall network_session_interface_get_countdown_mode(void);

/* A delay stores a player ID. The lobby needs the matching slot in the current roster. */
long __fastcall network_session_interface_find_delaying_player(void);

/* A live session must have a key even if the caller asks only for the session ID. Both outputs are
   optional. */
bool __fastcall network_session_interface_get_id(s_session_id *id, byte *key);

/* Returns the party's e_network_session_type, or NONE without a live party. */
long __fastcall network_session_interface_get_network_type(void);

/* The guest number must match as well as the account ID. */
bool __fastcall network_session_interface_has_user(const XUID *xuid);

s_session_id *__fastcall network_session_interface_get_listing_id(void);

/* How the players of a session's description are sorted. */
struct s_sort_key
{
	long player_index;
	long score;
	long team_score;
};

/* The left entry follows the right if it has a lower team score or, on a tie, a lower player score.
   Equal scores favor the lower player index. */
bool __stdcall sort_key_less_than(const s_sort_key *left, const s_sort_key *right, void *unused);

enum { k_map_load_complete_percent = 100 };

/* The lobby uses this machine's map status to distinguish a local failure from one on another machine. */
long __fastcall network_session_interface_get_map_load_status(long *percent);

/* Sums up how far the members are with the map (e_map_load_status): a failed copy counts most, and while copies
   run the slowest machine sets the progress in percent. */
long __fastcall network_session_interface_get_members_status(long *progress);

/* Adding a player requires a public party with room for another player. A campaign difficulty selection or
   any stage from matchmaking through post-match blocks additions. */
bool __fastcall network_session_interface_can_add_player(void);

/* The caller can omit any output. The member and player arrays belong to the live session. */
bool __fastcall network_session_get_membership(
	c_network_game_session *session, long *membership_version, long *local_member_index, long *host_member_index,
	long *leader_member_index, long *member_count, s_session_member **members, long *player_count, dword *player_mask,
	s_network_session_player **players);

/* The party leader uses network_session_delegate_leader to pass leadership to the player's machine. The
   player stays in the session and the host stays the same. */
bool __fastcall network_session_interface_delegate_leader(long player_index);

/* The party leader calls network_session_boot_machine to remove all players on the selected remote
   machine. The leader cannot target a player on the local machine. */
bool __fastcall network_session_interface_boot_player_machine(long player_index);

/* Only the leader changes the campaign, map and scenario path. Other members of a live party report
   success without changing the selection. */
bool __fastcall network_session_interface_set_map_selection(long campaign_id, long map_id, const char *scenario_path);

/* lobby_mode is an e_party_purpose. */
bool __fastcall network_session_interface_set_lobby_mode(long lobby_mode);

/* A successful map selection by the lobby leader cancels the countdown. */
bool __fastcall network_session_interface_set_map_selection_and_stop_countdown(
	long campaign_id, long map_id, const char *scenario_path);

/* Changing the campaign difficulty cancels the countdown. NONE clears the difficulty. */
bool __fastcall network_session_interface_set_campaign_difficulty(short difficulty);

/* After the lobby leader requests a hopper, the interface refreshes statistics and local players even if
   the request fails. */
bool __fastcall network_session_interface_set_hopper(long hopper_index);

bool __fastcall network_session_interface_set_privacy(long privacy);
bool __fastcall network_session_interface_set_leader_editing_flags(const byte *flags);

/* The leader can request an early finish while the party is in a game. */
bool __fastcall network_session_interface_request_end(void);

/* The leader can start or stop the timer. Other players can request a delay in seconds, and the host learns
   which user did. delay is an e_countdown_delay. */
bool __fastcall network_session_interface_start_countdown(
	long user_index, bool start, long countdown, long delay);

/* The interface updates the local machine's properties and checks all four slots in each live session. The
   host then assigns player settings. Updates stop as soon as the machine starts leaving. */
void __fastcall network_session_interface_update_session(c_network_game_session *session);

void __fastcall network_session_interface_update(void);

/* A voice update preserves the user's other settings while refreshing the controller and voice flags. */
void __fastcall voice_update_local_properties(long controller_index);

/* Puts the user's levels into the properties that other players see. */
void __stdcall network_session_interface_update_ratings(long user_index);

/* Whether a party may enter a playlist, or else the first thing against it. */
enum e_hopper_eligibility
{
	_hopper_party_eligible,
	_hopper_refusal_no_party,
	_hopper_refusal_invalid_hopper,        /* this machine or a member does not know the playlist */
	_hopper_refusal_too_few_players = 6,
	_hopper_refusal_too_many_players,
	_hopper_refusal_player_without_clan,
	_hopper_refusal_different_clans,
	_hopper_refusal_no_host_for_match,     /* no member has the bandwidth to host a full match */
	_hopper_refusal_maps_missing,
	_hopper_refusal_guest,
	_hopper_refusal_player_without_account,
	_hopper_refusal_maps_unchecked,        /* a member has not looked for the maps yet */
	_hopper_refusal_access_level,

	k_hopper_eligibility_count
};

/* Returns an e_hopper_eligibility. A clan game also requires a common clan ID and enough host bandwidth for a
   full match. */
long __fastcall network_session_check_hopper_eligibility(c_network_game_session *session, long selected_hopper_index);

/* Checks the playlist for this machine's party, if it has one. */
long __stdcall network_session_interface_check_hopper(long hopper_index);

#endif
