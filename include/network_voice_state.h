/* Holds the settings for voice chat in a game or lobby and the memory pools for chat and voice mail.
   The network observer limits how many machines can hear us directly.
   Each player's voice settings and mute list decide who can hear whom. */

#ifndef NETWORK_VOICE_STATE_H
#define NETWORK_VOICE_STATE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_player_limits.h"

enum
{
	k_voice_player_slots = MAXIMUM_PLAYERS_PER_SESSION,
	k_voice_identity_words = 3,      /* The Xbox user ID and its flags (XUID). The flags include the guest number. */
	k_voice_controller_slots = MAXIMUM_PLAYERS_PER_MACHINE
};

/* Who hears whom. */
enum e_voice_mode
{
	_voice_mode_off,
	_voice_mode_in_game,
	_voice_mode_lobby,
	_voice_mode_lobby_by_team       /* outside a game, with teams kept apart */
};

/* How voice may reach the other machines. A member is one machine of the session. The relay is the member that
   passes voice on to the others. With either restriction, voice goes through the relay when one is available. */
enum e_voice_routing_restriction
{
	_voice_routing_unrestricted,
	_voice_routing_by_relay,
	_voice_routing_by_relay_or_to_one   /* without a relay a machine sends to one member only */
};

/* What the memory for voice, and with it the voice engine, is set up for. */
enum e_voice_pool_mode
{
	_voice_pool_none,
	_voice_pool_mail,               /* voice messages only */
	_voice_pool_chat
};

/* Where the user of a controller wants to hear the voices (s_player_profile_settings::voice_output). */
enum e_voice_output
{
	_voice_output_automatic,        /* radio on the headset when able to talk, nearby voices on the speakers */
	_voice_output_speakers,
	_voice_output_headset,
	_voice_output_off,
	k_voice_output_count
};

/* What is known about the voice of a player (player_voice_flags). */
enum e_voice_player_flag
{
	_voice_player_turned_off_bit = 1,
	_voice_player_restricted_bit = 2,
	_voice_player_can_talk_flag = 1 << 0,
	_voice_player_turned_off_flag = 1 << _voice_player_turned_off_bit,
	_voice_player_restricted_flag = 1 << _voice_player_restricted_bit   /* account restriction */
};

struct s_loop_allocator;

/* The state of voice on this machine: the relay, the voice mode, the memory pools and what is known of each player.
   Voice chat keeps the last roster so it can discard queued speech when a player slot changes hands. */
struct s_voice_globals
{
	long relay_member_index;        /* NONE when no machine relays voice */
	long routing_restriction;       /* e_voice_routing_restriction */
	long active_recipient_limit;    /* how many machines may get our voice directly in a game */
	long passive_recipient_limit;   /* the same limit in a lobby */
	long mode;                      /* an e_voice_mode */
	long session_kind;              /* the session whose members hear each other, an e_network_session_kind */
	long stage_pool_mode;           /* what the current memory stage allows, e_voice_pool_mode */
	long pool_mode;                 /* mode for the voice engine, e_voice_pool_mode */
	long previous_player_mask;      /* one bit per occupied slot */
	long previous_player_ids[k_voice_player_slots * k_voice_identity_words];   /* three words for each slot */
	s_loop_allocator *chat_pool;    /* NULL in a memory stage without full chat */
	s_loop_allocator *menu_pool;    /* for voice mail while the online menu is open */
	bool use_menu_pool;             /* directs both allocation and release to the menu pool */
	byte padding_before_voice_enabled_mask;
	word voice_enabled_mask;        /* local players able to talk and remote players registered as talkers */
	word mute_masks[k_voice_player_slots];         /* each listener's bits name the players they muted */
	word player_voice_flags[k_voice_player_slots]; /* e_voice_player_flag */
	long port_outputs[k_voice_controller_slots];    /* e_voice_output for each controller */
	bool initialized;
	byte padding_after_initialized[3];
};

CHECK_OFFSET(s_voice_globals, mode, 0x10);
CHECK_OFFSET(s_voice_globals, initialized, 0x140);
CHECK_SIZE(s_voice_globals, 0x144);

/* voice_reset_globals clears and initializes this state. */
extern s_voice_globals g_voice_globals;

#endif
