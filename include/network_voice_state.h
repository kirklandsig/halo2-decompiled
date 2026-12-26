/* The state of the voice chat (g_voice_globals): who relays voice, how many members it may reach, the voice
   mode, and what is known about each player and controller port. */

#ifndef NETWORK_VOICE_STATE_H
#define NETWORK_VOICE_STATE_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_loop_allocator;

/* Who hears whom. */
enum e_voice_mode
{
	_voice_mode_off,
	_voice_mode_in_game,
	_voice_mode_lobby,
	_voice_mode_lobby_by_team       /* outside a game, with teams kept apart */
};

/* Restricted, all voice goes through the relay if there is an eligible one. */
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

/* Where the user of a controller wants to hear the voices (s_player_profile_settings::voice_through_tv). */
enum e_voice_output
{
	_voice_output_automatic,        /* as each voice asks, and on the speakers without a headset */
	_voice_output_speakers,
	_voice_output_headset,
	_voice_output_off,
	k_voice_output_count
};

/* What is known about the voice of a player (player_voice_flags). */
enum e_voice_player_flag
{
	_voice_player_can_talk_flag = 0x1,
	_voice_player_turned_off_flag = 0x2,    /* the player has turned voice off */
	_voice_player_restricted_flag = 0x4,    /* the player's account may not use voice */
	_voice_player_turned_off_bit = 1,
	_voice_player_restricted_bit = 2
};

/* The state of the voice chat.
   `voice_enabled_mask`: a bit for each player whose voice can be used, local or remote.
   `mute_masks`: for each player, a bit for each player muted by that player. */
struct s_voice_globals
{
	long relay_member_index;
	long routing_restriction;       /* an e_voice_routing_restriction */
	long active_recipient_limit;
	long passive_recipient_limit;
	long mode;                      /* an e_voice_mode */
	long session_kind;              /* the session whose members hear each other, an e_network_session_kind */
	long type;
	long pool_mode;                 /* an e_voice_pool_mode */
	long previous_player_mask;
	long previous_player_ids[16 * 3];
	s_loop_allocator *pool;
	s_loop_allocator *pool2;
	bool use_pool2;
	byte unknownED;
	word voice_enabled_mask;
	word mute_masks[16];
	word player_voice_flags[16];    /* e_voice_player_flag */
	long port_states[4];            /* an e_voice_output for each controller */
	bool initialized;
	byte unknown141[3];
};

CHECK_OFFSET(s_voice_globals, mode, 0x10);
CHECK_OFFSET(s_voice_globals, initialized, 0x140);
CHECK_SIZE(s_voice_globals, 0x144);

/* voice_reset_globals clears and initializes this state. */
extern s_voice_globals g_voice_globals;

#endif
