/* The state of the voice chat (g_voice_globals): who relays voice, how many members it may reach, the voice
   mode, and what is known about each player and controller port. */

#ifndef NETWORK_VOICE_STATE_H
#define NETWORK_VOICE_STATE_H

#include "base_definitions.h"
#include <stddef.h>

struct s_loop_allocator;

/* The state of the voice chat.
   `mode`: 0 off, 1 in a running game, 2 outside a game, 3 outside a game with teams kept apart.
   `session_kind`: 0 none, 1 the party, 2 the match.
   With routing_restriction set to 1 or 2, all voice goes through the relay if it is eligible.
   Without an eligible relay, setting 2 limits voice to one member.
   `pool_mode`: 0 no voice, 1 voice mail only, 2 full voice chat.
   `voice_enabled_mask`: a bit for each player whose voice can be used, local or remote.
   `mute_masks`: for each player, a bit for each player muted by that player.
   `player_port_flags`: for each player, 1 can talk, 2 has voice turned off, 4 may not use voice.
   Each controller's port_states entry selects voice output. Setting 0 keeps the requested route, with
   speakers as a fallback when the headset is unavailable. Settings 1, 2 and 3 select speakers, headset
   and silence respectively. */
struct s_voice_globals
{
	long relay_member_index;
	long routing_restriction;
	long active_recipient_limit;
	long passive_recipient_limit;
	long mode;
	long session_kind;
	long type;
	long pool_mode;
	long previous_player_mask;
	long previous_player_ids[0x30];
	s_loop_allocator *pool;
	s_loop_allocator *pool2;
	bool use_pool2;
	byte unknownED;
	word voice_enabled_mask;
	word mute_masks[16];
	word player_port_flags[16];
	long port_states[4];
	bool initialized;
	byte unknown141[3];
};

typedef char assert_voice_mode_offset[(offsetof(s_voice_globals, mode) == 0x10) ? 1 : -1];
typedef char assert_voice_initialized_offset[(offsetof(s_voice_globals, initialized) == 0x140) ? 1 : -1];
typedef char assert_voice_globals_size[(sizeof(s_voice_globals) == 0x144) ? 1 : -1];

/* voice_reset_globals clears and initializes this state. */
extern s_voice_globals g_voice_globals;

#endif
