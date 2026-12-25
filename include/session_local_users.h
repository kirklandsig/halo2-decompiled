/* The session interface keeps up to four local users in sync with the players on each session's roster. */

#ifndef SESSION_LOCAL_USERS_H
#define SESSION_LOCAL_USERS_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"

struct s_game_variant;
struct s_session_id;
struct s_long_pair;
struct s_sort_key;
class c_network_game_session;
struct s_session_member;
struct s_network_session_player;
struct s_session_interface_globals;

/* The best host candidate's upload rate sets the player limit. Without a party the limit is zero. */
long __fastcall network_session_interface_player_limit(void);

/* Guests share an account ID. Comparing guest numbers distinguishes players on the same account. */
bool __fastcall xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);

bool __fastcall network_session_interface_initialize(void *session_manager);

/* The party leader can change lobby settings even when another machine hosts the session. */
bool __fastcall network_session_interface_local_is_lobby_leader(void);

long __fastcall network_session_interface_get_lobby_mode(void);

/* The lobby leader selects the rules and the corresponding simulation mode before stopping the countdown. */
bool __stdcall network_session_interface_set_variant(s_game_variant *variant);

/* The party's matchmaking list index selects the hopper. NONE means there is no selection. */
long __fastcall network_session_interface_get_hopper_index(void);

/* Privacy is 0 for public, 1 for private and 2 for closed. Without a live party this also returns 0. */
long __fastcall network_session_interface_get_privacy(void);

byte *__fastcall network_session_interface_get_leader_editing_flags(void);
void __fastcall network_session_interface_set_local_name(
	const wchar_t *machine_name, const wchar_t *session_name);
void __fastcall network_session_interface_clear_user(long index);

/* The caller needs a free slot. Without an online ID, the machine address and slot index form a local ID. */
long __stdcall network_session_interface_allocate_user(dword *xuid);

bool __fastcall network_session_interface_get_user_xuid(long index, XUID *xuid);

/* For a valid slot the caller can request any combination of controller index, settings and voice flags. */
bool __fastcall network_session_interface_get_user_properties(
	long index, long *unknown10, byte *properties, long *unknowna4);

void __fastcall network_session_interface_set_user_xuid(long index, const XUID *xuid);
void __fastcall network_session_interface_set_user_properties(
	long index, long unknown10, const byte *properties, long unknowna4);

/* The connection probe and the current bandwidth estimates form one snapshot for the lobby. */
void __fastcall network_session_interface_set_connection_probe(const byte *data, long unknown84);

bool __fastcall network_session_interface_get_connection_probe(
	byte *data, long *unknown84, long *unknown88, long *unknown8c);

/* A valid map supplies its campaign ID, map ID and scenario path together. */
bool __fastcall network_session_interface_get_map_selection(long *a, long *b, byte **c);

byte *__fastcall network_session_interface_get_game_variant(void);

/* The active session supplies the campaign difficulty. NONE means no difficulty is available. */
short __fastcall network_session_interface_get_campaign_difficulty(void);

/* The lobby counts down in seconds. NONE means the countdown is inactive. */
long __fastcall network_session_interface_get_countdown_seconds(void);

/* Mode 1 identifies a player delay. Mode 2 holds the timer at one second until the machines are ready. */
long __fastcall network_session_interface_get_countdown_mode(void);

/* A delay stores a player ID. The lobby needs the matching slot in the current roster. */
long __fastcall network_session_interface_find_delaying_player(void);

/* A live session must have a key even if the caller asks only for the session ID. Both outputs are
   optional. */
bool __fastcall network_session_interface_get_id(s_session_id *id, byte *key);

/* The party uses network type 0 for local play, 1 for system link and 2 for online play. */
long __fastcall network_session_interface_get_network_type(void);

/* The guest number must match as well as the account ID. */
bool __fastcall network_session_interface_has_user(const XUID *xuid);

s_long_pair *__fastcall network_session_interface_get_listing_id(void);

/* Team score takes precedence over individual score. A tie reverses the comparison for the player index. */
bool __stdcall sort_key_less_than(const s_sort_key *a, const s_sort_key *b, void *context);

/* The lobby uses this machine's map status to distinguish a local failure from one on another machine. */
long __fastcall network_session_interface_get_map_load_status(long *value94);

/* A failed map copy (1) takes priority and reports zero progress. */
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
bool __fastcall network_session_interface_set_map_selection(long campaign_id, long map_id, const char *string);

/* What the party gathers for: a game that its leader sets up, or the matchmaking. */
enum e_party_purpose
{
	_party_purpose_none = 0,
	_party_purpose_own_game,
	_party_purpose_matchmaking
};

bool __fastcall network_session_interface_set_lobby_mode(long value);

/* A successful map selection by the lobby leader cancels the countdown. */
bool __fastcall network_session_interface_set_map_selection_and_stop_countdown(
	long campaign_id, long map_id, const char *string);

/* Changing the campaign difficulty cancels the countdown. NONE clears the difficulty. */
bool __fastcall network_session_interface_set_campaign_difficulty(short value);

/* After the lobby leader requests a hopper, the interface refreshes statistics and local players even if
   the request fails. */
bool __fastcall network_session_interface_set_hopper(long value);

bool __fastcall network_session_interface_set_privacy(long value);
bool __fastcall network_session_interface_set_leader_editing_flags(const byte *value);

/* The leader can request an early finish while the party is in a game. */
bool __fastcall network_session_interface_request_end(void);

/* The leader can start or stop the timer. Other players can request a delay in seconds. Mode 1 tells the
   host which user requested it. */
bool __fastcall network_session_interface_start_countdown(
	long user_index, bool start, long countdown, long mode);

/* The interface updates the local machine's properties and checks all four slots in each live session. The
   host then assigns player settings. Updates stop as soon as the machine starts leaving. */
void __fastcall network_session_interface_update_session(c_network_game_session *session);

void __fastcall network_session_interface_update(void);

/* A voice update preserves the user's other settings while refreshing the controller and voice flags. */
void __fastcall voice_update_local_properties(long controller_index);

/* Only hoppers of type 2, 4 or 5 with ready maps count toward the highest level. */
void __stdcall network_session_interface_update_ratings(long user_index);

/* Zero admits the party. The lobby translates the first failure through session_lobby_hopper_status. A
   clan game also requires a common clan ID and enough host bandwidth for a full match. */
long __fastcall network_session_check_hopper_eligibility(c_network_game_session *session, long variant_index);

/* The lobby gets 1 without a party, 0 for an eligible party or the reason the hopper rejected it. */
long __stdcall network_session_interface_check_hopper(long index);

extern s_session_interface_globals g_network_session_interface_globals;

#endif
